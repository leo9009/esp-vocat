#include "ui_csi_screen_helper.hpp"
#include "ui_csi_linechart_Screen_helper.hpp"

void all_event_callback_register(void)
{
    ui_csi_event_callback_register();
    ui_csi_linechart_Screen_event_callback_register();
}