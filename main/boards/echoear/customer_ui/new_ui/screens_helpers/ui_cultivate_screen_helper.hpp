#pragma once

#include "lvgl.h"
#include "nvs.h"
#include "screens/ui_cultivate_screen.h"
#include "esp_log.h"
#include "ui_helpers.h"
#include <nvs_flash.h>
#include <string>
#include <time.h>


static const char * CULTIVATE_SCREEN_TAG = "CULTIVATE_SCREEN";

static const char * NVS_NAMESPACE = "cultivateValue";
static const char * FRIENDSHIP_NVS_KEY = "friendship";
static const char * FISH_NVS_KEY = "fish";
static const char * CURRENT_DATE_NVS_KEY = "currentDate";
static const char * WAKEUP_FRIENDSHIP_NVS_KEY = "wakeup";
static const char * TOUCHHEAD_FRIENDSHIP_NVS_KEY = "touchhead";
static const char * CHAT_FRIENDSHIP_NVS_KEY = "chat";
static const char * OBTAIN_FISH_NVS_KEY = "obtainFish";

static const uint16_t MAX_FRIENDSHIP_VALUE = 300;
static const uint16_t MAX_FISH_VALUE = 10000;
static const uint16_t WAKEUP_FRIENDSHIP_MAX = 5;
static const uint16_t TOUCHHEAD_FRIENDSHIP_MAX = 10;
static const uint16_t CHAT_FRIENDSHIP_MAX = 10;
static const uint16_t WAKEUP_FRIENDSHIP_ONCE_ADD = 5;
static const uint16_t FISH_FRIENDSHIP_COUNT_ADD = 5;
static const uint16_t TOUCHHEAD_FRIENDSHIP_ONCE_ADD = 2;
static const uint16_t CHAT_FRIENDSHIP_ONCE_ADD = 1;

class FriendShipManager
{
public:
    // 删除拷贝构造函数和赋值运算符
    FriendShipManager(const FriendShipManager&) = delete;
    FriendShipManager& operator=(const FriendShipManager&) = delete;

    static FriendShipManager& GetInstance()
    {
        static FriendShipManager instance;
        return instance;
    }

    void SetFriendShipValue(uint16_t value)
    {
        
        if (value > MAX_FRIENDSHIP_VALUE) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Friendship value is too large, current is %d", value);
            return;
        }

        if (SaveFriendShipValueToNVS(value)) {
            friendship_value = value;
        }
    }

    void SetFishValue(uint16_t value)
    {
        if (value > MAX_FISH_VALUE) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Fish value is too large, current is %d", value);
            return;
        }

        if (SaveFishValueToNVS(value)) {
            fish_value = value;
        }
    }

    void IncrementFriendShipValue()
    {
        if (friendship_value + 1 > MAX_FRIENDSHIP_VALUE) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Can't increment friendship value, current is %d", friendship_value);
            return;
        }

        if (SaveFriendShipValueToNVS(friendship_value + 1)) {
            friendship_value += 1;
        }
    }

    void IncrementFishValue()
    {
        if (fish_value + 1 > MAX_FISH_VALUE) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Can't increment fish value, current is %d", fish_value);
            return;
        }

        if (SaveFishValueToNVS(fish_value + 1)) {
            fish_value += 1;
        }
    }

    void DecrementFriendShipValue()
    {
        if (friendship_value == 0) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Can't decrement friendship value, current is %d", friendship_value);
            return;
        }

        if (SaveFriendShipValueToNVS(friendship_value - 1)) {
            friendship_value -= 1;
        }
    }
    void DecrementFishValue()
    {
        if (fish_value == 0) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Can't decrement fish value, current is %d", fish_value);
            return;
        }

        if (SaveFishValueToNVS(fish_value - 1)) {
            fish_value -= 1;
        }
    }

    uint16_t GetFriendShipValue(void)
    {
        return friendship_value;
    }

    uint16_t GetFishValue(void)
    {
        return fish_value;
    }

    void AddFishForPomodoroScreen(void)
    {
        ++obtain_fish_value;
        IncrementFishValue();
    }

    void AddFriendshipForPomodoroScreen(void)
    {
        SetFriendShipValue(friendship_value + FISH_FRIENDSHIP_COUNT_ADD);
    }

    void AddFriendshipForTouchHead()
    {
        std::string system_date = getCurrentDateFromSystem();
        if (current_date.contains(system_date)) {
            ESP_LOGI("FriendShipManager", "touchhead_friendship_value is %d", touchhead_friendship_value);
            if (touchhead_friendship_value >= TOUCHHEAD_FRIENDSHIP_MAX) {
                return;
            }

            touchhead_friendship_value += TOUCHHEAD_FRIENDSHIP_ONCE_ADD;
            SetFriendShipValue(friendship_value + TOUCHHEAD_FRIENDSHIP_ONCE_ADD);
            SaveFriendshipConfigToNVS();
            ESP_LOGI("FriendShipManager", "touchhead_friendship_value is %d after save", touchhead_friendship_value);
        }
        else {
            ResetFriendshipConfigDependsOnDate();

            touchhead_friendship_value += TOUCHHEAD_FRIENDSHIP_ONCE_ADD;
            SetFriendShipValue(friendship_value + TOUCHHEAD_FRIENDSHIP_ONCE_ADD);
            SaveFriendshipConfigToNVS();
            ESP_LOGI("FriendShipManager", "touchhead_friendship_value is %d after save", touchhead_friendship_value);
        }
    }

    void AddFriendshipForChat()
    {
        std::string system_date = getCurrentDateFromSystem();
        if (current_date.contains(system_date)) {
            ESP_LOGI("FriendShipManager", "chat_friendship_value is %d", chat_friendship_value);
            if (chat_friendship_value >= CHAT_FRIENDSHIP_MAX) {
                return;
            }

            chat_friendship_value += CHAT_FRIENDSHIP_ONCE_ADD;
            SetFriendShipValue(friendship_value + CHAT_FRIENDSHIP_ONCE_ADD);
            SaveFriendshipConfigToNVS();
            ESP_LOGI("FriendShipManager", "chat_friendship_value is %d after save", chat_friendship_value);
        }
        else {
            ResetFriendshipConfigDependsOnDate();

            chat_friendship_value += CHAT_FRIENDSHIP_ONCE_ADD;
            SetFriendShipValue(friendship_value + CHAT_FRIENDSHIP_ONCE_ADD);
            SaveFriendshipConfigToNVS();
            ESP_LOGI("FriendShipManager", "chat_friendship_value is %d after save", chat_friendship_value);
        }
    }

    void AddFriendshipForWakeup()
    {
        std::string system_date = getCurrentDateFromSystem();
        ESP_LOGI("FriendShipManager", "system_date: %s, current_date: %s", system_date.c_str(), current_date.c_str());
        if (current_date.contains(system_date)) {
            ESP_LOGI("FriendShipManager", "wakeup_friendship_value is %d", wakeup_friendship_value);
            if (wakeup_friendship_value >= WAKEUP_FRIENDSHIP_MAX) {
                return;
            }

            wakeup_friendship_value += WAKEUP_FRIENDSHIP_ONCE_ADD;
            SetFriendShipValue(friendship_value + WAKEUP_FRIENDSHIP_ONCE_ADD);
            SaveFriendshipConfigToNVS();
            ESP_LOGI("FriendShipManager", "wakeup_friendship_value is %d after save", wakeup_friendship_value);
        }
        else {
            ResetFriendshipConfigDependsOnDate();

            wakeup_friendship_value += WAKEUP_FRIENDSHIP_ONCE_ADD;
            SetFriendShipValue(friendship_value + WAKEUP_FRIENDSHIP_ONCE_ADD);
            SaveFriendshipConfigToNVS();
        }
    }

private:
    FriendShipManager()
    {
        nvs_handle_t nvs_handle;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to open nvs namespace %s, error is %s", NVS_NAMESPACE, esp_err_to_name(err));
            return;
        }

        err = nvs_get_u16(nvs_handle, FRIENDSHIP_NVS_KEY, &friendship_value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to get friendship value from nvs");
            friendship_value = 0;
        }

        err = nvs_get_u16(nvs_handle, FISH_NVS_KEY, &fish_value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to get fish value from nvs");
            fish_value = 0;
        }

        nvs_close(nvs_handle);

        // TODO: 下面这一行为临时测试代码，后续需要删除
        ResetFriendshipConfigAndSaveToNVS();
        LoadFriendshipConfigFromNVS();
    };

    ~FriendShipManager() {};

    bool SaveFriendShipValueToNVS(uint16_t value)
    {
        nvs_handle_t nvs_handle;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to open nvs namespace %s when saving friendship value, error is %s", NVS_NAMESPACE, esp_err_to_name(err));
            return false;
        }

        err = nvs_set_u16(nvs_handle, FRIENDSHIP_NVS_KEY, value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to set friendship value to nvs");
            nvs_close(nvs_handle);
            return false;
        }

        err = nvs_commit(nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to commit nvs when saving friendship value");
            nvs_close(nvs_handle);
            return false;
        }

        nvs_close(nvs_handle);
        return true;
    }

    bool SaveFishValueToNVS(uint16_t value)
    {
        nvs_handle_t nvs_handle;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to open nvs namespace %s when saving fish value, error is %s", NVS_NAMESPACE, esp_err_to_name(err));
            return false;
        }

        err = nvs_set_u16(nvs_handle, FISH_NVS_KEY, value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to set fish value to nvs");
            nvs_close(nvs_handle);
            return false;
        }

        err = nvs_commit(nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to commit nvs when saving fish value");
            nvs_close(nvs_handle);
            return false;
        }

        nvs_close(nvs_handle);
        return true;
    }

    std::string getCurrentDateFromSystem(void)
    {
        time_t now = time(NULL);
        struct tm tm_now;
        localtime_r(&now, &tm_now);

        int current_year  = tm_now.tm_year + 1900;
        int current_month = tm_now.tm_mon + 1;
        int current_day   = tm_now.tm_mday;

        // 格式化当前日期为 "YYYY-MM-DD"
        std::string current_date = std::to_string(current_year) + "-" + std::to_string(current_month) + "-" + std::to_string(current_day);
        return current_date;
    }

    void LoadFriendshipConfigFromNVS(void)
    {
        nvs_handle_t nvs_handle;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to open nvs namespace %s when loading friendship config, error is %s", NVS_NAMESPACE, esp_err_to_name(err));
            return;
        }

        size_t length = 0;
        err = nvs_get_str(nvs_handle, CURRENT_DATE_NVS_KEY, nullptr, &length);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to get current date from nvs");
            return;
        }

        current_date.resize(length);
        err = nvs_get_str(nvs_handle, CURRENT_DATE_NVS_KEY, current_date.data(), &length);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to get current date from nvs");
            return;
        }

        err = nvs_get_u16(nvs_handle, WAKEUP_FRIENDSHIP_NVS_KEY, &wakeup_friendship_value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to get wakeup friendship value from nvs");
            wakeup_friendship_value = 0;
            return;
        }

        err = nvs_get_u16(nvs_handle, TOUCHHEAD_FRIENDSHIP_NVS_KEY, &touchhead_friendship_value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to get touchhead friendship value from nvs");
            touchhead_friendship_value = 0;
            return;
        }

        err = nvs_get_u16(nvs_handle, CHAT_FRIENDSHIP_NVS_KEY, &chat_friendship_value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to get chat friendship value from nvs");
            chat_friendship_value = 0;
            return;
        }

        err = nvs_get_u16(nvs_handle, OBTAIN_FISH_NVS_KEY, &obtain_fish_value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to get obtain fish value from nvs");
            obtain_fish_value = 0;
            return;
        }

        nvs_close(nvs_handle);
    }

    bool SaveFriendshipConfigToNVS()
    {
        nvs_handle_t nvs_handle;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to open nvs namespace %s when saving friendship config, error is %s", NVS_NAMESPACE, esp_err_to_name(err));
            return false;
        }

        err = nvs_set_str(nvs_handle, CURRENT_DATE_NVS_KEY, current_date.data());
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to set current date to nvs");
            nvs_close(nvs_handle);
            return false;
        }

        err = nvs_set_u16(nvs_handle, WAKEUP_FRIENDSHIP_NVS_KEY, wakeup_friendship_value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to set wakeup friendship value to nvs");
            nvs_close(nvs_handle);
            return false;
        }
        
        err = nvs_set_u16(nvs_handle, TOUCHHEAD_FRIENDSHIP_NVS_KEY, touchhead_friendship_value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to set touchhead friendship value to nvs");
            nvs_close(nvs_handle);
            return false;
        }
        
        err = nvs_set_u16(nvs_handle, CHAT_FRIENDSHIP_NVS_KEY, chat_friendship_value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to set chat friendship value to nvs");
            nvs_close(nvs_handle);
            return false;
        }
        
        err = nvs_set_u16(nvs_handle, OBTAIN_FISH_NVS_KEY, obtain_fish_value);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to set obtain fish value to nvs");
            nvs_close(nvs_handle);
            return false;
        }
        
        err = nvs_commit(nvs_handle);
        if (err != ESP_OK) {
            ESP_LOGE(CULTIVATE_SCREEN_TAG, "Failed to commit nvs when saving friendship config");
            nvs_close(nvs_handle);
            return false;
        }

        nvs_close(nvs_handle);
        return true;
    }

    bool ResetFriendshipConfigDependsOnDate()
    {
        // 如果存在nvs中的当前日期和获取的系统日期不一样，则清空nvs中config的数据，并保存新的日期
        std::string system_date = getCurrentDateFromSystem();
        if (current_date != system_date) {
            current_date = system_date;
            wakeup_friendship_value = 0;
            touchhead_friendship_value = 0;
            chat_friendship_value = 0;
            obtain_fish_value = 0;
            return true;
        }else{
            ESP_LOGI(CULTIVATE_SCREEN_TAG, "Current date in nvs is the same as system date, no need to update config");
            return false;
        }
    }

    void ResetFriendshipConfigAndSaveToNVS()
    {
        current_date = getCurrentDateFromSystem();
        wakeup_friendship_value = 0;
        touchhead_friendship_value = 0;
        chat_friendship_value = 0;
        obtain_fish_value = 0;
        SaveFriendshipConfigToNVS();
        ESP_LOGI(CULTIVATE_SCREEN_TAG, "Reset friendship config");
    }

    uint16_t friendship_value = 0;
    uint16_t fish_value = 0;

    std::string current_date;
    uint16_t wakeup_friendship_value = 0;
    uint16_t touchhead_friendship_value = 0;
    uint16_t chat_friendship_value = 0;
    uint16_t obtain_fish_value = 0;
};

inline static void ui_event_cultivate_screen_click_cb(lv_event_t * e)
{
    ESP_LOGI(CULTIVATE_SCREEN_TAG, "ui_event_cultivate_screen_click_cb");
}

inline static void ui_cultivate_set_friendship_value(uint16_t value)
{
    if (value > MAX_FRIENDSHIP_VALUE) {
        value = MAX_FRIENDSHIP_VALUE;
    }

    lv_arc_set_value(ui_cultivate_arc, value);

    char count_label_text[10];
    snprintf(count_label_text, sizeof(count_label_text), "%d / %d", value, MAX_FRIENDSHIP_VALUE);
    lv_label_set_text(ui_cultivate_count_label, count_label_text);
}

inline static void ui_cuitivate_set_fish_value(uint16_t value)
{
    if (value > MAX_FISH_VALUE) {
        value = MAX_FISH_VALUE;
    }

    char fish_count_label_text[10];
    snprintf(fish_count_label_text, sizeof(fish_count_label_text), "x%d", value);
    lv_label_set_text(ui_fish_count_label2, fish_count_label_text);
}

inline static void ui_cultivate_screen_event_callback_register(void)
{
    FriendShipManager& friend_ship_manager = FriendShipManager::GetInstance();

    // friend_ship_manager.SetFriendShipValue(280);
    // friend_ship_manager.IncrementFriendShipValue();
    // friend_ship_manager.SetFishValue(100);

    ui_cultivate_set_friendship_value(friend_ship_manager.GetFriendShipValue());
    ui_cuitivate_set_fish_value(friend_ship_manager.GetFishValue());
}