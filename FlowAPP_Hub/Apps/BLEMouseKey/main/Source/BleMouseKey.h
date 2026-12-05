#pragma once

#include <lvgl/lvgl.h>

#include <app/instance.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <lvgl_window_manager/window_manager.h>
#include <tactility/concurrent/task_event_group.h>
#include <tactility/device.h>
#include <tactility/drivers/bluetooth.h>

#include <atomic>
#include <vector>

constexpr const char* BLE_MOUSE_KEY_APP_ID = "flowlab.blemousekey";

enum class BleCommandType : uint8_t {
    ToggleScan,
    SetRadio,
    Connect,
    Disconnect,
};

struct BleCommand {
    BleCommandType type;
    BtAddr address = {};
    bool value = false;
};

struct Context {
    AppInstanceId appInstanceId = 0;
    WindowId window = 0;

    Device* btDevice = nullptr;
    BtEventSubscription btEventSub {};
    bool btSubscribed = false;

    TaskEventGroup* eventGroup = nullptr;
    uint32_t commandBit = 0;
    uint32_t refreshBit = 0;
    QueueHandle_t commandQueue = nullptr;

    // Owned by the app task; the UI only reads it through updateUiLocked().
    BtRadioState radioState = BT_RADIO_STATE_OFF;
    bool scanning = false;
    std::atomic<bool> connecting { false };
    bool keyboardConnected = false;
    bool mouseConnected = false;
    bool btAvailable = false;
    uint32_t connectStartedMs = 0;
    BtAddr connectingAddr = {};
    std::vector<BtPeerRecord> peers;

    // UI, guarded by the LVGL lock.
    lv_obj_t* root = nullptr;
    lv_obj_t* radioSwitch = nullptr;
    lv_obj_t* spinner = nullptr;
    lv_obj_t* keyboardStatus = nullptr;
    lv_obj_t* mouseStatus = nullptr;
    lv_obj_t* hintLabel = nullptr;
    lv_obj_t* peersList = nullptr;
    lv_obj_t* scanButton = nullptr;
    lv_obj_t* scanLabel = nullptr;
    lv_obj_t* testArea = nullptr;
    lv_timer_t* refreshTimer = nullptr;
};

/** window_manager_create_ext() callbacks. */
void bleMouseKeyCreateWidgets(lv_obj_t* parent, void* userData);
void bleMouseKeyDestroyWidgets(void* userData);

/** Stops the refresh timer. Call with the LVGL lock held, before the window is removed. */
void bleMouseKeyStopTimer(Context* ctx);

/** App-task helpers used by main.cpp. */
void bleMouseKeyProcessBtEvents(Context* ctx);
void bleMouseKeyProcessCommands(Context* ctx);
void bleMouseKeyRefresh(Context* ctx);
void bleMouseKeyCreateRefreshTimer(Context* ctx);
