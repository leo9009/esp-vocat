#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "ui_events.h"

void alarm_audio_play_media(alarm_play_media_type_t media_type);
void alarm_audio_play(alarm_notify_type_t type);
void alarm_event_add_fridenship(void);

/**
 * @brief Show sleep timer page with specified end time
 *
 * Configures the sleep timer with current time as start time and specified end time,
 * and switches to the sleep page.
 *
 * @param end_hour End hour (0-23)
 * @param end_min  End minute (0-59)
 */
 void alarm_start_sleep_for_mcp_callback(int32_t end_hour, int32_t end_min);

#ifdef __cplusplus
}
#endif