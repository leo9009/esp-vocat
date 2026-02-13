#include "ui_csi_screen_helper.hpp"
#include "ui_csi_linechart_Screen_helper.hpp"
#include "ui_music_player_helper.hpp"
#include "ui_media_player_helper.hpp"
#include "ui_bridge.h"
#include "ui_music_player.h"
#include "ui_media_player.h"
#include "ui_player_info_screen1.h"
#include "esp_log.h"

inline void all_event_callback_register(void)
{
    ui_csi_event_callback_register();
    ui_csi_linechart_Screen_event_callback_register();
}

inline void alarm_start_pomodoro_for_mcp_callback(int32_t minutes)
{
    (void)minutes;
    ui_bridge_switch_page("POMODORO");
}

inline lv_obj_t * ui_music_player_screen_init_with_parent(lv_obj_t *parent)
{
    return ui_music_player_screen_init(parent);
}

inline lv_obj_t * ui_media_player_screen_init_with_parent(lv_obj_t *parent)
{
    return ui_media_player_screen_init(parent);
}

inline lv_obj_t * ui_player_info_screen1_screen_init_with_parent(lv_obj_t *parent)
{
    return ui_player_info_screen1_screen_init(parent);
}