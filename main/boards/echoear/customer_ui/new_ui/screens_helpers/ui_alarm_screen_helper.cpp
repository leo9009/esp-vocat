#include "lvgl.h"
#include "ui_events.h"
#include "esp_log.h"
#include <string>
#include "application.h"
#include "assets/lang_config.h"
#include "file_loader.h"
#include "ui_bridge.h"
#include "ui_cultivate_screen_helper.hpp"

static const char *WakeWord_Weather = "今天天气怎么样";
static const char *WakeWord_Music = "直接播放一小段音乐";
static const char *WakeWord_News = "直接播放一小段新闻";

static const uint16_t FRIENDSHIP_COUNT_ADD = 5;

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

extern "C" void alarm_start_sleep_for_mcp_callback(int32_t end_hour, int32_t end_min)
{
    ESP_LOGI("ALARM", "alarm_start_sleep_for_mcp_callback: end_hour = %d, end_min = %d", end_hour, end_min);
    
    if (end_hour < 0 || end_hour >= 24) {
        ESP_LOGW("ALARM", "Invalid end_hour: %d (must be 0-23)", end_hour);
        return;
    }
    if (end_min < 0 || end_min >= 60) {
        ESP_LOGW("ALARM", "Invalid end_min: %d (must be 0-59)", end_min);
        return;
    }
    
    alarm_state_t g_alarm_state;
    if (!alarm_state_read(&g_alarm_state)) {
        g_alarm_state.wakeup_hour = 7;
        g_alarm_state.wakeup_minute = 30;
        g_alarm_state.alarm_stored_time = 1800;
        alarm_state_write(&g_alarm_state);   // 第一次运行生成文件
    }

    g_alarm_state.wakeup_hour = end_hour;
    g_alarm_state.wakeup_minute = end_min;
    alarm_state_write(&g_alarm_state);

    ui_bridge_switch_page("ALARM_SCREEN");
}

extern "C" void alarm_event_add_fridenship(void)
{
    FriendShipManager& friend_ship_manager = FriendShipManager::GetInstance();
    friend_ship_manager.AddFriendshipForWakeup();
}