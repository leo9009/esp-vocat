#include "led_control.h"
#include "esp_log.h"
#include "led_types.h"
#include "led_convert.h"
#include <cstdint>

static const char* LED_CONTROL_TAG = "LedControl";

static const blink_step_t led_indicator_low_power[] = {
    {LED_BLINK_HOLD, LED_STATE_ON, 200},
    {LED_BLINK_HOLD, LED_STATE_OFF, 200},
    {LED_BLINK_LOOP, 0, 0},
};

static const blink_step_t led_indicator_develop_mode[] = {
    {LED_BLINK_BREATHE, LED_STATE_ON, 1000},
    {LED_BLINK_BRIGHTNESS, LED_STATE_ON, 500},
    {LED_BLINK_BREATHE, LED_STATE_OFF, 1000},
    {LED_BLINK_BRIGHTNESS, LED_STATE_OFF, 500},
    {LED_BLINK_LOOP, 0, 0},
};

static const blink_step_t led_indicator_touch_press_down[] = {
    {LED_BLINK_BRIGHTNESS, LED_STATE_25_PERCENT, 200},
    {LED_BLINK_LOOP, 0, 0},
};

static const blink_step_t led_indicator_wifi_disconnected[] = {
    {LED_BLINK_HOLD, LED_STATE_ON, 100},
    {LED_BLINK_HOLD, LED_STATE_OFF, 200},
    {LED_BLINK_LOOP, 0, 0},
};

static const blink_step_t led_indicator_wifi_connected[] = {
    {LED_BLINK_HOLD, LED_STATE_ON, 1000},
    {LED_BLINK_LOOP, 0, 0},
};

static const blink_step_t led_indicator_off[] = {
    {LED_BLINK_HOLD, LED_STATE_OFF, 1000},
    {LED_BLINK_LOOP, 0, 0},
};

blink_step_t const *led_indicator_blink_lists[] = {
    [BLINK_LOW_POWER] = led_indicator_low_power,
    [BLINK_DEVELOP_MODE] = led_indicator_develop_mode,
    [BLINK_TOUCH_PRESS_DOWN] = led_indicator_touch_press_down,
    [BLINK_WIFI_CONNECTED] = led_indicator_wifi_connected,
    [BLINK_WIFI_DISCONNECTED] = led_indicator_wifi_disconnected,
    [BLINK_LED_OFF] = led_indicator_off,
    [BLINK_MAX] = NULL,
};

LedControl::LedControl()
{
}

LedControl::~LedControl()
{
}

bool LedControl::Init()
{
    led_indicator_ledc_config_t ledc_config = {
        .is_active_level_high = false,
        .timer_inited = false,
        .timer_num = LEDC_TIMER_1,
        .gpio_num = LED_G,
        .channel = LEDC_CHANNEL_2,
    };

    const led_indicator_config_t config = {
        .blink_lists = led_indicator_blink_lists,
        .blink_list_num = BLINK_MAX,
    };

    esp_err_t ret = led_indicator_new_ledc_device(&config, &ledc_config, &led_indicator_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(LED_CONTROL_TAG, "Failed to initialize led control: %d", ret);
        return false;
    }

    return true;
}

void LedControl::SetLed(int blink_type)
{
    if (led_indicator_handle == nullptr) {
        ESP_LOGE(LED_CONTROL_TAG, "Led indicator handle is null");
        return;
    }

    if (blink_type < BLINK_LOW_POWER || blink_type >= BLINK_MAX) {  
        ESP_LOGE(LED_CONTROL_TAG, "Invalid blink type: %d", blink_type);
        return;
    }

    if (last_blink_type == blink_type) {
        ESP_LOGI(LED_CONTROL_TAG, "Same blink type: %d", blink_type);
        return;
    }

    esp_err_t ret = ESP_OK;

    if (last_blink_type != -1) {    
        ret = led_indicator_stop(led_indicator_handle, last_blink_type);
        if (ret != ESP_OK) {
            ESP_LOGE(LED_CONTROL_TAG, "Failed to stop led: %d", ret);
            last_blink_type = -1;
            return;
        }
    }
        
    ret = led_indicator_start(led_indicator_handle, blink_type);
    if (ret != ESP_OK) {
        ESP_LOGE(LED_CONTROL_TAG, "Failed to start led: %d", ret);
        last_blink_type = -1;
        return;
    }
    last_blink_type = blink_type;
    ESP_LOGI(LED_CONTROL_TAG, "SetLed: %d", last_blink_type);
}

void LedControl::OffLed()
{
    if (led_indicator_handle == nullptr) {
        ESP_LOGE(LED_CONTROL_TAG, "Led indicator handle is null");
        return;
    }

    ESP_LOGI(LED_CONTROL_TAG, "OffLed: %d", last_blink_type);

    if (last_blink_type == BLINK_LED_OFF) {
        ESP_LOGI(LED_CONTROL_TAG, "LED mode is already off");
        return;
    }

    if (last_blink_type == -1) {
        ESP_LOGI(LED_CONTROL_TAG, "LED mode is not set");
        return;
    }
    
    esp_err_t ret = led_indicator_stop(led_indicator_handle, last_blink_type);
    if (ret != ESP_OK) {
        ESP_LOGE(LED_CONTROL_TAG, "Failed to stop led: %d", ret);
        return;
    }

    ret = led_indicator_start(led_indicator_handle, BLINK_LED_OFF);
    if (ret != ESP_OK) {
        ESP_LOGE(LED_CONTROL_TAG, "Failed to turn off led: %d", ret);
        return;
    }

    last_blink_type = BLINK_LED_OFF;
    ESP_LOGI(LED_CONTROL_TAG, "set Led off success");
}