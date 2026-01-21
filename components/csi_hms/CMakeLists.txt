idf_component_register(SRCS "csi_hms.c" "esp_radar.c" "csi_sub_carrier_table.c" "pca.c" "utils.c"
                    INCLUDE_DIRS "include"
                    PRIV_REQUIRES esp_wifi espressif__esp_csi_gain_ctrl
                    )
