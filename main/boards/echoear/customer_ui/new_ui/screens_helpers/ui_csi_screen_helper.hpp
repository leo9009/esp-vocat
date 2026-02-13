#include "screens/ui_csi_screen.h"


// 进入日历页面时，通过点击非日历的区域回到活动日报页面
inline static void ui_event_csi_date_cb(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    if (event_code == LV_EVENT_CLICKED) {
        lv_obj_add_flag(ui_date_change_panel, LV_OBJ_FLAG_HIDDEN);
    }
}

inline void ui_csi_event_callback_register(void)
{
    // 检查 ui_Image4 是否已经初始化，如果没有则跳过注册
    // 因为页面可能还没有被创建（页面是懒加载的）
    if (ui_Image4 != NULL) {
        lv_obj_add_event_cb(ui_Image4, ui_event_csi_date_cb, LV_EVENT_ALL, NULL);
    } else {
        ESP_LOGW("CSI_SCREEN", "ui_Image4 is NULL, skipping event callback registration");
    }
}