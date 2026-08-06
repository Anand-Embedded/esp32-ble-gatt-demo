#pragma once

#include "host/ble_hs.h"

/**
 * @brief Register the demo GATT service (one readable/notifiable sensor
 *        characteristic, one writable control characteristic) with the
 *        NimBLE host. Call after nimble_port_init() and before advertising
 *        starts.
 */
void gatt_svc_init(void);

/**
 * @brief Called from the BLE_GAP_EVENT_SUBSCRIBE handler in app_main.c so
 *        this module knows whether the sensor characteristic has an active
 *        notify subscription on the given connection.
 */
void gatt_svc_subscribe_cb(uint16_t conn_handle, uint16_t attr_handle, bool notify_enabled);

/**
 * @brief Called from the BLE_GAP_EVENT_DISCONNECT handler in app_main.c.
 *        Unconditionally clears the tracked connection/subscription state --
 *        a client that drops the link without writing the CCCD to
 *        unsubscribe first never fires gatt_svc_subscribe_cb(), so this must
 *        be a separate, unconditional reset rather than reusing that
 *        callback with a fake attr_handle.
 */
void gatt_svc_reset_conn(void);
