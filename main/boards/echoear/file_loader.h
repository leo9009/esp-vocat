#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdio.h>
#include <time.h>
#include <string.h>
#include <stdint.h>
#include "ui_events.h"

#define STATUS_LENGTH 144  // 24小时 * 6 = 每10分钟一个状态
typedef struct {
    time_t timestamp;       // 今天最早记录的时间戳
    uint8_t states[STATUS_LENGTH]; // 每10分钟状态
} time_status_t;

#define MAX_INTERVALS 48

typedef struct {
    double interval_sum[MAX_INTERVALS]; // 每个时间段的data*conf总和
    time_t timestamp;                    // 当天第一条记录时间
    int interval_count;                  // 实际时间段数量
} interval_status_t;

typedef struct {
    int16_t wakeup_hour;
    int16_t wakeup_minute;
    int32_t alarm_stored_time;
} alarm_state_t;

typedef struct {
    bool    en_weekday[7];
    // bool    setting_1;
    // bool    setting_2;
    alarm_play_media_type_t play_media_type;
} alarm_cfg_t;

extern int active_count;
extern float confidence_sum;

bool get_sd_status(void);

int sd_csv_days_from_earliest(void);

esp_err_t sd_file_loader_init(void);

int get_sd_time_status(int day_offset, time_status_t *out_status);

int flash_csv_days_from_earliest();

int get_flash_interval_sum(int n_days_ago, int interval_sec, interval_status_t *out_status);

int get_flash_time_status(int n_days_ago, time_status_t *out_status);

int get_sd_interval_sum(int day_offset, int interval_sec, interval_status_t *out_status);

void flash_init();

void flash_file_loader_init(void);

void csi_init(void);

bool alarm_cfg_write(const alarm_cfg_t *cfg);

bool alarm_cfg_read(alarm_cfg_t *cfg);

bool alarm_state_write(const alarm_state_t *state);

bool alarm_state_read(alarm_state_t *state);

uint8_t get_custom_setting_learn_flag(void);

void set_custom_setting_learn_flag(uint8_t flag);

void set_custom_setting_button_index(int16_t index);

int16_t get_custom_setting_button_index(void);

#ifdef __cplusplus
}
#endif

