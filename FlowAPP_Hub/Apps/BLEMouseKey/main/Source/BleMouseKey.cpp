#include "BleMouseKey.h"

#include <AppLocalisation.h>

#include <app/event.h>

#include <lvgl/devices/keyboard.h>
#include <lvgl/widgets/card.h>
#include <lvgl/widgets/list.h>
#include <lvgl/widgets/toolbar.h>

#include <tactility/error.h>
#include <tactility/log.h>

#include <freertos/task.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

namespace {

constexpr auto* TAG = "BleMouseKey";

// The BLE HID host in the firmware creates these devices when a peer connects.
constexpr const char* BLE_KEYBOARD_DEVICE = "ble_keyboard0";
constexpr const char* BLE_MOUSE_DEVICE = "ble_mouse0";

constexpr uint32_t CONNECT_TIMEOUT_MS = 15000;
constexpr uint32_t REFRESH_PERIOD_MS = 1000;
constexpr size_t MAX_PEERS = 32;

struct PeerClickData {
    Context* context;
    BtAddr address;
    bool connected;
};

uint32_t nowMs() {
    return static_cast<uint32_t>(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

void sendCommand(Context* ctx, BleCommandType type, const BtAddr* address = nullptr, bool value = false) {
    if (ctx->commandQueue == nullptr) {
        return;
    }

    BleCommand command {};
    command.type = type;
    command.value = value;
    if (address != nullptr) {
        memcpy(command.address, *address, BT_ADDR_LEN);
    }

    if (xQueueSend(ctx->commandQueue, &command, 0) != pdTRUE) {
        LOG_W(TAG, "Command queue full");
        return;
    }
    task_event_group_signal(ctx->eventGroup, ctx->commandBit);
}

bool deviceReady(const char* name) {
    Device* device = nullptr;
    if (device_get_by_name(name, &device) != ERROR_NONE) {
        return false;
    }
    const bool ready = device_is_ready(device);
    device_put(device);
    return ready;
}

bool sameAddress(const BtAddr& left, const BtAddr& right) {
    return memcmp(left, right, BT_ADDR_LEN) == 0;
}

void upsertPeer(Context* ctx, const BtPeerRecord& record) {
    for (auto& peer : ctx->peers) {
        if (sameAddress(peer.addr, record.addr)) {
            peer = record;
            return;
        }
    }
    if (ctx->peers.size() < MAX_PEERS) {
        ctx->peers.push_back(record);
    }
}

void setPeerConnected(Context* ctx, const BtAddr& address, bool connected) {
    for (auto& peer : ctx->peers) {
        if (sameAddress(peer.addr, address)) {
            peer.connected = connected;
            if (connected) {
                peer.paired = true;
            }
            return;
        }
    }
}

void setPeerPaired(Context* ctx, const BtAddr& address, bool paired) {
    for (auto& peer : ctx->peers) {
        if (sameAddress(peer.addr, address)) {
            peer.paired = paired;
            return;
        }
    }
}

void refreshDevices(Context* ctx) {
    if (!ctx->btAvailable) {
        ctx->keyboardConnected = false;
        ctx->mouseConnected = false;
        ctx->scanning = false;
        return;
    }

    BtRadioState state = BT_RADIO_STATE_OFF;
    if (bluetooth_get_radio_state(ctx->btDevice, &state) == ERROR_NONE) {
        ctx->radioState = state;
    }

    const bool radioOn = ctx->radioState == BT_RADIO_STATE_ON;
    ctx->keyboardConnected = radioOn && deviceReady(BLE_KEYBOARD_DEVICE);
    ctx->mouseConnected = radioOn && deviceReady(BLE_MOUSE_DEVICE);
    ctx->scanning = radioOn && bluetooth_is_scanning(ctx->btDevice);

    if (ctx->connecting.load() && nowMs() - ctx->connectStartedMs > CONNECT_TIMEOUT_MS) {
        // The firmware's HID host also has its own timeout. Ask it to drop a stale connection so a
        // later attempt isn't rejected with "already connecting or connected".
        ctx->connecting.store(false);
        if (ctx->btAvailable && ctx->btDevice != nullptr) {
            bluetooth_host_disconnect(ctx->btDevice, ctx->connectingAddr);
        }
    }
}

uint8_t rssiPercent(int8_t rssi) {
    int percent = 100 + rssi;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    return static_cast<uint8_t>(percent);
}

const char* peerName(const BtPeerRecord& peer) {
    return peer.name[0] != '\0' ? peer.name : nullptr;
}

void setStatusLabel(lv_obj_t* label, bool available, bool connected) {
    if (label == nullptr) {
        return;
    }

    const char* text;
    lv_color_t color;
    if (!available) {
        text = tr("Unavailable");
        color = lv_palette_main(LV_PALETTE_GREY);
    } else if (connected) {
        text = tr("Connected");
        color = lv_palette_main(LV_PALETTE_GREEN);
    } else {
        text = tr("Not connected");
        color = lv_palette_main(LV_PALETTE_GREY);
    }

    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, color, LV_STATE_DEFAULT);
}

lv_obj_t* createStatusRow(lv_obj_t* parent, const char* title, lv_obj_t** out_value) {
    lv_obj_t* row = lv_obj_create(parent);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(row, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(row, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_set_scrollable(row, false);

    lv_obj_t* label = lv_label_create(row);
    lv_label_set_text(label, title);
    lv_obj_set_flex_grow(label, 1);

    lv_obj_t* value = lv_label_create(row);
    lv_label_set_text(value, tr("Not connected"));
    lv_obj_set_style_text_color(value, lv_palette_main(LV_PALETTE_GREY), LV_STATE_DEFAULT);
    *out_value = value;
    return row;
}

lv_obj_t* createSection(lv_obj_t* parent, const char* title) {
    lv_obj_t* label = lv_label_create(parent);
    lv_label_set_text(label, title);
    lv_obj_set_style_pad_top(label, 8, LV_STATE_DEFAULT);

    lv_obj_t* card = lvgl_card_create(parent);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(card, 0, LV_STATE_DEFAULT);

    lv_obj_t* list = lvgl_list_create(card);
    lv_obj_set_size(list, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(list, 0, LV_STATE_DEFAULT);
    return list;
}

void onPeerClicked(lv_event_t* event) {
    auto* data = static_cast<PeerClickData*>(lv_event_get_user_data(event));
    if (data == nullptr || data->context == nullptr) {
        return;
    }
    if (data->context->connecting.load()) {
        return;
    }

    if (data->connected) {
        sendCommand(data->context, BleCommandType::Disconnect, &data->address);
    } else {
        sendCommand(data->context, BleCommandType::Connect, &data->address);
    }
}

void addPeerRow(lv_obj_t* list, Context* ctx, const BtPeerRecord& peer) {
    const char* name = peerName(peer);
    char text[BT_NAME_MAX + 32];
    if (peer.paired || peer.connected) {
        snprintf(text, sizeof(text), "%s - %s", name != nullptr ? name : tr("Unknown device"),
                 peer.connected ? tr("Connected") : tr("Paired"));
    } else {
        snprintf(text, sizeof(text), "%s - %u%%", name != nullptr ? name : tr("Unknown device"),
                 static_cast<unsigned>(rssiPercent(peer.rssi)));
    }

    lv_obj_t* button = lvgl_list_add_button(list, nullptr, text);
    auto* data = new(std::nothrow) PeerClickData { ctx, {}, peer.connected };
    if (data == nullptr) {
        return;
    }
    memcpy(data->address, peer.addr, BT_ADDR_LEN);

    lv_obj_add_event_cb(button, onPeerClicked, LV_EVENT_SHORT_CLICKED, data);
    lv_obj_add_event_cb(button, [](lv_event_t* event) {
        delete static_cast<PeerClickData*>(lv_event_get_user_data(event));
    }, LV_EVENT_DELETE, nullptr);
}

void updatePeerList(Context* ctx) {
    if (ctx->peersList == nullptr) {
        return;
    }

    lv_obj_clean(ctx->peersList);
    if (!ctx->btAvailable) {
        return;
    }

    if (ctx->radioState != BT_RADIO_STATE_ON) {
        lv_obj_t* card = createSection(ctx->peersList, tr("Bluetooth"));
        lvgl_list_add_text(card, tr("Turn on Bluetooth to scan for devices."));
        lvgl_list_hide_last_divider(card);
        return;
    }

    lv_obj_t* pairedList = nullptr;
    for (const auto& peer : ctx->peers) {
        if (!peer.paired && !peer.connected) {
            continue;
        }
        if (pairedList == nullptr) {
            pairedList = createSection(ctx->peersList, tr("Paired"));
        }
        addPeerRow(pairedList, ctx, peer);
    }
    if (pairedList != nullptr) {
        lvgl_list_hide_last_divider(pairedList);
    }

    lv_obj_t* availableList = createSection(ctx->peersList, tr("Available"));
    bool hasAvailable = false;
    for (const auto& peer : ctx->peers) {
        if (peer.paired || peer.connected || peer.name[0] == '\0') {
            continue;
        }
        addPeerRow(availableList, ctx, peer);
        hasAvailable = true;
    }

    if (!hasAvailable) {
        lvgl_list_add_text(availableList, ctx->scanning ? tr("Scanning...") : tr("No devices found."));
    }
    lvgl_list_hide_last_divider(availableList);
}

void updateUiLocked(Context* ctx, bool updatePeers = true) {
    if (ctx->root == nullptr) {
        return;
    }

    if (ctx->radioSwitch != nullptr) {
        lv_obj_remove_state(ctx->radioSwitch, LV_STATE_DISABLED);
        lv_obj_remove_state(ctx->radioSwitch, LV_STATE_CHECKED);
        switch (ctx->radioState) {
            case BT_RADIO_STATE_ON:
                lv_obj_add_state(ctx->radioSwitch, LV_STATE_CHECKED);
                break;
            case BT_RADIO_STATE_ON_PENDING:
                lv_obj_add_state(ctx->radioSwitch, LV_STATE_CHECKED);
                lv_obj_add_state(ctx->radioSwitch, LV_STATE_DISABLED);
                break;
            case BT_RADIO_STATE_OFF:
                break;
            case BT_RADIO_STATE_OFF_PENDING:
                lv_obj_add_state(ctx->radioSwitch, LV_STATE_DISABLED);
                break;
        }
        if (!ctx->btAvailable) {
            lv_obj_add_state(ctx->radioSwitch, LV_STATE_DISABLED);
        }
    }

    if (ctx->spinner != nullptr) {
        const bool visible = ctx->radioState == BT_RADIO_STATE_ON && ctx->scanning;
        lv_obj_set_hidden(ctx->spinner, !visible);
    }

    if (ctx->scanButton != nullptr) {
        const bool enabled = ctx->btAvailable && ctx->radioState == BT_RADIO_STATE_ON && !ctx->scanning;
        if (enabled) {
            lv_obj_remove_state(ctx->scanButton, LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(ctx->scanButton, LV_STATE_DISABLED);
        }
    }
    if (ctx->scanLabel != nullptr) {
        lv_label_set_text(ctx->scanLabel, ctx->scanning ? tr("Scanning...") : tr("Scan"));
    }

    if (ctx->peersList != nullptr) {
        if (ctx->connecting.load()) {
            lv_obj_add_state(ctx->peersList, LV_STATE_DISABLED);
        } else {
            lv_obj_remove_state(ctx->peersList, LV_STATE_DISABLED);
        }
    }

    setStatusLabel(ctx->keyboardStatus, ctx->btAvailable, ctx->keyboardConnected);
    setStatusLabel(ctx->mouseStatus, ctx->btAvailable, ctx->mouseConnected);

    if (ctx->hintLabel != nullptr) {
        const char* hint;
        if (!ctx->btAvailable) {
            hint = tr("No Bluetooth adapter was found.");
        } else if (ctx->radioState != BT_RADIO_STATE_ON) {
            hint = tr("Turn on Bluetooth to scan for devices.");
        } else if (ctx->connecting.load()) {
            hint = tr("Connecting...");
        } else {
            hint = tr("A connected keyboard hides the on-screen keyboard. Touch and the mouse work together.");
        }
        lv_label_set_text(ctx->hintLabel, hint);
    }

    if (updatePeers) {
        updatePeerList(ctx);
    }
}

void onClose(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    app_event_emit_close(ctx->appInstanceId);
}

void onRadioSwitch(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    const bool enabled = lv_obj_has_state(ctx->radioSwitch, LV_STATE_CHECKED);
    sendCommand(ctx, BleCommandType::SetRadio, nullptr, enabled);
}

void onScanClicked(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    sendCommand(ctx, BleCommandType::StartScan);
}

void onDoneClicked(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    LvglSoftwareKeyboard* keyboard = lvgl_software_keyboard_get_last();
    if (keyboard != nullptr) {
        lvgl_software_keyboard_hide(keyboard);
    }
    if (ctx->testArea != nullptr) {
        lv_obj_clear_state(ctx->testArea, LV_STATE_FOCUSED);
    }
}

void buildUi(Context* ctx, lv_obj_t* parent) {
    ctx->root = parent;
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(parent, 0, LV_STATE_DEFAULT);

    lv_obj_t* toolbar = lvgl_toolbar_create(parent, tr("BLE Mouse & Keyboard"));
    lvgl_toolbar_set_nav_action(toolbar, LV_SYMBOL_CLOSE, onClose, ctx);

    ctx->spinner = lvgl_toolbar_add_spinner_action(toolbar);
    lv_obj_set_hidden(ctx->spinner, true);

    ctx->radioSwitch = lvgl_toolbar_add_switch_action(toolbar);
    lv_obj_add_event_cb(ctx->radioSwitch, onRadioSwitch, LV_EVENT_VALUE_CHANGED, ctx);

    lv_obj_t* statusCard = lvgl_card_create(parent);
    lv_obj_set_size(statusCard, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(statusCard, LV_FLEX_FLOW_COLUMN);

    createStatusRow(statusCard, tr("Keyboard"), &ctx->keyboardStatus);
    createStatusRow(statusCard, tr("Mouse"), &ctx->mouseStatus);

    ctx->hintLabel = lv_label_create(statusCard);
    lv_label_set_long_mode(ctx->hintLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(ctx->hintLabel, LV_PCT(100));
    lv_obj_set_style_text_color(ctx->hintLabel, lv_palette_main(LV_PALETTE_GREY), LV_STATE_DEFAULT);
    lv_label_set_text(ctx->hintLabel, tr("Turn on Bluetooth to scan for devices."));

    ctx->scanButton = lv_button_create(parent);
    lv_obj_set_size(ctx->scanButton, LV_PCT(100), LV_SIZE_CONTENT);
    ctx->scanLabel = lv_label_create(ctx->scanButton);
    lv_label_set_text(ctx->scanLabel, tr("Scan"));
    lv_obj_center(ctx->scanLabel);
    lv_obj_add_event_cb(ctx->scanButton, onScanClicked, LV_EVENT_SHORT_CLICKED, ctx);

    ctx->peersList = lv_obj_create(parent);
    lv_obj_set_width(ctx->peersList, LV_PCT(100));
    lv_obj_set_flex_grow(ctx->peersList, 1);
    lv_obj_set_flex_flow(ctx->peersList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(ctx->peersList, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ctx->peersList, 0, LV_STATE_DEFAULT);
    lv_obj_set_scroll_dir(ctx->peersList, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(ctx->peersList, LV_SCROLLBAR_MODE_AUTO);

    lv_obj_t* testCard = lvgl_card_create(parent);
    lv_obj_set_size(testCard, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(testCard, LV_FLEX_FLOW_COLUMN);

    lv_obj_t* testTitle = lv_label_create(testCard);
    lv_label_set_text(testTitle, tr("Test"));

    ctx->testArea = lv_textarea_create(testCard);
    lv_obj_set_width(ctx->testArea, LV_PCT(100));
    lv_textarea_set_one_line(ctx->testArea, true);
    lv_textarea_set_placeholder_text(ctx->testArea, tr("Type here to test the keyboard."));

    lv_obj_t* testHint = lv_label_create(testCard);
    lv_label_set_long_mode(testHint, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(testHint, LV_PCT(100));
    lv_obj_set_style_text_color(testHint, lv_palette_main(LV_PALETTE_GREY), LV_STATE_DEFAULT);
    lv_label_set_text(testHint, tr("The on-screen keyboard is hidden while a hardware keyboard is connected."));

    lv_obj_t* doneButton = lv_button_create(testCard);
    lv_obj_set_size(doneButton, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_t* doneLabel = lv_label_create(doneButton);
    lv_label_set_text(doneLabel, tr("Done"));
    lv_obj_center(doneLabel);
    lv_obj_add_event_cb(doneButton, onDoneClicked, LV_EVENT_SHORT_CLICKED, ctx);
}

void processCommands(Context* ctx) {
    BleCommand command {};
    while (xQueueReceive(ctx->commandQueue, &command, 0) == pdTRUE) {
        switch (command.type) {
            case BleCommandType::SetRadio:
                if (ctx->btAvailable) {
                    const error_t result = bluetooth_set_radio_enabled(ctx->btDevice, command.value);
                    if (result != ERROR_NONE) {
                        LOG_W(TAG, "Failed to change radio state: %s", error_to_string(result));
                    }
                }
                break;

            case BleCommandType::StartScan:
                if (ctx->btAvailable && ctx->radioState == BT_RADIO_STATE_ON) {
                    if (bluetooth_is_scanning(ctx->btDevice)) {
                        LOG_I(TAG, "Scan is already active");
                        break;
                    }
                    const error_t result = bluetooth_scan_start(ctx->btDevice);
                    if (result == ERROR_NONE) {
                        ctx->scanning = true;
                    } else {
                        LOG_W(TAG, "Failed to start scan: %s", error_to_string(result));
                    }
                }
                break;

            case BleCommandType::Connect:
                if (ctx->btAvailable && ctx->radioState == BT_RADIO_STATE_ON) {
                    if (ctx->connecting.load()) {
                        LOG_W(TAG, "Ignoring connect: already connecting");
                        break;
                    }
                    if (bluetooth_is_scanning(ctx->btDevice)) {
                        bluetooth_scan_stop(ctx->btDevice);
                    }
                    memcpy(ctx->connectingAddr, command.address, BT_ADDR_LEN);
                    ctx->connecting.store(true);
                    ctx->connectStartedMs = nowMs();
                    LOG_I(TAG, "Connecting to %02X:%02X:%02X:%02X:%02X:%02X",
                          command.address[0], command.address[1], command.address[2],
                          command.address[3], command.address[4], command.address[5]);
                    const error_t result = bluetooth_host_connect(ctx->btDevice, command.address);
                    if (result != ERROR_NONE) {
                        ctx->connecting.store(false);
                        // The firmware may still consider the previous attempt active. Drop it so a
                        // second tap isn't rejected with "already connecting or connected".
                        bluetooth_host_disconnect(ctx->btDevice, command.address);
                        LOG_W(TAG, "Failed to connect: %s", error_to_string(result));
                    }
                }
                break;

            case BleCommandType::Disconnect:
                if (ctx->btAvailable) {
                    const error_t result = bluetooth_host_disconnect(ctx->btDevice, command.address);
                    if (result != ERROR_NONE) {
                        LOG_W(TAG, "Failed to disconnect: %s", error_to_string(result));
                    }
                }
                break;
        }
    }

    refreshDevices(ctx);
    lvgl_lock();
    updateUiLocked(ctx);
    lvgl_unlock();
}

void handleBtEvent(Context* ctx, const BtEvent& event) {
    bool updatePeers = true;
    switch (event.type) {
        case BT_EVENT_RADIO_STATE_CHANGED:
            ctx->radioState = event.radio_state;
            if (event.radio_state == BT_RADIO_STATE_OFF) {
                ctx->scanning = false;
                ctx->keyboardConnected = false;
                ctx->mouseConnected = false;
                ctx->connecting.store(false);
                ctx->peers.clear();
            }
            break;

        case BT_EVENT_SCAN_STARTED:
            ctx->scanning = true;
            // Keep paired peers visible while a new scan repopulates the available list. Don't
            // rebuild the widget list for every PEER_FOUND: doing that while the user is tapping a
            // row can free the row's callback data and send a stale address to the BLE stack.
            ctx->peers.erase(
                std::remove_if(ctx->peers.begin(), ctx->peers.end(), [](const BtPeerRecord& peer) {
                    return !peer.paired;
                }),
                ctx->peers.end()
            );
            updatePeers = false;
            break;

        case BT_EVENT_SCAN_FINISHED:
            ctx->scanning = false;
            break;

        case BT_EVENT_PEER_FOUND:
            upsertPeer(ctx, event.peer);
            updatePeers = false;
            break;

        case BT_EVENT_CONNECT_STATE_CHANGED:
            upsertPeer(ctx, event.peer);
            break;

        case BT_EVENT_PAIR_RESULT:
            setPeerPaired(ctx, event.pair_result.addr,
                          event.pair_result.result == BT_PAIR_RESULT_SUCCESS);
            break;

        case BT_EVENT_PROFILE_STATE_CHANGED:
            if (event.profile_state.profile == BT_PROFILE_HID_HOST) {
                const bool connected = event.profile_state.state == BT_PROFILE_STATE_CONNECTED;
                setPeerConnected(ctx, event.profile_state.addr, connected);
                if (connected || event.profile_state.state == BT_PROFILE_STATE_IDLE) {
                    ctx->connecting.store(false);
                }
            }
            break;

        default:
            break;
    }

    refreshDevices(ctx);
    lvgl_lock();
    updateUiLocked(ctx, updatePeers);
    lvgl_unlock();
}

void refreshTimerCallback(lv_timer_t* timer) {
    auto* ctx = static_cast<Context*>(lv_timer_get_user_data(timer));
    task_event_group_signal(ctx->eventGroup, ctx->refreshBit);
}

} // namespace

void bleMouseKeyCreateWidgets(lv_obj_t* parent, void* userData) {
    auto* ctx = static_cast<Context*>(userData);
    buildUi(ctx, parent);
    updateUiLocked(ctx);
}

void bleMouseKeyDestroyWidgets(void* userData) {
    auto* ctx = static_cast<Context*>(userData);
    ctx->root = nullptr;
    ctx->radioSwitch = nullptr;
    ctx->spinner = nullptr;
    ctx->keyboardStatus = nullptr;
    ctx->mouseStatus = nullptr;
    ctx->hintLabel = nullptr;
    ctx->peersList = nullptr;
    ctx->scanButton = nullptr;
    ctx->scanLabel = nullptr;
    ctx->testArea = nullptr;
}

void bleMouseKeyStopTimer(Context* ctx) {
    if (ctx->refreshTimer != nullptr) {
        lv_timer_delete(ctx->refreshTimer);
        ctx->refreshTimer = nullptr;
    }
}

void bleMouseKeyProcessBtEvents(Context* ctx) {
    if (!ctx->btSubscribed) {
        return;
    }
    BtEvent event {};
    while (bluetooth_event_poll(&ctx->btEventSub, &event) == ERROR_NONE) {
        handleBtEvent(ctx, event);
    }
}

void bleMouseKeyProcessCommands(Context* ctx) {
    processCommands(ctx);
}

void bleMouseKeyRefresh(Context* ctx) {
    refreshDevices(ctx);
    lvgl_lock();
    updateUiLocked(ctx, false);
    lvgl_unlock();
}

void bleMouseKeyCreateRefreshTimer(Context* ctx) {
    lvgl_lock();
    ctx->refreshTimer = lv_timer_create(refreshTimerCallback, REFRESH_PERIOD_MS, ctx);
    lvgl_unlock();
}
