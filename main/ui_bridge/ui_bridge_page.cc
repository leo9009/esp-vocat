#include "ui_bridge.h"
#include "ui_bridge_priv.h"
#include "display/emote_display.h"
#include <esp_log.h>
#include <lvgl.h>
#include <esp_lv_adapter.h>
#include <string.h>
#include <stdlib.h>

#define TAG "ui_bridge"

static ui_bridge_page_node_t *s_page_list = NULL;  /* Linked list head */
std::unordered_map<std::string, ui_bridge_page_node_t *> s_page_map;

static lv_obj_t *g_root_screen = NULL;
static lv_obj_t *g_current_container = NULL;
static lv_obj_t *g_home_container = NULL;  // home 页面常驻指针
static const char *s_current_page = NULL;
static const char *s_pre_page = NULL;
static ui_bridge_page_switch_cb_t s_page_switch_cb = NULL;
static void *s_page_switch_user_data = NULL;

/* Cached display pointer for emote refresh */
static emote::EmoteDisplay *s_cached_emote_display = nullptr;

static void ui_bridge_refresh_emote_display(void)
{
    if (s_cached_emote_display == nullptr) {
        ESP_LOGW(TAG, "Refresh all: emote_display is nullptr (not initialized)");
        return;
    }

    s_cached_emote_display->RefreshAll();
}

void ui_bridge_handle_gesture_navigation(ui_bridge_gesture_type_t gesture_type)
{
    int direction = 0;
    const char *gesture_name = NULL;

    switch (gesture_type) {
    case UI_BRIDGE_GESTURE_SWIPE_LEFT:
    case UI_BRIDGE_GESTURE_SWIPE_DOWN:
        direction = -1;  /* Previous page */
        gesture_name = (gesture_type == UI_BRIDGE_GESTURE_SWIPE_LEFT) ? "LEFT" : "DOWN";
        break;
    case UI_BRIDGE_GESTURE_SWIPE_RIGHT:
    case UI_BRIDGE_GESTURE_SWIPE_UP:
        direction = 1;   /* Next page */
        gesture_name = (gesture_type == UI_BRIDGE_GESTURE_SWIPE_RIGHT) ? "RIGHT" : "UP";
        break;
    default:
        return;
    }
    /* Check if page containers are registered */
    if (s_page_list == NULL) {
        ESP_LOGW(TAG, "No page containers registered");
        return;
    }

    /* Count total pages (only those in cycle) and find current page index */
    unsigned int total_count = 0;
    int current_index = -1;
    ui_bridge_page_node_t *node = s_page_list;
    while (node != NULL) {
        if (node->in_cycle) {
            if (node->page_id && strcmp(node->page_id, s_current_page) == 0) {
                current_index = (int)total_count;
            }
            total_count++;
        }
        node = node->next;
    }

    /* If current page is not in registered list or no cycle pages, ignore gesture */
    if (current_index < 0 || total_count == 0) {
        return;
    }
    /* Calculate next page index with round-robin */
    int next_index = (current_index + direction + (int)total_count) % (int)total_count;

    const char *target_page = NULL;
    const char *current_name = "UNKNOWN";
    const char *next_name = "UNKNOWN";
    node = s_page_list;
    int index = 0;
    while (node != NULL) {
        if (node->in_cycle) {
            if (index == current_index) {
                current_name = node->page_id ? node->page_id : "UNKNOWN";
            }
            if (index == next_index) {
                target_page = node->page_id;
                next_name = node->page_id ? node->page_id : "UNKNOWN";
            }
            index++;
        }
        node = node->next;
    }
    /* Ask current page whether it allows exit */
    ui_bridge_page_node_t *cur = s_page_list;
    while (cur) {
        if (cur->in_cycle && cur->page_id &&
            strcmp(cur->page_id, s_current_page) == 0) {

            if (cur->on_exit) {
                bool allow = cur->on_exit(target_page);
                if (!allow) {
                    ESP_LOGI(TAG, "Page %s blocked exit", s_current_page);
                    return;   // 👈 不切换
                }
            }
            break;
        }
        cur = cur->next;
    }
    ESP_LOGI(TAG, "SWIPE_%s: %s (%d) -> %s (%d)",
             gesture_name, current_name, current_index, next_name, next_index);

    /* Default page switching */
    ui_bridge_switch_page(target_page);

        /* Call custom callback if set */
}

void ui_bridge_handle_gesture_navigation2(ui_bridge_gesture_type_t gesture_type, const char *current_page)
{
    if (!current_page) {
        ESP_LOGE(TAG, "Current page is NULL");
        return;
    }

    auto it = s_page_map.find(current_page);
    if (it == s_page_map.end() || it->second == nullptr) {
        ESP_LOGE(TAG, "Current page not registered in s_page_map: %s", current_page);
        return;
    }
    ui_bridge_page_node_t *node = it->second;

    switch (gesture_type) {
    case UI_BRIDGE_GESTURE_SWIPE_LEFT:
        if (node->next && node->next->page_id) {
            if (node->on_exit) {
                bool allow = node->on_exit(node->next->page_id);
                if (!allow) {
                    ESP_LOGI(TAG, "Page %s blocked exit", current_page);
                    return;
                }
            }     
            ui_bridge_switch_page(node->next->page_id);
        } else {
            ESP_LOGE(TAG, "Page %s has no next page", current_page);
        }
        break;
    case UI_BRIDGE_GESTURE_SWIPE_RIGHT:
        if (node->prev && node->prev->page_id) {
            if (node->on_exit) {
                bool allow = node->on_exit(node->prev->page_id);
                if (!allow) {
                    ESP_LOGI(TAG, "Page %s blocked exit", current_page);
                    return;
                }
            }
            ui_bridge_switch_page(node->prev->page_id);
        } else {
            ESP_LOGE(TAG, "Page %s has no previous page", current_page);
        }
        break;
    case UI_BRIDGE_GESTURE_SWIPE_UP:
        if (node->down && node->down->page_id) {
            if (node->on_exit) {
                bool allow = node->on_exit(node->down->page_id);
                if (!allow) {
                    ESP_LOGI(TAG, "Page %s blocked exit", current_page);
                    return;
                }
            }
            ui_bridge_switch_page(node->down->page_id);
        } else {
            ESP_LOGE(TAG, "Page %s has no down page", current_page);
        }
        break;
    case UI_BRIDGE_GESTURE_SWIPE_DOWN:
        if (node->up && node->up->page_id) {
            if (node->on_exit) {
                bool allow = node->on_exit(node->up->page_id);
                if (!allow) {
                    ESP_LOGI(TAG, "Page %s blocked exit", current_page);
                    return;
                }
            }
            ui_bridge_switch_page(node->up->page_id);
        } else {
            ESP_LOGE(TAG, "Page %s has no up page", current_page);
        }
        break;
    default:
        ESP_LOGE(TAG, "Invalid gesture type: %d", gesture_type);
        break;
    }
}

bool ui_bridge_register_page(const char *page_id,
                             page_create_fn_t create_fn,
                             bool in_cycle,
                             ui_bridge_page_on_exit_cb_t on_exit)
{
    if (!page_id || !create_fn) {
        ESP_LOGE(TAG, "Page ID or create_fn cannot be NULL");
        return false;
    }

    // 检查是否已经注册
    ui_bridge_page_node_t *node = s_page_list;
    while (node != NULL) {
        if (node->page_id && strcmp(node->page_id, page_id) == 0) {
            ESP_LOGW(TAG, "Page '%s' already registered, updating create_fn", page_id);
            node->create_fn = create_fn;
            node->in_cycle = in_cycle;
            node->on_exit = on_exit; 
            return true;
        }
        node = node->next;
    }

    // 新节点
    ui_bridge_page_node_t *new_node = (ui_bridge_page_node_t*)malloc(sizeof(ui_bridge_page_node_t));
    if (!new_node) {
        ESP_LOGE(TAG, "Failed to allocate memory for page node");
        return false;
    }

    new_node->page_id = page_id;
    new_node->create_fn = create_fn;
    new_node->in_cycle = in_cycle;
    new_node->on_exit = on_exit;   
    new_node->next = s_page_list;
    s_page_list = new_node;

    ESP_LOGD(TAG, "Registered page: %s (in_cycle: %s)",
             page_id, in_cycle ? "true" : "false");
    return true;
}

ui_bridge_page_node_t *ui_bridge_register_page2(const char *page_id,
    page_create_fn_t create_fn,
    page_event_callback_register_fn_t event_register_cb,
    const char *prev_id,
    const char *next_id,
    const char *up_id,
    const char *down_id,
    ui_bridge_page_on_exit_cb_t on_exit)
{
    if (!page_id || !create_fn) {
        ESP_LOGE(TAG, "Page ID or create_fn cannot be NULL");
        return nullptr;
    }

    // 新节点
    ui_bridge_page_node_t *new_node = (ui_bridge_page_node_t*)malloc(sizeof(ui_bridge_page_node_t));
    if (!new_node) {
        ESP_LOGE(TAG, "Failed to allocate memory for page node");
        return nullptr;
    }
    // 重要：清零，避免 next/prev/up/down 等字段野值导致崩溃
    memset(new_node, 0, sizeof(*new_node));

    new_node->page_id = page_id;
    new_node->create_fn = create_fn;
    new_node->on_exit = on_exit;
    new_node->event_callback_fn = event_register_cb;

    // 邻接关系：允许先注册后补链（找不到就先置空）
    if (prev_id) {
        auto itp = s_page_map.find(prev_id);
        new_node->prev = (itp != s_page_map.end()) ? itp->second : nullptr;
    }
    if (next_id) {
        auto itn = s_page_map.find(next_id);
        new_node->next = (itn != s_page_map.end()) ? itn->second : nullptr;
    }
    if (up_id) {
        auto itu = s_page_map.find(up_id);
        new_node->up = (itu != s_page_map.end()) ? itu->second : nullptr;
    }
    if (down_id) {
        auto itd = s_page_map.find(down_id);
        new_node->down = (itd != s_page_map.end()) ? itd->second : nullptr;
    }

    // 写入 map
    // s_page_map[page_id] = new_node;
    
    ESP_LOGD(TAG, "Registered page: %s", page_id);
    return new_node;
}

void ui_bridge_switch_page(const char *page_id)
{
    if (!page_id) return;
    ESP_LOGI(TAG, "Switching to page: %s", page_id);

    s_pre_page = s_current_page;
    s_current_page = page_id;

    // 通过 map 查找目标页面节点（避免链表 next/prev 字段被当成邻接指针后失效）
    ui_bridge_page_node_t *node = nullptr;
    auto it = s_page_map.find(page_id);
    if (it != s_page_map.end()) {
        node = it->second;
    }
    if (!node || !node->create_fn) {
        ESP_LOGE(TAG, "Page not found: %s", page_id);
        return;
    }

    esp_lv_adapter_lock(-1);

    bool leaving_home = (g_current_container == g_home_container);
    bool entering_home = (strcmp(page_id, UI_BRIDGE_PAGE_HOME) == 0);

    // 删除或隐藏当前 container
    if (g_current_container) {
        if (leaving_home) {
            lv_obj_add_flag(g_home_container, LV_OBJ_FLAG_HIDDEN);  // 隐藏 home
        } else {
            lv_obj_del(g_current_container);  // 删除动态页面
        }
        g_current_container = NULL;
    }

    if (!g_root_screen) {
        g_root_screen = lv_scr_act();
        lv_obj_set_style_bg_color(g_root_screen, lv_color_black(), 0);  // 设置背景黑色
        lv_obj_set_style_bg_opa(g_root_screen, LV_OPA_COVER, 0);       // 设置背景不透明
    }

    // 切换目标 container
    if (entering_home) {
        // 懒创建 home 页面
        if (!g_home_container) {
            g_home_container = node->create_fn(g_root_screen);
        }
        g_current_container = g_home_container;
        lv_obj_clear_flag(g_home_container, LV_OBJ_FLAG_HIDDEN);
    } else {
        // 创建动态页面
        // 懒加载，在这里才做页面的初始化
        g_current_container = node->create_fn(g_root_screen);
        if (node->event_callback_fn != NULL) {
            node->event_callback_fn();
        }
        if (g_current_container) {
            lv_obj_set_size(g_current_container, LV_PCT(100), LV_PCT(100));
            lv_obj_align(g_current_container, LV_ALIGN_TOP_LEFT, 0, 0);
        }
    }

    if (g_current_container) lv_obj_move_foreground(g_current_container);

    // dummy draw 仅 home 页面
    lv_display_t *disp = lv_display_get_default();
    if (disp) {
        esp_lv_adapter_set_dummy_draw(disp, entering_home);
    }

    esp_lv_adapter_unlock();

    if (entering_home) ui_bridge_refresh_emote_display();

    ESP_LOGI(TAG, "Switched to page: %s", page_id);

    if (s_page_switch_cb && s_page_switch_cb(s_pre_page, s_page_switch_user_data)) {
        return;
    }
}

const char *ui_bridge_get_current_page(void)
{
    return s_current_page;
}

void ui_bridge_set_page_switch_callback(ui_bridge_page_switch_cb_t cb, void *user_data)
{
    s_page_switch_cb = cb;
    s_page_switch_user_data = user_data;
}

/* Internal function to set cached emote display (called from ui_bridge_init) */
void ui_bridge_set_emote_display(emote::EmoteDisplay *display)
{
    s_cached_emote_display = display;
}
