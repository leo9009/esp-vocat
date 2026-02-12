#include "lvgl.h"
#include "ui_events.h"
#include "esp_log.h"
#include <string>
#include "application.h"
#include "assets/lang_config.h"

static const char *WakeWord_Weather = "今天天气怎么样";
static const char *WakeWord_Music = "直接播放一小段音乐";
static const char *WakeWord_News = "直接播放一小段新闻";

extern "C" void alarm_audio_play_media(alarm_play_media_type_t media_type)
{
    if (media_type == ALARM_PLAY_MEDIA_TYPE_NONE) {
        return;
    }

    auto &app = Application::GetInstance();
    auto device_state = app.GetDeviceState();
    
    // app.ToggleChatState();

    if (device_state == kDeviceStateListening || device_state == kDeviceStateSpeaking) {
        app.Schedule([&app]() {
            app.SetDeviceState(kDeviceStateIdle);
        });
    }
    else {
        ESP_LOGW("ALARM", "kDeviceState busy: %d", device_state);
    }

    vTaskDelay(pdMS_TO_TICKS(100));

    // 如果拿不到音频的空闲状态，就没有办法播放音频
    if (app.GetDeviceState() == kDeviceStateIdle) {

        // std::string wake_word = Lang::Strings::ALARM_TIMEUP;
        // WakeWordInvoke 是调用一段唤醒词，模拟用户的音频输入，让小智进入音频输出状态
        // app.WakeWordInvoke(wake_word);

        if (media_type == ALARM_PLAY_MEDIA_TYPE_WEATHER) {
            app.WakeWordInvoke(WakeWord_Weather);
        } else if (media_type == ALARM_PLAY_MEDIA_TYPE_MUSIC) {
            app.WakeWordInvoke(WakeWord_Music);
        } else if (media_type == ALARM_PLAY_MEDIA_TYPE_NEWS) {
            app.WakeWordInvoke(WakeWord_News);
        } else {
            ESP_LOGW("ALARM", "Unknown media type: %d", media_type);
        }

        ESP_LOGI("ALARM", "get kDeviceStateIdle, WakeWordInvoke success");
    } else {
        ESP_LOGW("ALARM", "kDeviceState busy after set to idle: %d", device_state);
    }
}

extern "C" void alarm_audio_play(alarm_notify_type_t type)
{
    auto &app = Application::GetInstance();

    // 只能播放已经定义好的本地音频
    // app.PlaySound(Lang::Sounds::OGG_MUYU);
    // ESP_LOGI("ALARM", "Alarm audio played");

    auto device_state = app.GetDeviceState();
    if (device_state == kDeviceStateListening || device_state == kDeviceStateSpeaking) {
        app.Schedule([&app]() {
            app.SetDeviceState(kDeviceStateIdle);
        });
    }
    else {
        ESP_LOGW("ALARM", "kDeviceState busy: %d", device_state);
    }

    vTaskDelay(pdMS_TO_TICKS(100));

    // 根据提醒类型播放不同的音频
    switch (type) {
        case ALARM_NOTIFY_SLEEP:
            // 播放睡觉提醒音频
            app.PlaySound(Lang::Sounds::OGG_ALARM_SLEEP);
            ESP_LOGI("ALARM", "Playing sleep alarm audio");
            break;
        case ALARM_NOTIFY_WAKE:
            app.PlaySound(Lang::Sounds::OGG_ALARM_WAKEUP);
            ESP_LOGI("ALARM", "Playing wake alarm audio");
            break;
        default:
            ESP_LOGW("ALARM", "Unknown alarm type: %d", type);
            break;
    }
}