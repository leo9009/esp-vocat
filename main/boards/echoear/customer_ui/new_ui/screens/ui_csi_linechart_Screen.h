#pragma once

#ifdef __cplusplus
extern "C" {
#endif

lv_obj_t *ui_csi_linechart_Screen_screen_init(lv_obj_t *parent);
extern lv_obj_t * ui_csi_real_screen;
extern lv_obj_t * ui_Chart4;
extern lv_obj_t * ui_Chart4_Xaxis;
extern lv_obj_t * ui_Chart4_Yaxis1;
extern lv_obj_t * ui_Chart4_Yaxis2;
extern lv_obj_t * ui_Xlabel;
extern lv_obj_t * ui_csi_real_lab;

void update_csi_line_chart(int day_offset);

#ifdef __cplusplus
}
#endif
