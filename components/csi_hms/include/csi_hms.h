/*
 * NOTE:
 * This component provides a minimal event API for CSI/radar human motion sensing.
 * The "level" comes from CSI/radar motion status, not a physical GPIO.
 */

/* SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------- Public types -------------------- */

enum {
    ESP_CSI_HMS_LEVEL_INACTIVE = 0,
    ESP_CSI_HMS_LEVEL_ACTIVE,
};

/* If this component doesn't provide Kconfig, use reasonable defaults */
#ifndef CONFIG_ESP_CSI_HMS_CONFIRM_COUNT
#define CONFIG_ESP_CSI_HMS_CONFIRM_COUNT  2
#endif
#ifndef CONFIG_ESP_CSI_HMS_ACTIVE_FILTER_MS
#define CONFIG_ESP_CSI_HMS_ACTIVE_FILTER_MS  300
#endif

typedef struct esp_csi_hms_dev_t *esp_csi_hms_handle_t;

typedef void (*esp_csi_hms_cb_t)(void *handle, void *usr_data);

/**
 * @brief Runtime configuration (can override Kconfig defaults)
 */
typedef struct {
    /**
     * @brief Consecutive samples required to confirm a level change.
     *
     * Example: confirm_count=2 means "2 consecutive HIGH -> ACTIVE" and
     * "2 consecutive LOW -> INACTIVE".
     */
    uint8_t confirm_count;
    /**
     * @brief Active hold / filter window in milliseconds.
     *
     * When already ACTIVE, LOW samples received before this window expires will be ignored
     * (treated as HIGH) to reduce rapid STOP/START flapping.
     *
     * Set 0 to disable.
     */
    uint32_t active_filter_ms;

    /**
     * @brief Radar move sensitivity used by motion detection logic.
     *
     * If set to > 0, the component will apply it and automatically set
     * predict_move_sensitivity_low = predict_move_sensitivity * 0.5.
     *
     * Set to 0 to keep current value.
     */
    float predict_move_sensitivity;
} esp_csi_hms_config_t;

/**
 * @brief Human motion sensing events
 */
typedef enum {
    ESP_CSI_HMS_EVENT_MOTION_START = 0,
    ESP_CSI_HMS_EVENT_MOTION_STOP,
    ESP_CSI_HMS_EVENT_MOTION_END,
    ESP_CSI_HMS_EVENT_MAX,
    ESP_CSI_HMS_EVENT_NONE,
} esp_csi_hms_event_t;

/* -------------------- Public APIs -------------------- */

/**
 * @brief Initialize CSI human motion sensing
 *
 * @param[out] ret_handle Returned device handle
 * @param[in]  ping_frequency_hz Router ping frequency used to trigger CSI (Hz)
 *
 * @note This component is singleton: calling this API repeatedly without deleting the previous handle
 *       will return ESP_ERR_INVALID_STATE.
 */
esp_err_t esp_csi_hms_init(esp_csi_hms_handle_t *ret_handle, uint32_t ping_frequency_hz);

esp_err_t esp_csi_hms_delete(esp_csi_hms_handle_t handle);

/**
 * @brief Override configuration at runtime
 *
 * @note If not called, Kconfig defaults are used.
 */
esp_err_t esp_csi_hms_set_config(esp_csi_hms_handle_t handle, const esp_csi_hms_config_t *config);

/**
 * @brief Get current configuration
 */
esp_err_t esp_csi_hms_get_config(esp_csi_hms_handle_t handle, esp_csi_hms_config_t *out_config);

esp_err_t esp_csi_hms_register_cb(esp_csi_hms_handle_t handle, esp_csi_hms_event_t event, esp_csi_hms_cb_t cb, void *usr_data);

esp_err_t esp_csi_hms_unregister_cb(esp_csi_hms_handle_t handle, esp_csi_hms_event_t event);

size_t esp_csi_hms_count_cb(esp_csi_hms_handle_t handle);

size_t esp_csi_hms_count_event_cb(esp_csi_hms_handle_t handle, esp_csi_hms_event_t event);

esp_csi_hms_event_t esp_csi_hms_get_event(esp_csi_hms_handle_t handle);

const char *esp_csi_hms_get_event_str(esp_csi_hms_event_t event);

esp_err_t esp_csi_hms_print_event(esp_csi_hms_handle_t handle);

uint32_t esp_csi_hms_get_active_time_ms(esp_csi_hms_handle_t handle);

uint8_t esp_csi_hms_get_level(esp_csi_hms_handle_t handle);

float esp_csi_hms_get_confidence(esp_csi_hms_handle_t handle);

#ifdef __cplusplus
}
#endif
