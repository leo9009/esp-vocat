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
#include "application.h"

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
    if (current_page != NULL && strcmp(current_page, "CSI_SCREEN") == 0 &&
            (pre_page == NULL || strcmp(pre_page, "CSI_SCREEN") != 0)) {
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
    return false;  /* Use default switch */
}

void custom_ui_create(void)
{
    /* Create and register pomodoro container */
    ui_bridge_register_page("TIME_SCREEN", ui_Time_Screen_screen_init, true, NULL);
    ui_bridge_register_page(PAGE_MUYU, alarm_muyu_create_with_parent, true, NULL);
    ui_bridge_register_page("CSI_SCREEN", ui_csi_screen_screen_init, true, NULL);
    ui_bridge_register_page("CSI_LINECHART", ui_csi_linechart_Screen_screen_init, false, NULL);
    ui_bridge_register_page("ALARM_SCREEN", ui_alarm_screen_screen_init, true, NULL);
    ui_bridge_register_page("ALARM_SWITCH", ui_alarm_switch_screen_screen_init, false, NULL);
    ui_bridge_register_page("POMODORO", ui_pomodoro_screen_screen_init, true, settings_page_on_exit);
    ui_bridge_register_page("POMODORO_SCREEN1", ui_pomodoro_screen1_screen_init, true, settings_page_on_exit1);
    ui_bridge_register_page("CUSTOM_SCREEN", ui_custom_screen_screen_init, true, NULL);
    ui_bridge_register_page("CULTIVATE_SCREEN", ui_cultivate_screen_screen_init, true, NULL);
    // ui_bridge_register_page("POMODORO_INFO", ui_pomodoro_info_screen_screen_init, true, NULL);
    // ui_bridge_register_page("ALARM_INFO", ui_alarm_info_screen_screen_init, true, NULL);
    // ui_bridge_register_page("CULTIVATE_INFO", ui_cultivate_info_screen_screen_init, true, NULL);
    // ui_bridge_register_page("ECHOEAR_INFO", ui_echoear_info_screen_screen_init, true, NULL);

    ui_bridge_set_page_switch_callback(custom_ui_page_switch_callback, NULL);
}
