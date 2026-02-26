#pragma once

#include "led_indicator_ledc.h"
#include "config.h"

/**
 * @brief Led indicator states
 *
 */
 enum {
    BLINK_LOW_POWER = 0,
    BLINK_DEVELOP_MODE,
    BLINK_TOUCH_PRESS_DOWN,
    BLINK_WIFI_CONNECTED,
    BLINK_WIFI_DISCONNECTED,
    BLINK_LED_OFF,
    BLINK_MAX, // 这个类型不能传入，不支持的类型
};

class LedControl {
public:
    LedControl();
    ~LedControl();

    bool Init();
    void SetLed(int blink_type);
    void OffLed();

private:
    led_indicator_handle_t led_indicator_handle = nullptr;
    int last_blink_type = -1;
};