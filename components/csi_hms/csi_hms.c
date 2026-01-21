/* SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
*
* SPDX-License-Identifier: Apache-2.0
*/

/*
* NOTE:
* This source embeds a minimal event state-machine implementation (ported from
* an Espressif key-event component) but the "level" is sourced from CSI/radar motion status
* instead of a physical GPIO.
*/

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "esp_timer.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_check.h"

#include "esp_wifi.h"
#include "esp_netif.h"

#include "sdkconfig.h"
#include "csi_hms.h"
#include "esp_radar.h"
#include "rom/ets_sys.h"

#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "ping/ping_sock.h"

/* -------------------------------------------------------------------------- */
/* Defaults (optional Kconfig)                                                */
/* -------------------------------------------------------------------------- */

#ifndef __containerof
#define __containerof(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))
#endif

#define HMS_CONFIRM_COUNT_DEFAULT      CONFIG_ESP_CSI_HMS_CONFIRM_COUNT
#define HMS_ACTIVE_FILTER_MS_DEFAULT   CONFIG_ESP_CSI_HMS_ACTIVE_FILTER_MS

/* -------------------------------------------------------------------------- */
/* Internal types                                                             */
/* -------------------------------------------------------------------------- */

typedef struct hms_level_driver_t hms_level_driver_t;

struct hms_level_driver_t {
    uint8_t (*get_level)(hms_level_driver_t *driver);
    esp_err_t (*del)(hms_level_driver_t *driver);
};

static const char *TAG = "esp_csi_hms";

#define HMS_CHECK(a, str, ret_val)                                \
    if (!(a)) {                                                   \
        ESP_LOGE(TAG, "%s(%d): %s", __FUNCTION__, __LINE__, str); \
        return (ret_val);                                         \
    }

static const char *s_hms_event_str[] = {
    "ESP_CSI_HMS_EVENT_MOTION_START",
    "ESP_CSI_HMS_EVENT_MOTION_STOP",
    "ESP_CSI_HMS_EVENT_MOTION_END",
    "ESP_CSI_HMS_EVENT_MAX",
    "ESP_CSI_HMS_EVENT_NONE",
};

typedef struct {
    esp_csi_hms_cb_t cb;
    void *usr_data;
} hms_cb_info_t;

typedef struct {
    uint8_t level;      /* 0/1 */
    int64_t ts_us;      /* esp_timer_get_time() */
} hms_sample_t;

typedef struct esp_csi_hms_dev_t {
    /* stable level after consecutive-sample confirmation */
    uint8_t               level: 1;

    /* configuration */
    uint8_t               confirm_count;
    uint32_t              active_filter_ms;

    /* sample streaks */
    uint8_t               high_cnt;
    uint8_t               low_cnt;

    /* timing */
    int64_t               active_start_us;
    int64_t               active_hold_until_us;
    uint32_t              last_active_time_ms;

    /* last computed confidence from radar_cb(), range [0, 1] */
    float                 confidence;

    esp_csi_hms_event_t   event;
    hms_level_driver_t    *driver;
    hms_cb_info_t         *cb_info[ESP_CSI_HMS_EVENT_MAX];
    size_t                size[ESP_CSI_HMS_EVENT_MAX];
} esp_csi_hms_dev_t;

/* -------------------------------------------------------------------------- */
/* Internal state (singleton)                                                 */
/* -------------------------------------------------------------------------- */

/* Single-instance component: only one handle/device instance is supported. */
static esp_csi_hms_dev_t *s_hms_dev = NULL;
static QueueHandle_t s_hms_sample_q = NULL;
static TaskHandle_t s_hms_task = NULL;

/* CSI/radar motion status (consumed by the CSI level driver) */
static volatile bool s_csi_motion_active = false;
static volatile float s_csi_motion_confidence = 0.0f;

/* CSI/Radar/Ping runtime resources */
static bool s_radar_resources_started = false;
static esp_ping_handle_t s_ping_handle = NULL;

/* radar_cb() internal buffer moved to file-scope for controlled cleanup */
static float *s_radar_jitter_buff = NULL;
static uint32_t s_radar_jitter_count = 0;

/* -------------------------------------------------------------------------- */
/* Internal helpers                                                           */
/* -------------------------------------------------------------------------- */

static void hms_radar_runtime_reset(bool free_mem)
{
    s_csi_motion_active = false;
    s_radar_jitter_count = 0;
    if (free_mem && s_radar_jitter_buff) {
        free(s_radar_jitter_buff);
        s_radar_jitter_buff = NULL;
    }
}

static esp_err_t wifi_ping_router_start(uint32_t frequency_hz, esp_ip4_addr_t gw, esp_ping_handle_t *out_handle)
{
    ESP_RETURN_ON_FALSE(out_handle, ESP_ERR_INVALID_ARG, TAG, "out_handle is NULL");
    ESP_RETURN_ON_FALSE(frequency_hz > 0, ESP_ERR_INVALID_ARG, TAG, "frequency_hz must be > 0");
    ESP_RETURN_ON_FALSE(!*out_handle, ESP_ERR_INVALID_STATE, TAG, "ping session already started");

    esp_ping_config_t ping_config = ESP_PING_DEFAULT_CONFIG();
    ping_config.count             = 0;
    uint32_t interval_ms          = 1000U / frequency_hz;
    ping_config.interval_ms       = interval_ms ? interval_ms : 1;
    ping_config.task_stack_size   = 3072;
    ping_config.data_size         = 1;

    ping_config.target_addr.u_addr.ip4.addr = ip4_addr_get_u32(&gw);
    ping_config.target_addr.type = ESP_IPADDR_TYPE_V4;

    esp_ping_callbacks_t cbs = { 0 };
    esp_ping_handle_t handle = NULL;
    esp_err_t err = esp_ping_new_session(&ping_config, &cbs, &handle);
    ESP_RETURN_ON_ERROR(err, TAG, "esp_ping_new_session failed");

    err = esp_ping_start(handle);
    if (err != ESP_OK) {
        esp_ping_delete_session(handle);
        return err;
    }

    *out_handle = handle;
    return ESP_OK;
}

static esp_err_t wifi_ping_router_stop(esp_ping_handle_t *handle)
{
    if (!handle || !*handle) {
        return ESP_OK;
    }
    esp_ping_stop(*handle);
    esp_ping_delete_session(*handle);
    *handle = NULL;
    return ESP_OK;
}

#define HMS_CALL_EVENT_CB(ev)                                               \
    if (dev->cb_info[ev]) {                                                 \
        for (int i = 0; i < (int)dev->size[ev]; i++) {                      \
            dev->cb_info[ev][i].cb(dev, dev->cb_info[ev][i].usr_data);      \
        }                                                                   \
    }

static inline uint32_t hms_us_to_ms_u32(int64_t us)
{
    if (us <= 0) {
        return 0;
    }
    int64_t ms = us / 1000;
    if (ms < 0) {
        return 0;
    }
    if (ms > UINT32_MAX) {
        return UINT32_MAX;
    }
    return (uint32_t)ms;
}

/* -------------------------------------------------------------------------- */
/* Internal core task                                                         */
/* -------------------------------------------------------------------------- */

static void hms_task_entry(void *arg)
{
    (void)arg;
    hms_sample_t s = {0};
    while (1) {
        if (xQueueReceive(s_hms_sample_q, &s, portMAX_DELAY) == pdTRUE) {
            esp_csi_hms_dev_t *dev = s_hms_dev;
            if (!dev) {
                continue;
            }

            const uint8_t raw = s.level ? (uint8_t)ESP_CSI_HMS_LEVEL_ACTIVE : (uint8_t)ESP_CSI_HMS_LEVEL_INACTIVE;
            const uint8_t confirm_cnt = (dev->confirm_count == 0) ? 1 : dev->confirm_count;
            const int64_t hold_us = (dev->active_filter_ms > 0) ? ((int64_t)dev->active_filter_ms * 1000LL) : 0;

            if (raw == ESP_CSI_HMS_LEVEL_ACTIVE) {
                dev->low_cnt = 0;
                if (dev->level == ESP_CSI_HMS_LEVEL_INACTIVE) {
                    if (++dev->high_cnt >= confirm_cnt) {
                        dev->high_cnt = 0;
                        dev->level = ESP_CSI_HMS_LEVEL_ACTIVE;
                        dev->active_start_us = s.ts_us;
                        dev->active_hold_until_us = (hold_us > 0) ? (s.ts_us + hold_us) : 0;
                        dev->event = (uint8_t)ESP_CSI_HMS_EVENT_MOTION_START;
                        HMS_CALL_EVENT_CB(ESP_CSI_HMS_EVENT_MOTION_START);
                    }
                } else {
                    /* already ACTIVE: refresh hold window on each ACTIVE sample */
                    if (hold_us > 0) {
                        dev->active_hold_until_us = s.ts_us + hold_us;
                    }
                    dev->high_cnt = 0;
                }
            } else {
                dev->high_cnt = 0;
                if (dev->level == ESP_CSI_HMS_LEVEL_ACTIVE) {
                    /* within hold window, ignore LOW */
                    if (hold_us > 0 && dev->active_hold_until_us > 0 && s.ts_us < dev->active_hold_until_us) {
                        dev->low_cnt = 0;
                        continue;
                    }
                    if (++dev->low_cnt >= confirm_cnt) {
                        dev->low_cnt = 0;
                        dev->level = ESP_CSI_HMS_LEVEL_INACTIVE;
                        dev->last_active_time_ms = hms_us_to_ms_u32(s.ts_us - dev->active_start_us);

                        dev->event = (uint8_t)ESP_CSI_HMS_EVENT_MOTION_STOP;
                        HMS_CALL_EVENT_CB(ESP_CSI_HMS_EVENT_MOTION_STOP);
                        dev->event = (uint8_t)ESP_CSI_HMS_EVENT_MOTION_END;
                        HMS_CALL_EVENT_CB(ESP_CSI_HMS_EVENT_MOTION_END);
                    }
                } else {
                    if (++dev->low_cnt >= confirm_cnt) {
                        dev->low_cnt = 0;
                        dev->level = ESP_CSI_HMS_LEVEL_INACTIVE;
                    }
                }
            }
        }
    }
}

/* -------------------------------------------------------------------------- */
/* CSI level driver (internal)                                                */
/* -------------------------------------------------------------------------- */

static const char *HMS_DRV_TAG = "esp_csi_hms_driver";

typedef struct {
    hms_level_driver_t base;
} hms_csi_drv_t;

static esp_err_t hms_csi_drv_del(hms_level_driver_t *driver)
{
    hms_csi_drv_t *obj = __containerof(driver, hms_csi_drv_t, base);
    free(obj);
    return ESP_OK;
}

#define RADAR_BUFF_MAX_LEN                  25
static struct console_input_config {
    float predict_move_sensitivity;
    float predict_move_sensitivity_low;
    uint32_t predict_buff_size;
    uint32_t predict_outliers_number;
} g_console_input_config = {
    .predict_move_sensitivity      = 0.20,
    .predict_move_sensitivity_low  = 0.1,
    .predict_buff_size             = 5,
    .predict_outliers_number       = 2,
};

static uint8_t hms_csi_get_level(hms_level_driver_t *driver)
{
    (void)driver;
    // Raw motion state from radar/CSI decoder
    return s_csi_motion_active ? (uint8_t)ESP_CSI_HMS_LEVEL_ACTIVE : (uint8_t)ESP_CSI_HMS_LEVEL_INACTIVE;
}

static void radar_cb(void *ctx, const wifi_radar_info_t *info)
{
    uint32_t move_count          = 0;
    bool human_status            = false;
    float confidence             = 0.0f;

    if (g_console_input_config.predict_move_sensitivity_low > g_console_input_config.predict_move_sensitivity) {
        float t = g_console_input_config.predict_move_sensitivity_low;
        g_console_input_config.predict_move_sensitivity_low = g_console_input_config.predict_move_sensitivity;
        g_console_input_config.predict_move_sensitivity = t;
    }

    uint32_t buff_max_size       = g_console_input_config.predict_buff_size;
    uint32_t buff_outliers_num   = g_console_input_config.predict_outliers_number;

    if (!s_radar_jitter_buff) {
        s_radar_jitter_buff = calloc(RADAR_BUFF_MAX_LEN, sizeof(float));
        if (!s_radar_jitter_buff) {
            return;
        }
    }

    s_radar_jitter_buff[s_radar_jitter_count % RADAR_BUFF_MAX_LEN] = info->waveform_jitter;
    s_radar_jitter_count++;

    if (s_radar_jitter_count < buff_max_size) {
        return;
    }

    extern float median(const float * a, size_t len);

    float jitter_midean = median(s_radar_jitter_buff, RADAR_BUFF_MAX_LEN);

    /* 原判断：jitter_value * sensitivity > jitter_midean
     * 等价：jitter_value > jitter_midean / sensitivity
     *
     * 我们维护两套灵敏度：
     * - predict_move_sensitivity：当前灵敏度（用于 motion 判定）
     * - predict_move_sensitivity_low：更低灵敏度（更难触发，用于置信度上限判定）
     *
     * 置信度定义（对“当前灵敏度已命中”的样本）：
     * - jitter >= threshold_low  => 1.0
     * - jitter <= threshold_curr => 0.0
     * - 中间线性映射到(0,1)，越接近 threshold_low 越高
     */
    float threshold_curr = jitter_midean / g_console_input_config.predict_move_sensitivity;
    float threshold_low  = jitter_midean / g_console_input_config.predict_move_sensitivity_low;
    const float range = (threshold_low - threshold_curr);

    float conf_sum = 0.0f;

    for (uint32_t i = 0; i < buff_max_size; i++) {
        uint32_t index = (s_radar_jitter_count - 1U - i) % RADAR_BUFF_MAX_LEN;
        float jitter_value = s_radar_jitter_buff[index];

        if (jitter_value <= 0.0002f) {
            continue;
        }

        const bool hit_curr = (jitter_value * g_console_input_config.predict_move_sensitivity > jitter_midean);

        if (hit_curr) {
            move_count++;
        }

        /* 只对“当前灵敏度判定为命中”的样本累加置信度 */
        if (hit_curr) {
            float sample_conf = 0.0f;
            if (range > 0.0f) {
                sample_conf = (jitter_value - threshold_curr) / range;
                if (sample_conf < 0.0f) {
                    sample_conf = 0.0f;
                } else if (sample_conf > 1.0f) {
                    sample_conf = 1.0f;
                }
            } else {
                sample_conf = (jitter_value >= threshold_low) ? 1.0f : 0.0f;
            }
            conf_sum += sample_conf;
        }
    }

    if (move_count >= buff_outliers_num) {
        human_status = true;
        s_csi_motion_active = true;
        confidence = conf_sum / (float)move_count;
    } else {
        human_status = false;
        s_csi_motion_active = false;
        confidence = 0.0f;
    }

    /* store confidence for public getter */
    s_csi_motion_confidence = confidence;
    if (s_hms_dev) {
        s_hms_dev->confidence = confidence;
    }

    /* event-driven HMS: post raw sample */
    if (s_hms_dev && s_hms_sample_q) {
        hms_sample_t sample = {
            .level = s_csi_motion_active ? 1 : 0,
            .ts_us = esp_timer_get_time(),
        };
        /* keep only the newest sample */
        (void)xQueueOverwrite(s_hms_sample_q, &sample);
    }

    static uint32_t s_count = 0;

    if (!s_count) {
        ESP_LOGI(TAG, "================ RADAR RECV ================");
        ESP_LOGI(TAG, "type,sequence,timestamp,waveform_wander,someone_threshold,someone_status,waveform_jitter,move_threshold,move_status,sensitivity,confidence");
    }

    char timestamp_str[32] = {0};
    sprintf(timestamp_str, "%lu", esp_log_timestamp());

    if (ctx) {
        strncpy(timestamp_str, (char *)ctx, 31);
    }

    static uint32_t s_last_move_time    = 0;

    // printf("RADAR_DADA,%ld,%s,%d,%d,%d,%d,%.6f,%.6f,%.6f,%d,%.6f,%.6f\n",
    //        s_count, timestamp_str,0,0,0,0,
    //        info->waveform_jitter, jitter_midean, jitter_midean / g_console_input_config.predict_move_sensitivity, human_status,g_console_input_config.predict_move_sensitivity,confidence);

    if (human_status) {
        s_last_move_time = esp_log_timestamp();
        // ws2812_led_set_rgb(255, 0, 0);
    } else if (esp_log_timestamp() - s_last_move_time > 3 * 1000) {
        // ws2812_led_set_rgb(0, 0, 0);
    }
    s_count++;
}

/* -------------------------------------------------------------------------- */
/* Internal factory (singleton)                                               */
/* -------------------------------------------------------------------------- */

static esp_err_t esp_csi_hms_create(const void *driver_void, esp_csi_hms_handle_t *ret_handle)
{
    const hms_level_driver_t *driver = (const hms_level_driver_t *)driver_void;
    ESP_RETURN_ON_FALSE(driver && ret_handle, ESP_ERR_INVALID_ARG, TAG, "Invalid argument");
    ESP_RETURN_ON_FALSE(s_hms_dev == NULL, ESP_ERR_INVALID_STATE, TAG, "Already initialized");
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)calloc(1, sizeof(esp_csi_hms_dev_t));
    ESP_RETURN_ON_FALSE(dev, ESP_ERR_NO_MEM, TAG, "Device memory alloc failed");

    dev->driver = (hms_level_driver_t *)driver;
    dev->event = ESP_CSI_HMS_EVENT_NONE;
    dev->level = ESP_CSI_HMS_LEVEL_INACTIVE;
    dev->confirm_count = (uint8_t)HMS_CONFIRM_COUNT_DEFAULT;
    dev->active_filter_ms = (uint32_t)HMS_ACTIVE_FILTER_MS_DEFAULT;
    dev->active_start_us = 0;
    dev->active_hold_until_us = 0;
    dev->last_active_time_ms = 0;
    dev->confidence = 0.0f;

    /* create sample queue + worker task (singleton) */
    if (!s_hms_sample_q) {
        s_hms_sample_q = xQueueCreate(1, sizeof(hms_sample_t));
        ESP_RETURN_ON_FALSE(s_hms_sample_q, ESP_ERR_NO_MEM, TAG, "queue alloc failed");
    }
    if (!s_hms_task) {
        BaseType_t ok = xTaskCreate(hms_task_entry, "esp_csi_hms", 3072, NULL, 5, &s_hms_task);
        ESP_RETURN_ON_FALSE(ok == pdPASS, ESP_FAIL, TAG, "task create failed");
    }

    s_hms_dev = dev;

    *ret_handle = (esp_csi_hms_handle_t)dev;
    return ESP_OK;
}

/* -------------------------------------------------------------------------- */
/* Public APIs (keep order aligned with header)                               */
/* -------------------------------------------------------------------------- */

esp_err_t esp_csi_hms_init(esp_csi_hms_handle_t *ret_handle, uint32_t ping_frequency_hz)
{
    esp_err_t ret = ESP_OK;
    hms_csi_drv_t *drv = NULL;
    bool started_resources_in_this_call = false;

    ESP_RETURN_ON_FALSE(ret_handle, ESP_ERR_INVALID_ARG, TAG, "ret_handle is NULL");
    ESP_RETURN_ON_FALSE(ping_frequency_hz > 0, ESP_ERR_INVALID_ARG, TAG, "ping_frequency_hz must be > 0");
    if (s_hms_dev != NULL) {
        ESP_LOGW(TAG, "esp_csi_hms already initialized (singleton). Please call esp_csi_hms_delete() before re-initializing.");
        return ESP_ERR_INVALID_STATE;
    }

    esp_radar_set_log_output(false);

    esp_netif_ip_info_t ip_info = {0};
    uint8_t ap_mac[6] = {0};
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!netif || esp_netif_get_ip_info(netif, &ip_info) != ESP_OK || ip_info.ip.addr == 0) {
        ESP_LOGW(TAG, "WiFi STA not connected to AP (no IP). Please connect to router first.");
        return ESP_FAIL;
    }

    wifi_ap_record_t ap_info = {0};
    const int ap_info_retry_max = 3;
    const int ap_info_retry_delay_ms = 100;
    esp_err_t ap_ret = ESP_FAIL;
    for (int i = 0; i < ap_info_retry_max; i++) {
        ap_ret = esp_wifi_sta_get_ap_info(&ap_info);
        if (ap_ret == ESP_OK) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(ap_info_retry_delay_ms));
    }
    if (ap_ret != ESP_OK) {
        ESP_LOGW(TAG, "WiFi STA has IP but failed to get AP info (%s). Please ensure STA is connected to router.",
                 esp_err_to_name(ap_ret));
        return ESP_FAIL;
    }
    memcpy(ap_mac, ap_info.bssid, 6);

    ESP_LOGI(TAG, "WiFi STA connected, got IP: " IPSTR, IP2STR(&ip_info.ip));
    ESP_LOGI(TAG, "AP filter MAC: " MACSTR, MAC2STR(ap_mac));

    /* Singleton: start CSI/radar/ping only once */
    if (!s_radar_resources_started) {
        esp_radar_csi_config_t csi_config = ESP_RADAR_CSI_CONFIG_DEFAULT();
        memcpy(csi_config.filter_mac, ap_mac, 6);
        csi_config.csi_recv_interval = 20;

        esp_radar_dec_config_t dec_config = ESP_RADAR_DEC_CONFIG_DEFAULT();
        dec_config.wifi_radar_cb = radar_cb;
        dec_config.ltf_type = RADAR_LTF_TYPE_HTLTF;

        ESP_GOTO_ON_ERROR(esp_radar_csi_init(&csi_config), err, TAG, "esp_radar_csi_init failed");
        ESP_GOTO_ON_ERROR(esp_radar_dec_init(&dec_config), err, TAG, "esp_radar_dec_init failed");
        ESP_GOTO_ON_ERROR(wifi_ping_router_start(ping_frequency_hz, ip_info.gw, &s_ping_handle), err, TAG, "wifi_ping_router_start failed");
        ESP_GOTO_ON_ERROR(esp_radar_start(), err, TAG, "esp_radar_start failed");

        s_radar_resources_started = true;
        started_resources_in_this_call = true;
    }

    /* If resources already started, we don't re-init/re-start them here. */

    drv = (hms_csi_drv_t *)calloc(1, sizeof(hms_csi_drv_t));
    ESP_GOTO_ON_FALSE(drv, ESP_ERR_NO_MEM, err, HMS_DRV_TAG, "No memory for csi driver");

    drv->base.get_level = hms_csi_get_level;
    drv->base.del = hms_csi_drv_del;

    ret = esp_csi_hms_create(&drv->base, ret_handle);
    ESP_GOTO_ON_FALSE(ret == ESP_OK, ESP_FAIL, err, HMS_DRV_TAG, "Create device failed");

    return ESP_OK;
err:
    if (drv) {
        free(drv);
    }
    if (started_resources_in_this_call) {
        /* Roll back resources if we started them in this call */
        wifi_ping_router_stop(&s_ping_handle);
        esp_radar_stop();
        esp_radar_deinit();
        s_radar_resources_started = false;
        hms_radar_runtime_reset(true);
    }
    return ret;
}

esp_err_t esp_csi_hms_delete(esp_csi_hms_handle_t handle)
{
    esp_err_t ret = ESP_OK;
    ESP_RETURN_ON_FALSE(NULL != handle, ESP_ERR_INVALID_ARG, TAG, "Pointer of handle is invalid");
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    ESP_RETURN_ON_FALSE(dev == s_hms_dev, ESP_ERR_INVALID_ARG, TAG, "Handle is not the current instance");

    for (int i = 0; i < ESP_CSI_HMS_EVENT_MAX; i++) {
        if (dev->cb_info[i]) {
            free(dev->cb_info[i]);
        }
    }

    ret = dev->driver->del(dev->driver);
    ESP_RETURN_ON_FALSE(ESP_OK == ret, ret, TAG, "Failed to delete level driver");

    /* singleton stop path: stop worker task/queue first to avoid races */
    s_hms_dev = NULL;
    if (s_hms_task) {
        vTaskDelete(s_hms_task);
        s_hms_task = NULL;
    }
    if (s_hms_sample_q) {
        vQueueDelete(s_hms_sample_q);
        s_hms_sample_q = NULL;
    }

    free(dev);

    wifi_ping_router_stop(&s_ping_handle);
    if (s_radar_resources_started) {
        esp_radar_stop();
        esp_radar_deinit();
        s_radar_resources_started = false;
    }
    hms_radar_runtime_reset(true);
    return ESP_OK;
}

esp_err_t esp_csi_hms_set_config(esp_csi_hms_handle_t handle, const esp_csi_hms_config_t *config)
{
    ESP_RETURN_ON_FALSE(NULL != handle, ESP_ERR_INVALID_ARG, TAG, "Pointer of handle is invalid");
    ESP_RETURN_ON_FALSE(NULL != config, ESP_ERR_INVALID_ARG, TAG, "config is NULL");
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    ESP_RETURN_ON_FALSE(dev == s_hms_dev, ESP_ERR_INVALID_ARG, TAG, "Handle is not the current instance");

    uint8_t confirm_cnt = config->confirm_count;
    if (confirm_cnt == 0) {
        confirm_cnt = 1;
    }
    if (confirm_cnt > 15) {
        confirm_cnt = 15;
    }

    dev->confirm_count = confirm_cnt;
    dev->active_filter_ms = config->active_filter_ms;

    /* radar move sensitivity (optional) */
    if (config->predict_move_sensitivity > 0.0f) {
        g_console_input_config.predict_move_sensitivity = config->predict_move_sensitivity;
        g_console_input_config.predict_move_sensitivity_low = config->predict_move_sensitivity * 0.5f;
    }
    return ESP_OK;
}

esp_err_t esp_csi_hms_get_config(esp_csi_hms_handle_t handle, esp_csi_hms_config_t *out_config)
{
    ESP_RETURN_ON_FALSE(NULL != handle, ESP_ERR_INVALID_ARG, TAG, "Pointer of handle is invalid");
    ESP_RETURN_ON_FALSE(NULL != out_config, ESP_ERR_INVALID_ARG, TAG, "out_config is NULL");
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    ESP_RETURN_ON_FALSE(dev == s_hms_dev, ESP_ERR_INVALID_ARG, TAG, "Handle is not the current instance");

    out_config->confirm_count = dev->confirm_count;
    out_config->active_filter_ms = dev->active_filter_ms;
    out_config->predict_move_sensitivity = g_console_input_config.predict_move_sensitivity;
    return ESP_OK;
}

esp_err_t esp_csi_hms_register_cb(esp_csi_hms_handle_t handle, esp_csi_hms_event_t event, esp_csi_hms_cb_t cb, void *usr_data)
{
    ESP_RETURN_ON_FALSE(NULL != handle, ESP_ERR_INVALID_ARG, TAG, "Pointer of handle is invalid");
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    ESP_RETURN_ON_FALSE(event < ESP_CSI_HMS_EVENT_MAX, ESP_ERR_INVALID_ARG, TAG, "event is invalid");
    ESP_RETURN_ON_FALSE(NULL != cb, ESP_ERR_INVALID_ARG, TAG, "Pointer of cb is invalid");

    if (!dev->cb_info[event]) {
        dev->cb_info[event] = calloc(1, sizeof(hms_cb_info_t));
        HMS_CHECK(NULL != dev->cb_info[event], "calloc cb_info failed", ESP_ERR_NO_MEM);
    } else {
        hms_cb_info_t *p = realloc(dev->cb_info[event], sizeof(hms_cb_info_t) * (dev->size[event] + 1));
        HMS_CHECK(NULL != p, "realloc cb_info failed", ESP_ERR_NO_MEM);
        dev->cb_info[event] = p;
    }

    dev->cb_info[event][dev->size[event]].cb = cb;
    dev->cb_info[event][dev->size[event]].usr_data = usr_data;
    dev->size[event]++;
    return ESP_OK;
}

esp_err_t esp_csi_hms_unregister_cb(esp_csi_hms_handle_t handle, esp_csi_hms_event_t event)
{
    ESP_RETURN_ON_FALSE(NULL != handle, ESP_ERR_INVALID_ARG, TAG, "Pointer of handle is invalid");
    ESP_RETURN_ON_FALSE(event < ESP_CSI_HMS_EVENT_MAX, ESP_ERR_INVALID_ARG, TAG, "event is invalid");
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    ESP_RETURN_ON_FALSE(dev->cb_info[event], ESP_ERR_INVALID_STATE, TAG, "No callbacks registered for the event");

    free(dev->cb_info[event]);
    dev->cb_info[event] = NULL;
    dev->size[event] = 0;
    return ESP_OK;
}

size_t esp_csi_hms_count_cb(esp_csi_hms_handle_t handle)
{
    HMS_CHECK(NULL != handle, "Pointer of handle is invalid", ESP_ERR_INVALID_ARG);
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    size_t ret = 0;
    for (size_t i = 0; i < ESP_CSI_HMS_EVENT_MAX; i++) {
        if (dev->cb_info[i]) {
            ret += dev->size[i];
        }
    }
    return ret;
}

size_t esp_csi_hms_count_event_cb(esp_csi_hms_handle_t handle, esp_csi_hms_event_t event)
{
    HMS_CHECK(NULL != handle, "Pointer of handle is invalid", ESP_ERR_INVALID_ARG);
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    return dev->size[event];
}

esp_csi_hms_event_t esp_csi_hms_get_event(esp_csi_hms_handle_t handle)
{
    HMS_CHECK(NULL != handle, "Pointer of handle is invalid", ESP_CSI_HMS_EVENT_NONE);
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    return dev->event;
}

const char *esp_csi_hms_get_event_str(esp_csi_hms_event_t event)
{
    HMS_CHECK(event <= ESP_CSI_HMS_EVENT_NONE && event >= ESP_CSI_HMS_EVENT_MOTION_START, "event value is invalid", "invalid event");
    return s_hms_event_str[event];
}

esp_err_t esp_csi_hms_print_event(esp_csi_hms_handle_t handle)
{
    HMS_CHECK(NULL != handle, "Pointer of handle is invalid", ESP_FAIL);
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    ESP_LOGI(TAG, "%s", s_hms_event_str[dev->event]);
    return ESP_OK;
}

uint32_t esp_csi_hms_get_active_time_ms(esp_csi_hms_handle_t handle)
{
    HMS_CHECK(NULL != handle, "Pointer of handle is invalid", 0);
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    if (dev->level == ESP_CSI_HMS_LEVEL_ACTIVE) {
        return hms_us_to_ms_u32(esp_timer_get_time() - dev->active_start_us);
    }
    return dev->last_active_time_ms;
}

uint8_t esp_csi_hms_get_level(esp_csi_hms_handle_t handle)
{
    HMS_CHECK(NULL != handle, "Pointer of handle is invalid", 0);
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    return dev->level;
}

float esp_csi_hms_get_confidence(esp_csi_hms_handle_t handle)
{
    HMS_CHECK(NULL != handle, "Pointer of handle is invalid", 0.0f);
    esp_csi_hms_dev_t *dev = (esp_csi_hms_dev_t *)handle;
    return dev->confidence;
}
