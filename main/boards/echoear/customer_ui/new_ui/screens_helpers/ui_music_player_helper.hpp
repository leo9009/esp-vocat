#include "screens/ui_music_player.h"

static const char * MUSIC_TAG = "MUSIC_PLAYER";

inline static void ui_event_music_player_pic_click_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    ESP_LOGI(MUSIC_TAG, "ui_event_music_player_pic_click_cb");
    if (event_code == LV_EVENT_CLICKED) {
        lv_obj_add_flag(ui_Image8, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(ui_Image9, LV_OBJ_FLAG_HIDDEN);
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
    }
}

inline static void ui_event_music_next_pic_click_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    ESP_LOGI(MUSIC_TAG, "ui_event_music_next_pic_click_cb");
    if (event_code == LV_EVENT_CLICKED) {
        ESP_LOGI(MUSIC_TAG, "ui_event_music_next_pic_click_cb");
        // 
    }
}

inline static void ui_event_music_arc_value_change_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    if (event_code == LV_EVENT_RELEASED) {
        int value = lv_arc_get_value(ui_Arc2);
        ESP_LOGI(MUSIC_TAG, "ui_event_music_arc_value_change_cb, value = %d", value);
        //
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