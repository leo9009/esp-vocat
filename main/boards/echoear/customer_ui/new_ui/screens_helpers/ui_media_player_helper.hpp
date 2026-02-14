#include "screens/ui_media_player.h"

static const char * MEDIA_PLAYER_TAG = "MEDIA_PLAYER";

inline static void ui_event_media_pic_click_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    if (event_code == LV_EVENT_CLICKED) {
        lv_obj_add_flag(ui_Image17, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(ui_Image18, LV_OBJ_FLAG_HIDDEN);
    } else {
        ESP_LOGI(MEDIA_PLAYER_TAG, "ui_event_media_pic_click_cb, event_code = %d", event_code);
    }
}

inline static void ui_event_media_pause_pic_click_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    if (event_code == LV_EVENT_CLICKED) {
        lv_obj_remove_flag(ui_Image17, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(ui_Image18, LV_OBJ_FLAG_HIDDEN);
    } else {
        ESP_LOGI(MEDIA_PLAYER_TAG, "ui_event_media_pause_pic_click_cb, event_code = %d", event_code);
    }
}

inline static void ui_event_media_pre_button_click_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    
    if (event_code == LV_EVENT_CLICKED) {
        ESP_LOGI(MEDIA_PLAYER_TAG, "ui_event_media_pre_button_click_cb");
        // 
    }
}

inline static void ui_event_media_next_button_click_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    if (event_code == LV_EVENT_CLICKED) {
        ESP_LOGI(MEDIA_PLAYER_TAG, "ui_event_media_next_button_click_cb");
        // 
    }
}

inline static void ui_event_media_arc_value_change_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    if (event_code == LV_EVENT_RELEASED) {
        int value = lv_arc_get_value(ui_Arc1);
        ESP_LOGI(MEDIA_PLAYER_TAG, "ui_event_media_arc_value_change_cb, value = %d", value);
        //
    }
}

inline void ui_media_player_event_callback_register(void)
{
    lv_obj_add_event_cb(ui_Image17, ui_event_media_pic_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ui_Image18, ui_event_media_pause_pic_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ui_Button4, ui_event_media_pre_button_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ui_Button5, ui_event_media_next_button_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ui_Arc1, ui_event_media_arc_value_change_cb, LV_EVENT_RELEASED, NULL);
}