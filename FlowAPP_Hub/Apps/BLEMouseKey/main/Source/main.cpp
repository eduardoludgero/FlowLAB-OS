#include "BleMouseKey.h"

#include <AppLocalisation.h>

#include <app/event.h>
#include <app/scheduler.h>

#include <lvgl/lvgl.h>
#include <lvgl_window_manager/window_manager.h>

#include <tactility/check.h>
#include <tactility/log.h>

extern "C" {

int main(int argc, char* argv[]) {
    AppL10nScope l10n(BLE_MOUSE_KEY_APP_ID);

    Context ctx {};
    ctx.appInstanceId = app_scheduler_current_app_id();

    TaskEventGroup eventGroup {};
    task_event_group_construct(&eventGroup);
    ctx.eventGroup = &eventGroup;
    check(task_event_group_claim_bit(&eventGroup, &ctx.commandBit) == ERROR_NONE);
    check(task_event_group_claim_bit(&eventGroup, &ctx.refreshBit) == ERROR_NONE);

    ctx.commandQueue = xQueueCreate(8, sizeof(BleCommand));
    check(ctx.commandQueue != nullptr);

    Device* bluetooth = nullptr;
    if (device_get_first_by_type(&BLUETOOTH_TYPE, &bluetooth) == ERROR_NONE) {
        if (!device_is_ready(bluetooth)) {
            device_put(bluetooth);
            bluetooth = nullptr;
        }
    }

    if (bluetooth != nullptr) {
        ctx.btDevice = bluetooth;
        ctx.btAvailable = true;

        BtRadioState radioState = BT_RADIO_STATE_OFF;
        if (bluetooth_get_radio_state(bluetooth, &radioState) == ERROR_NONE) {
            ctx.radioState = radioState;
        }

        if (bluetooth_event_subscribe(bluetooth, &ctx.btEventSub, &eventGroup) == ERROR_NONE) {
            ctx.btSubscribed = true;
        } else {
            LOG_W("BleMouseKey", "Failed to subscribe to Bluetooth events");
        }
    }

    AppEventSubscription subscription {};
    check(app_event_subscribe(&subscription, &eventGroup) == ERROR_NONE);

    WindowId window = window_manager_create_ext(
        ctx.appInstanceId,
        bleMouseKeyCreateWidgets,
        bleMouseKeyDestroyWidgets,
        &ctx
    );
    ctx.window = window;
    bleMouseKeyCreateRefreshTimer(&ctx);

    if (ctx.btSubscribed && ctx.radioState == BT_RADIO_STATE_ON) {
        // Restart an existing scan so this app receives fresh PEER_FOUND events; results found
        // before the subscription are not replayed by the driver.
        if (bluetooth_is_scanning(ctx.btDevice)) {
            bluetooth_scan_stop(ctx.btDevice);
        }
        bluetooth_scan_start(ctx.btDevice);
    }

    bool shouldClose = false;
    while (!shouldClose) {
        uint32_t flags = 0;
        task_event_group_wait_any(&eventGroup, &flags, portMAX_DELAY);

        if ((flags & ctx.commandBit) != 0) {
            bleMouseKeyProcessCommands(&ctx);
        }

        if ((flags & ctx.refreshBit) != 0) {
            bleMouseKeyRefresh(&ctx);
        }

        if (ctx.btSubscribed && (flags & ctx.btEventSub.bit) != 0) {
            bleMouseKeyProcessBtEvents(&ctx);
        }

        AppEvent event {};
        while (app_event_poll(&subscription, &event) == ERROR_NONE) {
            if (event.type == APP_EVENT_CLOSE) {
                shouldClose = true;
                break;
            }
        }
    }

    lvgl_lock();
    bleMouseKeyStopTimer(&ctx);
    lvgl_unlock();

    window_manager_remove(window);

    // Leave an established HID connection alone, but don't leave a scan running after the app closes.
    if (ctx.btDevice != nullptr && bluetooth_is_scanning(ctx.btDevice)) {
        bluetooth_scan_stop(ctx.btDevice);
    }

    if (ctx.btSubscribed) {
        bluetooth_event_unsubscribe(ctx.btDevice, &ctx.btEventSub);
        ctx.btSubscribed = false;
    }
    if (ctx.btDevice != nullptr) {
        device_put(ctx.btDevice);
        ctx.btDevice = nullptr;
    }

    check(app_event_unsubscribe(&subscription) == ERROR_NONE);
    task_event_group_release_bit(&eventGroup, ctx.commandBit);
    task_event_group_release_bit(&eventGroup, ctx.refreshBit);
    task_event_group_destruct(&eventGroup);
    vQueueDelete(ctx.commandQueue);
    ctx.commandQueue = nullptr;

    return 0;
}

} // extern "C"
