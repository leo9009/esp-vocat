#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/unistd.h>
#include <sys/stat.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_littlefs.h"
#include "esp_vfs_fat.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "csi_hms.h"
#include "file_loader.h"
#include "ui_events.h"
#include "sdmmc_cmd.h"
#include "driver/sdmmc_host.h"
#include "sd_test_io.h"
#include "driver/gpio.h"

static const char *TAG = "csi_hms_utils";
static const char *csv_file = "/littlefs/data.csv";
int active_count = 0;
float confidence_sum = 0.0f;

#define LONG_TIME_INTERVAL (86400/STATUS_LENGTH)
#define FLASH_WRITE_INTERVAL_MS 60000
#define CLEAR_CSV_ON_START 0
#define CSV_MAX_LINES 3000   // 超过这个行数就清空 CSV

/*config of sd storage*/
#define CSV_FILE_PATH "/sdcard/data.csv"
#define SD_WRITE_INTERVAL_MS 20000   // 20 秒
#define SD_CSV_DUMP_AFTER_WRITE  0   // 1 = 打印，0 = 不打印
#define ALARM_CFG_FILE "/littlefs/alarm_cfg.cfg"
#define ALARM_STATE_FILE "/littlefs/alarm_state.cfg"

// 全局变量存储上一次的日期
static char last_date[11] = ""; // "YYYY-MM-DD" + null terminator
static bool sd_success = false;

#if SOC_SDMMC_IO_POWER_EXTERNAL
#include "sd_pwr_ctrl_by_on_chip_ldo.h"
#endif

#define EXAMPLE_MAX_CHAR_SIZE    64

#define MOUNT_POINT "/sdcard"
#define EXAMPLE_IS_UHS1    (CONFIG_EXAMPLE_SDMMC_SPEED_UHS_I_SDR50 || CONFIG_EXAMPLE_SDMMC_SPEED_UHS_I_DDR50)

#ifdef CONFIG_EXAMPLE_DEBUG_PIN_CONNECTIONS
const char* names[] = {"CLK", "CMD", "D0", "D1", "D2", "D3"};
const int pins[] = {CONFIG_EXAMPLE_PIN_CLK,
                    CONFIG_EXAMPLE_PIN_CMD,
                    CONFIG_EXAMPLE_PIN_D0
                    #ifdef CONFIG_EXAMPLE_SDMMC_BUS_WIDTH_4
                    ,CONFIG_EXAMPLE_PIN_D1,
                    CONFIG_EXAMPLE_PIN_D2,
                    CONFIG_EXAMPLE_PIN_D3
                    #endif
                    };

const int pin_count = sizeof(pins)/sizeof(pins[0]);

#if CONFIG_EXAMPLE_ENABLE_ADC_FEATURE
const int adc_channels[] = {CONFIG_EXAMPLE_ADC_PIN_CLK,
                            CONFIG_EXAMPLE_ADC_PIN_CMD,
                            CONFIG_EXAMPLE_ADC_PIN_D0
                            #ifdef CONFIG_EXAMPLE_SDMMC_BUS_WIDTH_4
                            ,CONFIG_EXAMPLE_ADC_PIN_D1,
                            CONFIG_EXAMPLE_ADC_PIN_D2,
                            CONFIG_EXAMPLE_ADC_PIN_D3
                            #endif
                            };
#endif //CONFIG_EXAMPLE_ENABLE_ADC_FEATURE

pin_configuration_t config = {
    .names = names,
    .pins = pins,
#if CONFIG_EXAMPLE_ENABLE_ADC_FEATURE
    .adc_channels = adc_channels,
#endif
};
#endif //CONFIG_EXAMPLE_DEBUG_PIN_CONNECTIONS

bool get_sd_status(void)
{
    return sd_success;
}

int sd_csv_days_from_earliest()
{
    const char *csv_file = "/sdcard/data.csv";
    FILE *f = fopen(csv_file, "r");
    if (!f) {
        ESP_LOGE(TAG, "无法打开 SD CSV 文件读取");
        return -1;
    }

    char line[128];
    char first_date[11] = ""; // YYYY-MM-DD
    char last_date[11]  = ""; // 用于继承空 date

    while (fgets(line, sizeof(line), f)) {
        /* 去掉换行符 */
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0') continue;

        /* CSV 字段解析 */
        char *p = line;
        char *date     = strsep(&p, ",");
        char *time_str = strsep(&p, ",");
        char *data_str = strsep(&p, ",");
        char *conf_str = strsep(&p, ",");

        /* 跳过表头或非法行 */
        if (!date || strcmp(date, "date") == 0) {
            continue;
        }

        /* date 为空 → 继承上一条 */
        if (date[0] == '\0') {
            if (last_date[0] == '\0') continue;
            date = last_date;
        } else {
            strncpy(last_date, date, sizeof(last_date)-1);
            last_date[sizeof(last_date)-1] = '\0';
        }

        /* 取第一条有效日期 */
        if (first_date[0] == '\0') {
            strncpy(first_date, date, sizeof(first_date)-1);
            first_date[sizeof(first_date)-1] = '\0';
            ESP_LOGI(TAG, "使用第一条 date: %s", first_date);
            break;
        }
    }

    fclose(f);

    if (first_date[0] == '\0') {
        ESP_LOGW(TAG, "SD CSV 中找不到有效日期");
        return -1;
    }

    /* 解析 first_date 为 struct tm */
    struct tm tm_first = {0};
    if (!strptime(first_date, "%Y-%m-%d", &tm_first)) {
        ESP_LOGE(TAG, "SD CSV 日期解析失败: '%s'", first_date);
        return -1;
    }

    time_t t_first = mktime(&tm_first);
    if (t_first == (time_t)-1) {
        ESP_LOGE(TAG, "mktime 解析失败: '%s'", first_date);
        return -1;
    }

    /* 获取今天日期 0 点 */
    time_t now = time(NULL);
    struct tm tm_today;
    localtime_r(&now, &tm_today);
    tm_today.tm_hour = 0;
    tm_today.tm_min  = 0;
    tm_today.tm_sec  = 0;
    time_t t_today = mktime(&tm_today);
    if (t_today == (time_t)-1) {
        ESP_LOGE(TAG, "获取今天日期失败");
        return -1;
    }

    /* 计算天数差 */
    double diff_sec = difftime(t_today, t_first);
    int diff_days = (int)(diff_sec / 86400);

    ESP_LOGI(TAG, "SD CSV 最早记录日期: %s, 距今天: %d 天", first_date, diff_days);

    return diff_days;
}

int get_sd_time_status(int day_offset, time_status_t *out_status)
{
    if (!out_status) return -1;

    const char *csv_file = "/sdcard/data.csv";

    FILE *f = fopen(csv_file, "r");
    if (!f) {
        ESP_LOGE(TAG, "无法打开 SD CSV 文件读取");
        return -1;
    }

    char line[128];

    /* 获取今天日期字符串 YYYY-MM-DD */
    char today_str[11];
    time_t now = time(NULL);
    now -= day_offset * 86400;
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    strftime(today_str, sizeof(today_str), "%Y-%m-%d", &tm_now);

    /* 初始化输出 */
    memset(out_status->states, 0, sizeof(out_status->states));
    out_status->timestamp = 0;

    char last_date[11] = "";   // 用于继承 date
    int found_first = 0;
    time_t first_ts = 0;

    while (fgets(line, sizeof(line), f)) {

        /* 去掉换行符 */
        line[strcspn(line, "\r\n")] = '\0';

        /* CSV 字段解析 */
        char *p = line;
        char *date     = strsep(&p, ",");
        char *time_str = strsep(&p, ",");
        char *data_str = strsep(&p, ",");
        char *conf_str = strsep(&p, ",");

        /* 跳过表头或非法行 */
        if (!date || strcmp(date, "date") == 0) {
            continue;
        }

        if (!time_str || !data_str || !conf_str) {
            ESP_LOGW(TAG, "无效行: %s", line);
            continue;
        }

        /* date 为空 → 继承上一条 */
        if (date[0] == '\0') {
            if (last_date[0] == '\0') {
                continue;
            }
            date = last_date;
        } else {
            strncpy(last_date, date, sizeof(last_date) - 1);
            last_date[sizeof(last_date) - 1] = '\0';
        }

        /* 只处理今天的数据 */
        if (strcmp(date, today_str) != 0) {
            continue;
        }

        /* 解析时间 HH:MM:SS */
        struct tm tm_record = {0};
        if (!strptime(time_str, "%H:%M:%S", &tm_record)) {
            ESP_LOGW(TAG, "时间解析失败: %s", time_str);
            continue;
        }

        tm_record.tm_year = tm_now.tm_year;
        tm_record.tm_mon  = tm_now.tm_mon;
        tm_record.tm_mday = tm_now.tm_mday;

        time_t ts = mktime(&tm_record);
        if (ts == (time_t)-1) {
            continue;
        }

        /* 记录第一条时间作为起点 */
        if (!found_first) {
            first_ts = ts;
            out_status->timestamp = first_ts;
            found_first = 1;
        }

        /* 计算区间索引 */
        int index = (int)((ts - first_ts) / LONG_TIME_INTERVAL);
        if (index < 0 || index >= STATUS_LENGTH) {
            continue;
        }

        int data = atoi(data_str);

        if (data > 0) {
            out_status->states[index] = 1;
        }
    }

    fclose(f);

    return 0;
}

int get_sd_interval_sum(int day_offset, int interval_sec, interval_status_t *out_status)
{
    if (!out_status || interval_sec <= 0) return -1;

    const char *csv_file = "/sdcard/data.csv";

    FILE *f = fopen(csv_file, "r");
    if (!f) {
        ESP_LOGE(TAG, "无法打开 SD CSV 文件读取");
        return -1;
    }

    char line[128];

    /* 获取目标日期字符串 YYYY-MM-DD */
    char target_str[11];
    time_t now = time(NULL) - day_offset * 86400;
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    strftime(target_str, sizeof(target_str), "%Y-%m-%d", &tm_now);

    /* 初始化输出 */
    memset(out_status->interval_sum, 0, sizeof(out_status->interval_sum));
    out_status->timestamp = 0;
    out_status->interval_count = 86400 / interval_sec;  // 一天的时间段数量
    if (out_status->interval_count > MAX_INTERVALS) out_status->interval_count = MAX_INTERVALS;

    char last_date[11] = "";
    int found_first = 0;

    while (fgets(line, sizeof(line), f)) {

        /* 去掉换行符 */
        line[strcspn(line, "\r\n")] = '\0';

        /* CSV 字段解析 */
        char *p = line;
        char *date_str = strsep(&p, ",");
        char *time_str = strsep(&p, ",");
        char *data_str = strsep(&p, ",");
        char *conf_str = strsep(&p, ",");

        /* 跳过表头或非法行 */
        if (!date_str || strcmp(date_str, "date") == 0) continue;
        if (!time_str || !data_str || !conf_str) continue;

        /* date 为空 → 继承上一条 */
        if (date_str[0] == '\0') {
            if (last_date[0] == '\0') continue;
            date_str = last_date;
        } else {
            strncpy(last_date, date_str, sizeof(last_date) - 1);
            last_date[sizeof(last_date) - 1] = '\0';
        }

        /* 只处理目标日期 */
        if (strcmp(date_str, target_str) != 0) continue;

        /* 解析时间 HH:MM:SS */
        struct tm tm_record = {0};
        if (!strptime(time_str, "%H:%M:%S", &tm_record)) {
            ESP_LOGW(TAG, "时间解析失败: %s", time_str);
            continue;
        }
        tm_record.tm_year = tm_now.tm_year;
        tm_record.tm_mon  = tm_now.tm_mon;
        tm_record.tm_mday = tm_now.tm_mday;

        time_t ts = mktime(&tm_record);
        if (ts == (time_t)-1) continue;

        /* 记录当天第一条记录时间 */
        if (!found_first) {
            out_status->timestamp = ts;
            found_first = 1;
        }

        /* 计算区间索引 */
        int idx = (tm_record.tm_hour * 3600 + tm_record.tm_min * 60 + tm_record.tm_sec) / interval_sec;
        if (idx < 0 || idx >= out_status->interval_count) continue;

        double data = atof(data_str);
        double conf = atof(conf_str);

        out_status->interval_sum[idx] += data * conf;
    }

    fclose(f);
    return 0;
}

static void get_datetime_strings(char *date_buf, size_t date_len,
                                 char *time_buf, size_t time_len)
{
    time_t now;
    time(&now);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);

    strftime(date_buf, date_len, "%Y-%m-%d", &timeinfo);
    strftime(time_buf, time_len, "%H:%M:%S", &timeinfo);
}

static void sd_csv_write_task(void *arg)
{
    while (1) {

        char current_date[11];
        char current_time[9];
        get_datetime_strings(current_date, sizeof(current_date),
                             current_time, sizeof(current_time));

        FILE *f = fopen(CSV_FILE_PATH, "a");
        if (!f) {
            ESP_LOGE(TAG, "Failed to open CSV for append");
            vTaskDelay(pdMS_TO_TICKS(SD_WRITE_INTERVAL_MS));
            continue;
        }

        /* 新的一天：写完整 date */
        if (strcmp(current_date, last_date) != 0) {
            strncpy(last_date, current_date, sizeof(last_date) - 1);
            last_date[sizeof(last_date) - 1] = '\0';

            fprintf(f, "%s,%s,%d,%.3f\n",
                    current_date,
                    current_time,
                    active_count,
                    active_count > 0 ? confidence_sum / active_count : 0.0f);

            ESP_LOGI(TAG, "CSV write (new date): %s %s",
                     current_date, current_time);
        }
        /* 同一天：date 置空 */
        else {
            fprintf(f, ",%s,%d,%.3f\n",
                    current_time,
                    active_count,
                    active_count > 0 ? confidence_sum / active_count : 0.0f);

            ESP_LOGI(TAG, "CSV write (same date): %s", current_time);
        }

        fclose(f);

        #if SD_CSV_DUMP_AFTER_WRITE
            dump_csv_file(CSV_FILE_PATH);
        #endif
        /* 清空统计 */
        active_count = 0;
        confidence_sum = 0.0f;

        vTaskDelay(pdMS_TO_TICKS(SD_WRITE_INTERVAL_MS));
    }
}

void sd_csv_writer_start(void)
{
    struct stat st;
    if (stat(CSV_FILE_PATH, &st) != 0) {
        FILE *f = fopen(CSV_FILE_PATH, "w");
        if (f) {
            fprintf(f, "date,time,data,confidence\n");
            fclose(f);
            ESP_LOGI(TAG, "CSV header created");
        }
    }

    last_date[0] = '\0';

    xTaskCreate(
        sd_csv_write_task,
        "sd_csv_write_task",
        4096,
        NULL,
        5,
        NULL
    );
}

esp_err_t sd_file_loader_init(void)
{

    // 配置 GPIO9 为输出
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << 9),  // GPIO9
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,  // 可选，如果要确保低电平
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);

    // 输出低电平
    gpio_set_level(GPIO_NUM_9, 0);
    esp_err_t ret;

    // Options for mounting the filesystem.
    // If format_if_mount_failed is set to true, SD card will be partitioned and
    // formatted in case when mounting fails.
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
#ifdef CONFIG_EXAMPLE_FORMAT_IF_MOUNT_FAILED
        .format_if_mount_failed = true,
#else
        .format_if_mount_failed = false,
#endif // EXAMPLE_FORMAT_IF_MOUNT_FAILED
        .max_files = 5,
        .allocation_unit_size = 16 * 1024
    };
    sdmmc_card_t *card;
    const char mount_point[] = MOUNT_POINT;
    ESP_LOGI(TAG, "Initializing SD card");

    // Use settings defined above to initialize SD card and mount FAT filesystem.
    // Note: esp_vfs_fat_sdmmc/sdspi_mount is all-in-one convenience functions.
    // Please check its source code and implement error recovery when developing
    // production applications.

    ESP_LOGI(TAG, "Using SDMMC peripheral");

    // By default, SD card frequency is initialized to SDMMC_FREQ_DEFAULT (20MHz)
    // For setting a specific frequency, use host.max_freq_khz (range 400kHz - 40MHz for SDMMC)
    // Example: for fixed frequency of 10MHz, use host.max_freq_khz = 10000;
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
#if CONFIG_EXAMPLE_SDMMC_SPEED_HS
    host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;
#elif CONFIG_EXAMPLE_SDMMC_SPEED_UHS_I_SDR50
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = SDMMC_FREQ_SDR50;
    host.flags &= ~SDMMC_HOST_FLAG_DDR;
#elif CONFIG_EXAMPLE_SDMMC_SPEED_UHS_I_DDR50
    host.slot = SDMMC_HOST_SLOT_0;
    host.max_freq_khz = SDMMC_FREQ_DDR50;
#endif

    // For SoCs where the SD power can be supplied both via an internal or external (e.g. on-board LDO) power supply.
    // When using specific IO pins (which can be used for ultra high-speed SDMMC) to connect to the SD card
    // and the internal LDO power supply, we need to initialize the power supply first.
#if CONFIG_EXAMPLE_SD_PWR_CTRL_LDO_INTERNAL_IO
    sd_pwr_ctrl_ldo_config_t ldo_config = {
        .ldo_chan_id = CONFIG_EXAMPLE_SD_PWR_CTRL_LDO_IO_ID,
    };
    sd_pwr_ctrl_handle_t pwr_ctrl_handle = NULL;

    ret = sd_pwr_ctrl_new_on_chip_ldo(&ldo_config, &pwr_ctrl_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create a new on-chip LDO power control driver");
        return;
    }
    host.pwr_ctrl_handle = pwr_ctrl_handle;
#endif

    // This initializes the slot without card detect (CD) and write protect (WP) signals.
    // Modify slot_config.gpio_cd and slot_config.gpio_wp if your board has these signals.
    sdmmc_slot_config_t slot_config = SDMMC_SLOT_CONFIG_DEFAULT();
#if EXAMPLE_IS_UHS1
    slot_config.flags |= SDMMC_SLOT_FLAG_UHS1;
#endif

    // Set bus width to use:
#ifdef CONFIG_EXAMPLE_SDMMC_BUS_WIDTH_4
    slot_config.width = 4;
#else
    slot_config.width = 1;
#endif

    // On chips where the GPIOs used for SD card can be configured, set them in
    // the slot_config structure:
#ifdef CONFIG_SOC_SDMMC_USE_GPIO_MATRIX
    slot_config.clk = CONFIG_EXAMPLE_PIN_CLK;
    slot_config.cmd = CONFIG_EXAMPLE_PIN_CMD;
    slot_config.d0 = CONFIG_EXAMPLE_PIN_D0;
#ifdef CONFIG_EXAMPLE_SDMMC_BUS_WIDTH_4
    slot_config.d1 = CONFIG_EXAMPLE_PIN_D1;
    slot_config.d2 = CONFIG_EXAMPLE_PIN_D2;
    slot_config.d3 = CONFIG_EXAMPLE_PIN_D3;
#endif  // CONFIG_EXAMPLE_SDMMC_BUS_WIDTH_4
#endif  // CONFIG_SOC_SDMMC_USE_GPIO_MATRIX

    // Enable internal pullups on enabled pins. The internal pullups
    // are insufficient however, please make sure 10k external pullups are
    // connected on the bus. This is for debug / example purpose only.
    slot_config.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    ESP_LOGI(TAG, "Mounting filesystem");
    ret = esp_vfs_fat_sdmmc_mount(mount_point, &host, &slot_config, &mount_config, &card);

    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Failed to mount filesystem. "
                     "If you want the card to be formatted, set the EXAMPLE_FORMAT_IF_MOUNT_FAILED menuconfig option.");
        } else {
            ESP_LOGE(TAG, "Failed to initialize the card (%s). "
                     "Make sure SD card lines have pull-up resistors in place.", esp_err_to_name(ret));
#ifdef CONFIG_EXAMPLE_DEBUG_PIN_CONNECTIONS
            check_sd_card_pins(&config, pin_count);
#endif
        }
        return ret;
    }
    ESP_LOGI(TAG, "Filesystem mounted");

    // Card has been initialized, print its properties
    sdmmc_card_print_info(stdout, card);
    sd_csv_writer_start();   
    sd_success = true;
#if CONFIG_EXAMPLE_SD_PWR_CTRL_LDO_INTERNAL_IO
    ret = sd_pwr_ctrl_del_on_chip_ldo(pwr_ctrl_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to delete the on-chip LDO power control driver");
        return;
    }
#endif

    return ESP_OK;
}

int flash_csv_days_from_earliest()
{
    FILE *f = fopen(csv_file, "r");
    if (!f) {
        ESP_LOGE(TAG, "无法打开 CSV 文件读取");
        return -1;
    }

    char line[128];
    char first_date[11] = ""; // YYYY-MM-DD

    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0') continue;

        char *p = line;
        char *date = strsep(&p, ",");

        if (!date) continue;

        // 跳过表头
        if (strcmp(date, "date") == 0) continue;

        ESP_LOGI(TAG, "读取 date 字段: '%s'", date);

        if (date[0] != '\0') {
            strncpy(first_date, date, sizeof(first_date)-1);
            first_date[sizeof(first_date)-1] = '\0';
            ESP_LOGI(TAG, "使用第一条 date: %s", first_date);
            break;
        }
    }

    fclose(f);

    if (first_date[0] == '\0') {
        ESP_LOGW(TAG, "CSV 中找不到有效日期");
        return -1;
    }

    // 解析 first_date 为 struct tm
    struct tm tm_first = {0};
    if (!strptime(first_date, "%Y-%m-%d", &tm_first)) {
        ESP_LOGE(TAG, "CSV 日期解析失败: '%s'", first_date);
        ESP_LOGI(TAG, "可能原因：\n"
                     "1. CSV 第一条行为空或格式不对\n"
                     "2. date 字段不是 YYYY-MM-DD 格式\n"
                     "3. 前面有 BOM 或不可见字符");
        return -1;
    }

    time_t t_first = mktime(&tm_first);
    if (t_first == (time_t)-1) {
        ESP_LOGE(TAG, "mktime 解析失败: '%s'", first_date);
        return -1;
    }

    // 获取今天日期的 0 点
    time_t now = time(NULL);
    struct tm tm_today;
    localtime_r(&now, &tm_today);
    tm_today.tm_hour = 0;
    tm_today.tm_min  = 0;
    tm_today.tm_sec  = 0;
    time_t t_today = mktime(&tm_today);

    if (t_today == (time_t)-1) {
        ESP_LOGE(TAG, "获取今天日期失败");
        return -1;
    }

    // 计算天数差
    double diff_sec = difftime(t_today, t_first);
    int diff_days = (int)(diff_sec / 86400);

    ESP_LOGI(TAG, "CSV 最早记录日期: %s, 距今天: %d 天", first_date, diff_days);

    return diff_days;
}

int get_flash_interval_sum(int n_days_ago, int interval_sec, interval_status_t *out_status)
{
    if (!out_status || interval_sec <= 0) return -1;

    const char *csv_file = "/littlefs/data.csv";  // Flash 上的 CSV 文件路径

    FILE *f = fopen(csv_file, "r");
    if (!f) {
        ESP_LOGE(TAG, "无法打开 Flash CSV 文件读取");
        return -1;
    }

    char line[128];

    /* 获取目标日期字符串 YYYY-MM-DD */
    char target_str[11];
    time_t now = time(NULL) - n_days_ago * 86400;
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    strftime(target_str, sizeof(target_str), "%Y-%m-%d", &tm_now);

    /* 初始化输出 */
    memset(out_status->interval_sum, 0, sizeof(out_status->interval_sum));
    out_status->timestamp = 0;
    out_status->interval_count = 86400 / interval_sec;
    if (out_status->interval_count > MAX_INTERVALS) out_status->interval_count = MAX_INTERVALS;

    char last_date[11] = "";
    int found_first = 0;

    while (fgets(line, sizeof(line), f)) {

        /* 去掉换行符 */
        line[strcspn(line, "\r\n")] = '\0';

        /* CSV 字段解析 */
        char *p = line;
        char *date_str = strsep(&p, ",");
        char *time_str = strsep(&p, ",");
        char *data_str = strsep(&p, ",");
        char *conf_str = strsep(&p, ",");

        /* 跳过表头或非法行 */
        if (!date_str || strcmp(date_str, "date") == 0) continue;
        if (!time_str || !data_str || !conf_str) continue;

        /* date 为空 → 继承上一条 */
        if (date_str[0] == '\0') {
            if (last_date[0] == '\0') continue;
            date_str = last_date;
        } else {
            strncpy(last_date, date_str, sizeof(last_date) - 1);
            last_date[sizeof(last_date) - 1] = '\0';
        }

        /* 只处理目标日期 */
        if (strcmp(date_str, target_str) != 0) continue;

        /* 解析时间 HH:MM:SS */
        struct tm tm_record = {0};
        if (!strptime(time_str, "%H:%M:%S", &tm_record)) {
            ESP_LOGW(TAG, "时间解析失败: %s", time_str);
            continue;
        }
        tm_record.tm_year = tm_now.tm_year;
        tm_record.tm_mon  = tm_now.tm_mon;
        tm_record.tm_mday = tm_now.tm_mday;

        time_t ts = mktime(&tm_record);
        if (ts == (time_t)-1) continue;

        /* 记录当天第一条记录时间 */
        if (!found_first) {
            out_status->timestamp = ts;
            found_first = 1;
        }

        /* 计算区间索引 */
        int idx = (tm_record.tm_hour * 3600 + tm_record.tm_min * 60 + tm_record.tm_sec) / interval_sec;
        if (idx < 0 || idx >= out_status->interval_count) continue;

        double data = atof(data_str);
        double conf = atof(conf_str);

        out_status->interval_sum[idx] += data * conf;
    }

    fclose(f);

    if (!found_first) {
        ESP_LOGW(TAG, "目标日期无有效记录: %s", target_str);
        return -1;
    }

    return 0;
}

// 获取今日的time_status_t
int get_flash_time_status(int n_days_ago, time_status_t *out_status)
{
    if (!out_status) return -1;

    FILE *f = fopen(csv_file, "r");
    if (!f) {
        ESP_LOGE(TAG, "无法打开 CSV 文件读取");
        return -1;
    }

    char line[128];

    /* 获取今天日期字符串 YYYY-MM-DD */
    char today_str[11];
    time_t now = time(NULL);
    now -= n_days_ago * 86400;
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    strftime(today_str, sizeof(today_str), "%Y-%m-%d", &tm_now);

    /* 初始化输出 */
    memset(out_status->states, 0, sizeof(out_status->states));
    out_status->timestamp = 0;

    char last_date[11] = "";   // 用于继承 date
    int found_first = 0;
    time_t first_ts = 0;

    while (fgets(line, sizeof(line), f)) {

        /* 去掉换行符 */
        line[strcspn(line, "\r\n")] = '\0';

        /* CSV 字段解析 */
        char *p = line;
        char *date     = strsep(&p, ",");
        char *time_str = strsep(&p, ",");
        char *data_str = strsep(&p, ",");
        char *conf_str = strsep(&p, ",");

        if (!time_str || !data_str || !conf_str) {
            ESP_LOGW(TAG, "无效行: %s", line);
            continue;
        }

        /* date 为空 → 继承上一条 */
        if (date[0] == '\0') {
            if (last_date[0] == '\0') {
                // 第一行就没 date，没法解析
                continue;
            }
            date = last_date;
        } else {
            strncpy(last_date, date, sizeof(last_date) - 1);
            last_date[sizeof(last_date) - 1] = '\0';
        }

        /* 只处理今天的数据 */
        if (strcmp(date, today_str) != 0) {
            continue;
        }

        /* 解析时间 */
        struct tm tm_record = {0};
        if (!strptime(time_str, "%H:%M:%S", &tm_record)) {
            ESP_LOGW(TAG, "时间解析失败: %s", time_str);
            continue;
        }

        tm_record.tm_year = tm_now.tm_year;
        tm_record.tm_mon  = tm_now.tm_mon;
        tm_record.tm_mday = tm_now.tm_mday;

        time_t ts = mktime(&tm_record);
        if (ts == (time_t)-1) continue;

        /* 记录第一条时间作为起点 */
        if (!found_first) {
            first_ts = ts;
            out_status->timestamp = first_ts;
            found_first = 1;
        }

        /* 计算 10 分钟区间索引 */
        int index = (int)((ts - first_ts) / LONG_TIME_INTERVAL);
        if (index < 0 || index >= STATUS_LENGTH) {
            continue;
        }

        int data = atoi(data_str);

        if (data > 0) {
            out_status->states[index] = 1;  // 只要出现过 >0 即 ACTIVE
        }
    }

    fclose(f);

    return 0;
}

static void flash_csv_write_task(void *arg)
{
    while (1) {
        char current_date[11]; // YYYY-MM-DD
        char current_time[9];  // HH:MM:SS

        get_datetime_strings(current_date, sizeof(current_date),
                             current_time, sizeof(current_time));

        /* 统计 CSV 行数 */
        int line_count = 0;
        FILE *f_check = fopen(csv_file, "r");
        if (f_check) {
            char line[128];
            while (fgets(line, sizeof(line), f_check)) {
                line_count++;
            }
            fclose(f_check);
        }

        /* 如果超过最大行数 → 清空 CSV */
        if (line_count >= CSV_MAX_LINES) {
            ESP_LOGW(TAG, "CSV 行数达到 %d，清空文件", line_count);

            FILE *f_clear = fopen(csv_file, "w");  // ⚠️ 清空
            if (f_clear) {
                /* 如果你有表头，可以在这里重新写 */
                fprintf(f_clear, "date,time,data,confidence\n");
                fclose(f_clear);
            }

            /* 重置状态 */
            last_date[0] = '\0';
            line_count = 1;  // 已写入表头
        }

        /* 追加写入 */
        FILE *f = fopen(csv_file, "a");
        if (!f) {
            ESP_LOGE(TAG, "无法打开 CSV 文件写入");
            vTaskDelay(pdMS_TO_TICKS(FLASH_WRITE_INTERVAL_MS));
            continue;
        }

        if (strcmp(current_date, last_date) != 0) {
            strncpy(last_date, current_date, sizeof(last_date) - 1);
            last_date[sizeof(last_date) - 1] = '\0';

            fprintf(f, "%s,%s,%d,%.3f\n",
                    current_date,
                    current_time,
                    active_count,
                    active_count > 0 ? confidence_sum / active_count : 0.0f);

            ESP_LOGI(TAG,
                     "写入 CSV: %s,%s,%d,%.3f (新日期) 行=%d",
                     current_date,
                     current_time,
                     active_count,
                     active_count > 0 ? confidence_sum / active_count : 0.0f,
                     line_count + 1);
        } else {
            fprintf(f, ",%s,%d,%.3f\n",
                    current_time,
                    active_count,
                    active_count > 0 ? confidence_sum / active_count : 0.0f);

            ESP_LOGI(TAG,
                     "写入 CSV: [同日期],%s,%d,%.3f 行=%d",
                     current_time,
                     active_count,
                     active_count > 0 ? confidence_sum / active_count : 0.0f,
                     line_count + 1);
        }

        fclose(f);

        /* 重置统计 */
        active_count = 0;
        confidence_sum = 0.0f;

        vTaskDelay(pdMS_TO_TICKS(FLASH_WRITE_INTERVAL_MS));
    }
}

void flash_init()
{
    ESP_LOGI(TAG, "Initializing LittleFS");

    // 配置 LittleFS
    esp_vfs_littlefs_conf_t conf = {
        .base_path = "/littlefs",
        .partition_label = "storage",
        .format_if_mount_failed = true,
        .dont_mount = false,
    };

    esp_err_t ret = esp_vfs_littlefs_register(&conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize LittleFS (%s)", esp_err_to_name(ret));
        return;
    }
}

void flash_file_loader_init(void)
{
    ESP_LOGI(TAG, "Initializing LittleFS");

    // 配置 LittleFS
    esp_vfs_littlefs_conf_t conf = {
        .base_path = "/littlefs",
        .partition_label = "storage",
        .format_if_mount_failed = true,
        .dont_mount = false,
    };

    esp_err_t ret = esp_vfs_littlefs_register(&conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize LittleFS (%s)", esp_err_to_name(ret));
        return;
    }
    // 打印分区信息
    size_t total = 0, used = 0;
    ret = esp_littlefs_info(conf.partition_label, &total, &used);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get partition info (%s)", esp_err_to_name(ret));
        esp_littlefs_format(conf.partition_label);
    } else {
        ESP_LOGI(TAG, "Partition size: total: %d, used: %d", total, used);
    }

    // 清空CSV文件并写入新表头
    struct stat st;
    if (stat(csv_file, &st) != 0 || CLEAR_CSV_ON_START) {
    FILE *f = fopen(csv_file, "w");
    if (f == NULL) {
        ESP_LOGE(TAG, "无法创建 CSV 文件");
    } else {
        // 修改表头为 date,time,data,confidence
        fprintf(f, "date,time,data,confidence\n");
        fclose(f);
        ESP_LOGI(TAG, "CSV文件已清空，新表头: date,time,data,confidence");
    }
    }
    
    // 初始化上一次日期为空字符串
    last_date[0] = '\0';
    
    // 创建 FreeRTOS 任务执行循环写 CSV
    // xTaskCreate(flash_csv_write_task, "flash_csv_write_task", 4096, NULL, 5, NULL);
}

bool alarm_state_write(const alarm_state_t *state)
{
    if (!state) return false;

    FILE *f = fopen(ALARM_STATE_FILE, "w");
    if (!f) {
        ESP_LOGE(TAG, "无法打开状态文件写入");
        return false;
    }

    fprintf(f, "wakeup_hour=%d\n", state->wakeup_hour);
    fprintf(f, "wakeup_minute=%d\n", state->wakeup_minute);
    fprintf(f, "alarm_stored_time=%ld\n", (int32_t)state->alarm_stored_time);

    fclose(f);

    ESP_LOGI(TAG, "闹钟状态写入完成, wakeup_hour = %d, wakeup_minute = %d, alarm_stored_time = %d", state->wakeup_hour, state->wakeup_minute, state->alarm_stored_time);
    return true;
}

bool alarm_cfg_write(const alarm_cfg_t *cfg)
{
    if (!cfg) return false;

    FILE *f = fopen(ALARM_CFG_FILE, "w");
    if (!f) {
        ESP_LOGE(TAG, "无法打开配置文件写入");
        return false;
    }

    fprintf(f, "en_weekday=");
    for (int i = 0; i < 7; i++) {
        fprintf(f, "%d", cfg->en_weekday[i] ? 1 : 0);
        if (i < 6) fprintf(f, ",");
    }
    fprintf(f, "\n");

    // fprintf(f, "setting_1=%d\n", cfg->setting_1 ? 1 : 0);
    // fprintf(f, "setting_2=%d\n", cfg->setting_2 ? 1 : 0);
    fprintf(f, "play_media_type=%d\n", cfg->play_media_type);
    fclose(f);

    ESP_LOGI(TAG, "闹钟配置写入完成");
    return true;
}

bool alarm_state_read(alarm_state_t *state)
{
    if (!state) return false;

    FILE *f = fopen(ALARM_STATE_FILE, "r");
    if (!f) {
        ESP_LOGW(TAG, "状态文件不存在，使用默认值");
        return false;
    }

    char line[128];

    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "wakeup_hour=%hd", &state->wakeup_hour) == 1) continue;
        if (sscanf(line, "wakeup_minute=%hd", &state->wakeup_minute) == 1) continue;
        if (sscanf(line, "alarm_stored_time=%ld", &state->alarm_stored_time) == 1) continue;
    }
    fclose(f);
    ESP_LOGI(TAG, "闹钟状态读取完成");
    return true;
}


bool alarm_cfg_read(alarm_cfg_t *cfg)
{
    if (!cfg) return false;

    FILE *f = fopen(ALARM_CFG_FILE, "r");
    if (!f) {
        ESP_LOGW(TAG, "配置文件不存在，使用默认值");
        return false;
    }

    char line[128];

    while (fgets(line, sizeof(line), f)) {

        if (strncmp(line, "en_weekday=", 11) == 0) {
            int d[7] = {0};
            if (sscanf(line + 11, "%d,%d,%d,%d,%d,%d,%d",
                       &d[0], &d[1], &d[2], &d[3],
                       &d[4], &d[5], &d[6]) == 7) {
                for (int i = 0; i < 7; i++) {
                    cfg->en_weekday[i] = d[i] ? true : false;
                }
            }
            continue;
        }

        // if (sscanf(line, "setting_1=%d", (int *)&cfg->setting_1) == 1) continue;
        // if (sscanf(line, "setting_2=%d", (int *)&cfg->setting_2) == 1) continue;
        if (sscanf(line, "play_media_type=%d", (int *)&cfg->play_media_type) == 1) continue;
    }

    fclose(f);
    ESP_LOGI(TAG, "闹钟配置读取完成");
    return true;
}

static esp_csi_hms_handle_t s_hms = NULL;

static void on_motion_start(void *handle, void *usr_data)
{
    (void)usr_data;
    float confidence = esp_csi_hms_get_confidence((esp_csi_hms_handle_t)handle);
    // ESP_LOGI(TAG, "MOTION_START level=%d confidence=%.3f",
    //          esp_csi_hms_get_level((esp_csi_hms_handle_t)handle),
    //          confidence);
    active_count++;
    confidence_sum += confidence;
}

static void on_motion_stop(void *handle, void *usr_data)
{
    (void)usr_data;
    uint32_t t_ms = esp_csi_hms_get_active_time_ms((esp_csi_hms_handle_t)handle);
    // ESP_LOGI(TAG, "MOTI ON_STOP  active_time=%" PRIu32 " ms", t_ms);
}

static void on_motion_end(void *handle, void *usr_data)
{
    (void)usr_data;
    (void)handle;
    // ESP_LOGI(TAG, "MOTION_END");
}

void csi_init(void)
{
    ESP_LOGI(TAG, "Start initializing esp_csi_hms...");
    ESP_ERROR_CHECK(esp_csi_hms_init(&s_hms, 100));
    ESP_ERROR_CHECK(esp_csi_hms_register_cb(s_hms, ESP_CSI_HMS_EVENT_MOTION_START, on_motion_start, NULL));
    ESP_ERROR_CHECK(esp_csi_hms_register_cb(s_hms, ESP_CSI_HMS_EVENT_MOTION_STOP,  on_motion_stop, NULL));
    ESP_ERROR_CHECK(esp_csi_hms_register_cb(s_hms, ESP_CSI_HMS_EVENT_MOTION_END,   on_motion_end, NULL));

    esp_csi_hms_config_t cfg = {
        .confirm_count = CONFIG_ESP_CSI_HMS_CONFIRM_COUNT,
        .active_filter_ms = CONFIG_ESP_CSI_HMS_ACTIVE_FILTER_MS,
        .predict_move_sensitivity = 0.20f,
    };
    ESP_ERROR_CHECK(esp_csi_hms_set_config(s_hms, &cfg));

    ESP_LOGI(TAG, "ready: confirm_count=%d active_filter_ms=%d predict_move_sensitivity=%.2f ",
             CONFIG_ESP_CSI_HMS_CONFIRM_COUNT,
             CONFIG_ESP_CSI_HMS_ACTIVE_FILTER_MS,
             cfg.predict_move_sensitivity);
}


#define CUSTOM_SETTING_NAMESPACE "custom_setting"
#define CUSTOM_SETTING_LEARN_FLAG_KEY "learn_flag"
#define CUSTOM_SETTING_FIRMWARE_VERSION_KEY "fw_version"
#define CUSTOM_SETTING_BUTTON_INDEX_KEY "button_index"
// 使用编译日期和时间作为固件版本标识
#define FIRMWARE_VERSION_STRING __DATE__ " " __TIME__

uint8_t get_custom_setting_learn_flag(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err;
    char stored_version[64] = {0};
    char current_version[64];

    // 把宏定义里面的内容安全的复制到current_version中
    snprintf(current_version, sizeof(current_version), "%s", FIRMWARE_VERSION_STRING);
    ESP_LOGI(TAG, "当前固件版本: %s", current_version);

    // 打开NVS命名空间
    err = nvs_open(CUSTOM_SETTING_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "无法打开NVS命名空间, 返回0");
        return 0;
    }

    // 读取存储的固件版本
    size_t required_size = sizeof(stored_version);
    err = nvs_get_str(nvs_handle, CUSTOM_SETTING_FIRMWARE_VERSION_KEY, stored_version, &required_size);
    ESP_LOGI(TAG, "存储的固件版本: %s", stored_version);

    // 如果版本不匹配或不存在，说明是新固件
    if (err != ESP_OK || strcmp(stored_version, current_version) != 0) {
        ESP_LOGI(TAG, "检测到新固件版本, 学习标志将重置为0");
        err = nvs_set_str(nvs_handle, CUSTOM_SETTING_FIRMWARE_VERSION_KEY, current_version);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "保存固件版本失败: %s", esp_err_to_name(err));
        }
        // 提交更改
        err = nvs_commit(nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "提交NVS更改失败: %s", esp_err_to_name(err));
        }

        err = nvs_set_u8(nvs_handle, CUSTOM_SETTING_LEARN_FLAG_KEY, 0);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "保存学习标志失败: %s", esp_err_to_name(err));
        }
        err = nvs_commit(nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "提交NVS更改失败: %s", esp_err_to_name(err));
        }

        err = nvs_set_i16(nvs_handle, CUSTOM_SETTING_BUTTON_INDEX_KEY, -1);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "保存按钮索引失败: %s", esp_err_to_name(err));
        }
        err = nvs_commit(nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "提交NVS更改失败: %s", esp_err_to_name(err));
        }

        nvs_close(nvs_handle);
        return 0;
    }
    
    // 如果版本一致，说明固件未更新，读取学习标志
    uint8_t learn_flag = 0;
    err = nvs_get_u8(nvs_handle, CUSTOM_SETTING_LEARN_FLAG_KEY, &learn_flag);

    nvs_close(nvs_handle);
    return learn_flag;
}

void set_custom_setting_learn_flag(uint8_t flag)
{
    nvs_handle_t nvs_handle;
    esp_err_t err;
    
    // 打开NVS命名空间
    err = nvs_open(CUSTOM_SETTING_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "无法打开NVS命名空间");
        return;
    }

    err = nvs_set_u8(nvs_handle, CUSTOM_SETTING_LEARN_FLAG_KEY, flag);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "保存学习标志失败: %s", esp_err_to_name(err));
    }

    // 提交更改
    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "提交NVS更改失败: %s", esp_err_to_name(err));
    }

    nvs_close(nvs_handle);
}

void set_custom_setting_button_index(int16_t index)
{
    nvs_handle_t nvs_handle;
    esp_err_t err;
    
    // 打开NVS命名空间
    err = nvs_open(CUSTOM_SETTING_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "无法打开NVS命名空间");
        return;
    }

    err = nvs_set_i16(nvs_handle, CUSTOM_SETTING_BUTTON_INDEX_KEY, index);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "保存按钮索引失败: %s", esp_err_to_name(err));
    }

    // 提交更改
    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "提交NVS更改失败: %s", esp_err_to_name(err));
    }

    ESP_LOGI(TAG, "按钮索引保存完成: %d", index);
    nvs_close(nvs_handle);
}

int16_t get_custom_setting_button_index(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err;
    
    // 打开NVS命名空间
    err = nvs_open(CUSTOM_SETTING_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "无法打开NVS命名空间");
        return -1;
    }

    int16_t index = 0;
    err = nvs_get_i16(nvs_handle, CUSTOM_SETTING_BUTTON_INDEX_KEY, &index);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "读取按钮索引失败: %s", esp_err_to_name(err));
        return -1;
    }

    nvs_close(nvs_handle);
    return index;
}