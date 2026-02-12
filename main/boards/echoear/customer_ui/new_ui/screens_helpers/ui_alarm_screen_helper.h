#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "ui_events.h"

void alarm_audio_play_media(alarm_play_media_type_t media_type);
void alarm_audio_play(alarm_notify_type_t type);

#ifdef __cplusplus
}
#endif