#include "led_control.h"
#include "screens/ui_music_player.h"
#include "application.h"
#include "esp_log.h"
#include "board.h"
#include "EchoEar.h"
#include "led_control.h"

static const char * MUSIC_TAG = "MUSIC_PLAYER";
static const char * WakeWord_Music = "直接播放一小段音乐";
static const char * WakeWord_PreMusic = "直接播放上一首音乐";
static const char * WakeWord_NextMusic = "直接播放下一首音乐";


inline static void play_music_from_agent(void)
{
    auto &app = Application::GetInstance();
    auto device_state = app.GetDeviceState();
    
    if (device_state == kDeviceStateListening || device_state == kDeviceStateSpeaking) {
        app.Schedule([&app]() {
            app.SetDeviceState(kDeviceStateIdle);
        });
    }
    else {
        ESP_LOGW(MUSIC_TAG, "kDeviceState busy: %d", device_state);
    }

    vTaskDelay(pdMS_TO_TICKS(100));

    if (app.GetDeviceState() == kDeviceStateIdle) {

        app.WakeWordInvoke(WakeWord_Music);

        ESP_LOGI(MUSIC_TAG, "get kDeviceStateIdle, WakeWordInvoke success");
    } else {
        ESP_LOGW(MUSIC_TAG, "kDeviceState busy after set to idle: %d", device_state);
    }
}

inline static void pause_music_from_agent(void)
{
    auto &app = Application::GetInstance();
    auto device_state = app.GetDeviceState();
    
    if (device_state == kDeviceStateListening || device_state == kDeviceStateSpeaking) {
        app.Schedule([&app]() {
            app.SetDeviceState(kDeviceStateIdle);
        });
    }
    else {
        ESP_LOGW(MUSIC_TAG, "kDeviceState busy: %d", device_state);
    }    
}

inline static void ui_event_music_player_pic_click_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    ESP_LOGI(MUSIC_TAG, "ui_event_music_player_pic_click_cb");
    if (event_code == LV_EVENT_CLICKED) {
        lv_obj_add_flag(ui_Image8, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(ui_Image9, LV_OBJ_FLAG_HIDDEN);
        play_music_from_agent();
    } else {
        ESP_LOGI(MUSIC_TAG, "ui_event_music_player_pic_click_cb, event_code = %d", event_code);
    }
}

inline static void ui_event_music_pause_pic_click_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    ESP_LOGI(MUSIC_TAG, "ui_event_music_pause_pic_click_cb");
    if (event_code == LV_EVENT_CLICKED) {
        lv_obj_remove_flag(ui_Image8, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(ui_Image9, LV_OBJ_FLAG_HIDDEN);
        pause_music_from_agent();
    } else {
        ESP_LOGI(MUSIC_TAG, "ui_event_music_pause_pic_click_cb, event_code = %d", event_code);
    }
}

inline static void ui_event_music_pre_pic_click_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    
    if (event_code == LV_EVENT_CLICKED) {
        ESP_LOGI(MUSIC_TAG, "ui_event_music_pre_pic_click_cb");
        // 
        // 没有在Board基类中定义GetLedControl方法，所以需要强制转换为EspS3Cat类型
        auto& board = static_cast<EspS3Cat&>(Board::GetInstance());
        LedControl* led_control = board.GetLedControl();
        if (led_control != nullptr) {
            led_control->OffLed();
        }
    }
}

inline static void ui_event_music_next_pic_click_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    ESP_LOGI(MUSIC_TAG, "ui_event_music_next_pic_click_cb");
    if (event_code == LV_EVENT_CLICKED) {
        ESP_LOGI(MUSIC_TAG, "ui_event_music_next_pic_click_cb");
        // 
        auto& board = static_cast<EspS3Cat&>(Board::GetInstance());
        LedControl* led_control = board.GetLedControl();
        if (led_control != nullptr) {
            led_control->SetLed(BLINK_LOW_POWER);
        }
    }
}

inline static void ui_event_music_arc_value_change_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    if (event_code == LV_EVENT_RELEASED) {
        int value = lv_arc_get_value(ui_Arc2);
        ESP_LOGI(MUSIC_TAG, "ui_event_music_arc_value_change_cb, value = %d", value);
        //
        auto& board = static_cast<EspS3Cat&>(Board::GetInstance());
        LedControl* led_control = board.GetLedControl();
        if (led_control != nullptr) {
            led_control->SetLed(BLINK_DEVELOP_MODE);
        }
    }
}

inline void ui_music_player_event_callback_register(void)
{
    lv_obj_add_event_cb(ui_Image8, ui_event_music_player_pic_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ui_Image9, ui_event_music_pause_pic_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ui_Button2, ui_event_music_pre_pic_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ui_Button3, ui_event_music_next_pic_click_cb, LV_EVENT_CLICKED, NULL);
    // lv_obj_add_event_cb(ui_Arc2, ui_event_music_arc_value_change_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(ui_Arc2, ui_event_music_arc_value_change_cb, LV_EVENT_RELEASED, NULL);
}