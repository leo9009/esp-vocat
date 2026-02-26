#include <string.h>  
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "custom_ui.h"
#include "alarm_api.h"
//#include "csi_ui/ui/ui.h"
#include "csi_hms.h"
#include "new_ui/ui.h"
#include "../app_weather.h"
#include "ui_bridge.h"
#include "new_ui/screens_helpers/event_register.hpp"
#include "new_ui/screens/ui_custom_screen.h"
#include "new_ui/screens_helpers/ui_cultivate_screen_helper.hpp"
#include "file_loader.h"

#define TAG "custom_ui"

// ============================================================================
// Type Definitions
// ============================================================================
// ============================================================================
// Static Variables
// ============================================================================

static bool custom_ui_page_switch_callback(const char *pre_page, void *user_data)
{
    const char *current_page = ui_bridge_get_current_page();
    if (current_page != NULL && strcmp(current_page, "TIME_SCREEN") == 0 &&
            (pre_page == NULL || strcmp(pre_page, "TIME_SCREEN") != 0)) {
        time_screen_task_start();
    }
    if (pre_page != NULL && strcmp(pre_page, "TIME_SCREEN") == 0 &&
            (current_page == NULL || strcmp(current_page, "TIME_SCREEN") != 0)) {
        time_screen_task_stop();
    }
    // 删掉对pre_page的判断，防止从本页面切到本页面，但是数据没有刷新的情况
    if (current_page != NULL && strcmp(current_page, "CSI_SCREEN") == 0) {
        update_hms_chart(0);
    }
    if (current_page != NULL && strcmp(current_page, "ALARM_SCREEN") == 0 &&
            (pre_page == NULL || strcmp(pre_page, "ALARM_SCREEN") != 0)) {
        alarm_screen_task_start();
    }
    if (current_page != NULL && strcmp(current_page, "ALARM_SWITCH") == 0 &&
            (pre_page == NULL || strcmp(pre_page, "ALARM_SWITCH") != 0)) {
        read_alarm_settings();
    }
    if (pre_page != NULL && strcmp(pre_page, "POMODORO") == 0 &&
            (current_page == NULL || strcmp(current_page, "POMODORO") != 0)) {
        pomodoro_timer_stop();
    }
    if (current_page != NULL && strcmp(current_page, "POMODORO") == 0 &&
            (pre_page == NULL || strcmp(pre_page, "POMODORO") != 0)) {
        pomodoro_timer_start(120);
    }
    if (current_page != NULL && strcmp(current_page, "POMODORO_SCREEN1") == 0 &&
            (pre_page == NULL || strcmp(pre_page, "POMODORO_SCREEN1") != 0)) {
        pomodoro1_timer_start(120);
    }
    if (pre_page != NULL && strcmp(pre_page, "POMODORO_SCREEN1") == 0 &&
            (current_page == NULL || strcmp(current_page, "POMODORO_SCREEN1") != 0)) {
        pomodoro1_timer_stop();
    }
    // 如果切出闹钟页面，关闭 alarm_screen_task
    if (pre_page != NULL && strcmp(pre_page, "ALARM_SCREEN") == 0 &&
            (current_page == NULL || strcmp(current_page, "ALARM_SCREEN") != 0)) {
        ESP_LOGI(TAG,  "alarm_screen_task stop");
        alarm_screen_task_stop();
    }
    if (current_page != NULL && strcmp(current_page, "CUSTOM_SCREEN") == 0 &&
            (pre_page == NULL || strcmp(pre_page, "CUSTOM_SCREEN") != 0)) {
        uint8_t learn_flag = get_custom_setting_learn_flag();
        if (learn_flag == 0) {
            update_containers(0);
            ESP_LOGI(TAG, "学习标志为0, 设置custom_screen_state为0");
        } else {
            update_containers(2);
            ESP_LOGI(TAG, "学习标志为1,设置custom_screen_state为2");
        }
        uint16_t button_index = get_custom_setting_button_index();
        if (button_index != -1) {
            set_custom_button_index(button_index);
        }
    }
    return false;  /* Use default switch */
}

void custom_ui_create(void)
{
    /* Create and register pomodoro container */
    // ui_bridge_register_page("TIME_SCREEN", ui_Time_Screen_screen_init, true, NULL);
    // ui_bridge_register_page(PAGE_MUYU, alarm_muyu_create_with_parent, true, NULL);
    // ui_bridge_register_page("CSI_SCREEN", ui_csi_screen_screen_init, true, NULL);
    // ui_bridge_register_page("CSI_LINECHART", ui_csi_linechart_Screen_screen_init, false, NULL);
    // ui_bridge_register_page("ALARM_SCREEN", ui_alarm_screen_screen_init, true, NULL);
    // ui_bridge_register_page("ALARM_SWITCH", ui_alarm_switch_screen_screen_init, false, NULL);
    // ui_bridge_register_page("POMODORO", ui_pomodoro_screen_screen_init, true, settings_page_on_exit);
    // // ui_bridge_register_page("POMODORO_INFO", ui_pomodoro_info_screen_screen_init, true, NULL);
    // // ui_bridge_register_page("ALARM_INFO", ui_alarm_info_screen_screen_init, true, NULL);
    // // ui_bridge_register_page("CULTIVATE_INFO", ui_cultivate_info_screen_screen_init, true, NULL);
    // // ui_bridge_register_page("ECHOEAR_INFO", ui_echoear_info_screen_screen_init, true, NULL);
    // ui_bridge_register_page("CUSTOM_SCREEN", ui_custom_screen_screen_init, true, NULL);
    // ui_bridge_register_page("CULTIVATE_SCREEN", ui_cultivate_screen_screen_init, true, NULL);

    s_page_map["TIME_SCREEN"] = ui_bridge_register_page2("TIME_SCREEN", ui_Time_Screen_screen_init, 
        nullptr, NULL, NULL, NULL, NULL, NULL);
    s_page_map[PAGE_MUYU] = ui_bridge_register_page2(PAGE_MUYU, alarm_muyu_create_with_parent, 
        nullptr, NULL, NULL, NULL, NULL, NULL);
    s_page_map["CSI_SCREEN"] = ui_bridge_register_page2("CSI_SCREEN", ui_csi_screen_screen_init, 
        ui_csi_event_callback_register, NULL, NULL, NULL, NULL, NULL);
    s_page_map["CSI_LINECHART"] = ui_bridge_register_page2("CSI_LINECHART", ui_csi_linechart_Screen_screen_init, 
        ui_csi_linechart_Screen_event_callback_register, NULL, NULL, NULL, NULL, NULL);
    s_page_map["ALARM_SCREEN"] = ui_bridge_register_page2("ALARM_SCREEN", ui_alarm_screen_screen_init, 
        nullptr, NULL, NULL, NULL, NULL, NULL);
    s_page_map["ALARM_SWITCH"] = ui_bridge_register_page2("ALARM_SWITCH", ui_alarm_switch_screen_screen_init, 
        nullptr,  NULL, NULL, NULL, NULL, NULL);
    s_page_map["POMODORO"] = ui_bridge_register_page2("POMODORO", ui_pomodoro_screen_screen_init, 
        nullptr, NULL, NULL, NULL, NULL, settings_page_on_exit);
    s_page_map["POMODORO_SCREEN1"] = ui_bridge_register_page2("POMODORO_SCREEN1", ui_pomodoro_screen1_screen_init, 
        nullptr, NULL, NULL, NULL, NULL, settings_page_on_exit1);
    s_page_map["POMODORO_INFO"] = ui_bridge_register_page2("POMODORO_INFO", ui_pomodoro_info_screen_screen_init, 
        nullptr, NULL, NULL, NULL, NULL, NULL);
    s_page_map["ALARM_INFO"] = ui_bridge_register_page2("ALARM_INFO", ui_alarm_info_screen_screen_init, 
        nullptr, NULL, NULL, NULL, NULL, NULL);
    s_page_map["CULTIVATE_INFO"] = ui_bridge_register_page2("CULTIVATE_INFO", ui_cultivate_info_screen_screen_init, 
        nullptr, NULL, NULL, NULL, NULL, NULL);
    s_page_map["ECHOEAR_INFO"] = ui_bridge_register_page2("ECHOEAR_INFO", ui_echoear_info_screen_screen_init, 
        nullptr, NULL, NULL, NULL, NULL, NULL);
    s_page_map["CUSTOM_SCREEN"] = ui_bridge_register_page2("CUSTOM_SCREEN", ui_custom_screen_screen_init, 
        nullptr, NULL, NULL, NULL, NULL, NULL);
    s_page_map["CULTIVATE_SCREEN"] = ui_bridge_register_page2("CULTIVATE_SCREEN", ui_cultivate_screen_screen_init, 
        ui_cultivate_screen_event_callback_register, NULL, NULL, NULL, NULL, NULL);

    s_page_map["MUSIC_PLAYER"] = ui_bridge_register_page2("MUSIC_PLAYER", ui_music_player_screen_init_with_parent, 
        ui_music_player_event_callback_register, NULL, NULL, NULL, NULL, NULL);
    s_page_map["MEDIA_PLAYER"] = ui_bridge_register_page2("MEDIA_PLAYER", ui_media_player_screen_init_with_parent, 
        ui_media_player_event_callback_register, NULL, NULL, NULL, NULL, NULL);
    s_page_map["PLAYER_INFO_SCREEN1"] = ui_bridge_register_page2("PLAYER_INFO_SCREEN1", ui_player_info_screen1_screen_init_with_parent, 
        nullptr, NULL, NULL, NULL, NULL, NULL);

    s_page_map[UI_BRIDGE_PAGE_HOME]->prev = s_page_map["CULTIVATE_SCREEN"];
    s_page_map[UI_BRIDGE_PAGE_HOME]->next = s_page_map["POMODORO"];
    s_page_map[UI_BRIDGE_PAGE_HOME]->up = s_page_map["ECHOEAR_INFO"];
    s_page_map[UI_BRIDGE_PAGE_HOME]->down = s_page_map["TIME_SCREEN"];

    s_page_map["CULTIVATE_SCREEN"]->prev = s_page_map["MUSIC_PLAYER"];
    s_page_map["CULTIVATE_SCREEN"]->next = s_page_map[UI_BRIDGE_PAGE_HOME];
    s_page_map["CULTIVATE_SCREEN"]->up = s_page_map["CULTIVATE_INFO"];
    s_page_map["CULTIVATE_SCREEN"]->down = nullptr;

    s_page_map["MUSIC_PLAYER"]->prev = s_page_map["CUSTOM_SCREEN"];
    s_page_map["MUSIC_PLAYER"]->next = s_page_map["CULTIVATE_SCREEN"];
    s_page_map["MUSIC_PLAYER"]->up = s_page_map["PLAYER_INFO_SCREEN1"];
    s_page_map["MUSIC_PLAYER"]->down = s_page_map["MEDIA_PLAYER"];

    s_page_map["MEDIA_PLAYER"]->prev = nullptr;
    s_page_map["MEDIA_PLAYER"]->next = nullptr;
    s_page_map["MEDIA_PLAYER"]->up = s_page_map["MUSIC_PLAYER"];
    s_page_map["MEDIA_PLAYER"]->down = nullptr;

    s_page_map["PLAYER_INFO_SCREEN1"]->prev = nullptr;
    s_page_map["PLAYER_INFO_SCREEN1"]->next = nullptr;
    s_page_map["PLAYER_INFO_SCREEN1"]->up = nullptr;
    s_page_map["PLAYER_INFO_SCREEN1"]->down = s_page_map["MUSIC_PLAYER"];

    s_page_map["ECHOEAR_INFO"]->prev = nullptr;
    s_page_map["ECHOEAR_INFO"]->next = nullptr;
    s_page_map["ECHOEAR_INFO"]->up = nullptr;
    s_page_map["ECHOEAR_INFO"]->down = s_page_map[UI_BRIDGE_PAGE_HOME];

    s_page_map["POMODORO"]->prev = s_page_map[UI_BRIDGE_PAGE_HOME];   
    s_page_map["POMODORO"]->next = s_page_map["ALARM_SCREEN"];
    s_page_map["POMODORO"]->up = s_page_map["POMODORO_INFO"];
    s_page_map["POMODORO"]->down = s_page_map["POMODORO_SCREEN1"];

    s_page_map["POMODORO_SCREEN1"]->prev = nullptr;
    s_page_map["POMODORO_SCREEN1"]->next = nullptr;
    s_page_map["POMODORO_SCREEN1"]->up = s_page_map["POMODORO"];
    s_page_map["POMODORO_SCREEN1"]->down = nullptr;

    s_page_map["TIME_SCREEN"]->prev = nullptr;
    s_page_map["TIME_SCREEN"]->next = nullptr;
    s_page_map["TIME_SCREEN"]->up = s_page_map[UI_BRIDGE_PAGE_HOME];
    s_page_map["TIME_SCREEN"]->down = s_page_map["CSI_SCREEN"];

    s_page_map["CSI_SCREEN"]->prev = nullptr;
    s_page_map["CSI_SCREEN"]->next = nullptr;
    s_page_map["CSI_SCREEN"]->up = s_page_map["TIME_SCREEN"];
    s_page_map["CSI_SCREEN"]->down = nullptr;

    s_page_map["ALARM_SCREEN"]->prev = s_page_map["POMODORO"];
    s_page_map["ALARM_SCREEN"]->next = s_page_map[PAGE_MUYU];
    s_page_map["ALARM_SCREEN"]->up = s_page_map["ALARM_INFO"];
    s_page_map["ALARM_SCREEN"]->down = s_page_map["ALARM_SWITCH"];

    s_page_map["ALARM_SWITCH"]->prev = nullptr;
    s_page_map["ALARM_SWITCH"]->next = nullptr;
    s_page_map["ALARM_SWITCH"]->up = s_page_map["ALARM_SCREEN"];
    s_page_map["ALARM_SWITCH"]->down = nullptr;

    s_page_map["ALARM_INFO"]->prev = nullptr;
    s_page_map["ALARM_INFO"]->next = nullptr;
    s_page_map["ALARM_INFO"]->up = nullptr;
    s_page_map["ALARM_INFO"]->down = s_page_map["ALARM_SCREEN"];

    s_page_map["POMODORO_INFO"]->prev = nullptr;
    s_page_map["POMODORO_INFO"]->next = nullptr;
    s_page_map["POMODORO_INFO"]->up = nullptr;
    s_page_map["POMODORO_INFO"]->down = s_page_map["POMODORO"];

    s_page_map["CULTIVATE_INFO"]->prev = nullptr;
    s_page_map["CULTIVATE_INFO"]->next = nullptr;
    s_page_map["CULTIVATE_INFO"]->up = nullptr;
    s_page_map["CULTIVATE_INFO"]->down = s_page_map["CULTIVATE_SCREEN"];

    s_page_map["CUSTOM_SCREEN"]->prev = nullptr;
    s_page_map["CUSTOM_SCREEN"]->next = s_page_map["MUSIC_PLAYER"];
    s_page_map["CUSTOM_SCREEN"]->up = nullptr;
    s_page_map["CUSTOM_SCREEN"]->down = nullptr;

    // 增加木鱼 page 到闹钟的下一个节点
    s_page_map[PAGE_MUYU]->prev = s_page_map["ALARM_SCREEN"];
    s_page_map[PAGE_MUYU]->next = nullptr;
    s_page_map[PAGE_MUYU]->up = nullptr;
    s_page_map[PAGE_MUYU]->down = nullptr;

    ui_bridge_set_page_switch_callback(custom_ui_page_switch_callback, NULL);
}
