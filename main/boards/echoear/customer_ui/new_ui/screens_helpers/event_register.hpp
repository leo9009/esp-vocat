#include "ui_csi_screen_helper.hpp"
#include "ui_csi_linechart_Screen_helper.hpp"
#include "ui_bridge.h"

void all_event_callback_register(void)
{
    ui_csi_event_callback_register();
    ui_csi_linechart_Screen_event_callback_register();
}

void alarm_start_pomodoro_for_mcp_callback(int32_t minutes)
{
    (void)minutes;
    ui_bridge_switch_page("POMODORO");
}