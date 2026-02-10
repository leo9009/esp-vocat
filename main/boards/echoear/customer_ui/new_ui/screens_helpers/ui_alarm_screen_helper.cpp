#include "ui_alarm_screen_helper.h"
#include "lvgl.h"
#include "screens/ui_alarm_screen.h"
#include "ui_events.h"
#include "esp_log.h"
#include <string>
#include "application.h"
#include "assets/lang_config.h"

extern "C" void alarm_audio_play(alarm_notify_type_t type)
{
    auto &app = Application::GetInstance();
    // auto device_state = app.GetDeviceState();
    // if (device_state == kDeviceStateListening || device_state == kDeviceStateSpeaking) {
    //     app.Schedule([&app]() {
    //         app.SetDeviceState(kDeviceStateIdle);
    //     });
    // }

    // 如果拿不到音频的空闲状态，就没有办法播放音频
    // if (app.GetDeviceState() == kDeviceStateIdle) {
    //     std::string wake_word = Lang::Strings::ALARM_TIMEUP;
    //     // WakeWordInvoke 是调用一段唤醒词，模拟用户的音频输入，让小智进入音频输出状态
    //     app.WakeWordInvoke(wake_word);

    //     app.WakeWordInvoke("今天天气怎么样");

    //     ESP_LOGI("ALARM", "get kDeviceStateIdle, WakeWordInvoke success");
    // } else {
    //     ESP_LOGW("ALARM", "kDeviceState busy");
    // }

    // 只能播放已经定义好的本地音频
    app.PlaySound(Lang::Sounds::OGG_MUYU);
    ESP_LOGI("ALARM", "Alarm audio played");
}