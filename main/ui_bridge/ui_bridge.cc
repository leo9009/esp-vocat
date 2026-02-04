#include "ui_bridge.h"
#include "ui_bridge_priv.h"
#include "config.h"
#include "board.h"
#include "wifi_board.h"
#include "display/emote_display.h"
#include "application.h"
#include <wifi_station.h>
#include <esp_log.h>
#include <lvgl.h>
#include <esp_lv_adapter.h>

#define TAG "ui_bridge"

/* Define center coordinates based on display dimensions */
#define UI_BRIDGE_CENTER_X                       (DISPLAY_WIDTH / 2)   /* Center X coordinate */
#define UI_BRIDGE_CENTER_Y                       (DISPLAY_HEIGHT / 2)  /* Center Y coordinate */

/* Internal state */
static lv_obj_t *s_base_container = NULL;
static lv_obj_t *s_center_icon = NULL;

static void ui_bridge_base_container_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_CLICKED) {
        auto &app = Application::GetInstance();
        if (app.GetDeviceState() == kDeviceStateStarting &&
                !WifiStation::GetInstance().IsConnected()) {
            static_cast<WifiBoard &>(Board::GetInstance()).ResetWifiConfiguration();
        } else {
            app.ToggleChatState();
        }
    }
}

// 1️⃣ home 页面创建函数
static lv_obj_t* ui_base_container_create(lv_obj_t *parent)
{
    static lv_obj_t *s_base_container = nullptr;
    if (!s_base_container) {
        s_base_container = lv_obj_create(parent);
        lv_obj_remove_style_all(s_base_container);
        lv_obj_set_size(s_base_container, DISPLAY_WIDTH, DISPLAY_HEIGHT);
        lv_obj_align(s_base_container, LV_ALIGN_TOP_LEFT, 0, 0);
        lv_obj_set_style_bg_opa(s_base_container, LV_OPA_TRANSP, 0);
        lv_obj_clear_flag(s_base_container, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(s_base_container, LV_OBJ_FLAG_CLICKABLE);

        // 中间 icon
        lv_obj_t *s_center_icon = lv_obj_create(s_base_container);
        lv_obj_remove_style_all(s_center_icon);
        lv_obj_set_size(s_center_icon, 150, 150);
        lv_obj_align(s_center_icon, LV_ALIGN_CENTER, 0, 0);
        lv_obj_set_style_bg_opa(s_center_icon, LV_OPA_TRANSP, 0);
        lv_obj_clear_flag(s_center_icon, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(s_center_icon, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(s_center_icon, ui_bridge_base_container_event_cb, LV_EVENT_ALL, NULL);
    }
    return s_base_container;
}

// 2️⃣ 初始化函数改造
void ui_bridge_init(emote::EmoteDisplay *display)
{
    if (display) {
        ui_bridge_set_emote_display(display);
        ESP_LOGI(TAG, "Cached emote display pointer: %p", (void*)display);
    }

    // root screen
    lv_obj_t *root_screen = lv_scr_act();

    // 注册 home 页面（常驻）
    // ui_bridge_register_page(UI_BRIDGE_PAGE_HOME, ui_base_container_create, true, NULL);
    // ui_bridge_switch_page(UI_BRIDGE_PAGE_HOME);  // 切换到 home
    s_page_map[UI_BRIDGE_PAGE_HOME] = ui_bridge_register_page2(UI_BRIDGE_PAGE_HOME, ui_base_container_create, nullptr, NULL, NULL, NULL, NULL, NULL);
    ui_bridge_switch_page(UI_BRIDGE_PAGE_HOME);  // 切换到 home

    ESP_LOGI(TAG, "UI bridge initialized for %dx%d", DISPLAY_WIDTH, DISPLAY_HEIGHT);
}
