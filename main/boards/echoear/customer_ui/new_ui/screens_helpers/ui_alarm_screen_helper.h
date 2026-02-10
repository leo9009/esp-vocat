#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"
#include "screens/ui_alarm_screen.h"

void alarm_audio_play(alarm_notify_type_t type);

#ifdef __cplusplus
}
#endif