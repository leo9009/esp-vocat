#include "ui_pomodoro_screen_helper.h"
#include "ui_cultivate_screen_helper.hpp"

static const char * POMODORO_SCREEN = "POMODORO_FOCUS";
static const char * POMODORO_SCREEN1 = "POMODORO_BREAK";
static const uint16_t FRIENDSHIP_COUNT_ADD = 5;

extern "C" void ui_event_pomodoro_add_fish_and_friendship(void)
{
    FriendShipManager& friend_ship_manager = FriendShipManager::GetInstance();
    // 增加一个小鱼干
    friend_ship_manager.AddFishForPomodoroScreen();
    // 增加5点亲密度
    friend_ship_manager.AddFriendshipForPomodoroScreen();
}