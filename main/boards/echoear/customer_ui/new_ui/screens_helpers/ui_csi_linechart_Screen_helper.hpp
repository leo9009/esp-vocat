#include "screens/ui_csi_linechart_Screen.h"
#include "ui_events.h"

inline static void ui_event_function_for_csi_linechart_Screen(lv_event_t * e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    if (event_code == LV_EVENT_CLICKED) {
        event_csi_switch_chart(e);
    }
}

inline void ui_csi_linechart_Screen_event_callback_register(void)
{
    // 为整个条形统计数据UI添加click事件，点击 ui时就可以切换回活动事件页面
    // 检查 ui_csi_real_screen 是否已经初始化，如果没有则跳过注册
    // 因为页面可能还没有被创建（页面是懒加载的）
    if (ui_csi_real_screen != NULL) {
        lv_obj_add_event_cb(ui_csi_real_screen, ui_event_function_for_csi_linechart_Screen, LV_EVENT_ALL, NULL);
    } else {
        ESP_LOGW("CSI_LINECHART", "ui_csi_real_screen is NULL, skipping event callback registration");
    }
}