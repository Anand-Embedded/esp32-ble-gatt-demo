/*
 * Custom GATT service for the BLE demo.
 *
 * Service:    12345678-1234-5678-1234-56789abcdef0
 *   Sensor characteristic (read + notify): 12345678-1234-5678-1234-56789abcdef1
 *       -- simulated reading, updated every 2s, notified to a subscribed client
 *   Control characteristic (write):        12345678-1234-5678-1234-56789abcdef2
 *       -- 1 byte: 0x01 = LED on, 0x00 = LED off
 *
 * These UUIDs are arbitrary and made up for this demo -- swap them for
 * properly allocated UUIDs (or the relevant SIG-adopted UUIDs, if this
 * matches a standard profile) in a real project.
 */

#include <assert.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/gpio.h"

#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include "gatt_svc.h"

static const char *TAG = "gatt_svc";

/* 12345678-1234-5678-1234-56789abcdef0 */
static const ble_uuid128_t svc_uuid =
    BLE_UUID128_INIT(0xf0, 0xde, 0xbc, 0x9a, 0x78, 0x56, 0x34, 0x12,
                      0x78, 0x56, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12);

/* 12345678-1234-5678-1234-56789abcdef1 */
static const ble_uuid128_t sensor_chr_uuid =
    BLE_UUID128_INIT(0xf1, 0xde, 0xbc, 0x9a, 0x78, 0x56, 0x34, 0x12,
                      0x78, 0x56, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12);

/* 12345678-1234-5678-1234-56789abcdef2 */
static const ble_uuid128_t control_chr_uuid =
    BLE_UUID128_INIT(0xf2, 0xde, 0xbc, 0x9a, 0x78, 0x56, 0x34, 0x12,
                      0x78, 0x56, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12);

static uint16_t sensor_val_handle;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool s_notify_enabled = false;
static uint16_t s_sensor_value = 0; /* simulated reading, arbitrary units */

static int sensor_chr_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                                 struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    uint16_t value = s_sensor_value;
    int rc = os_mbuf_append(ctxt->om, &value, sizeof(value));
    return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int control_chr_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                                  struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    uint8_t value = 0;
    uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
    if (len != 1) {
        ESP_LOGW(TAG, "control write: unexpected length %u (want 1)", len);
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }

    int rc = ble_hs_mbuf_to_flat(ctxt->om, &value, sizeof(value), NULL);
    if (rc != 0) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    gpio_set_level(CONFIG_DEMO_LED_GPIO, value ? 1 : 0);
    ESP_LOGI(TAG, "control write -> LED %s", value ? "ON" : "OFF");
    return 0;
}

static const struct ble_gatt_svc_def gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]){
            {
                .uuid = &sensor_chr_uuid.u,
                .access_cb = sensor_chr_access_cb,
                .val_handle = &sensor_val_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
            },
            {
                .uuid = &control_chr_uuid.u,
                .access_cb = control_chr_access_cb,
                .flags = BLE_GATT_CHR_F_WRITE,
            },
            { 0 }, /* terminator */
        },
    },
    { 0 }, /* terminator */
};

static void sensor_update_task(void *arg)
{
    while (1) {
        /* Simulated reading -- replace with a real ADC/I2C sensor read in
         * an actual project. */
        s_sensor_value = (s_sensor_value + 7) % 1000;

        if (s_notify_enabled && s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
            struct os_mbuf *om = ble_hs_mbuf_from_flat(&s_sensor_value, sizeof(s_sensor_value));
            if (om != NULL) {
                ble_gatts_notify_custom(s_conn_handle, sensor_val_handle, om);
                ESP_LOGI(TAG, "notified sensor value: %u", s_sensor_value);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

void gatt_svc_subscribe_cb(uint16_t conn_handle, uint16_t attr_handle, bool notify_enabled)
{
    if (attr_handle == sensor_val_handle) {
        s_conn_handle = conn_handle;
        s_notify_enabled = notify_enabled;
        ESP_LOGI(TAG, "sensor characteristic subscription: %s",
                 notify_enabled ? "enabled" : "disabled");
    }
}

void gatt_svc_reset_conn(void)
{
    /* Unconditional -- a client that just drops the link (rather than
     * writing the CCCD to unsubscribe first) never triggers
     * gatt_svc_subscribe_cb(), so this must not depend on attr_handle
     * matching anything. Without this, sensor_update_task() would keep
     * calling ble_gatts_notify_custom() against a stale conn_handle every
     * 2s after every disconnect that isn't a clean unsubscribe. */
    s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    s_notify_enabled = false;
    ESP_LOGI(TAG, "connection state reset (disconnect)");
}

void gatt_svc_init(void)
{
    ble_svc_gap_init();
    ble_svc_gatt_init();

    int rc = ble_gatts_count_cfg(gatt_svcs);
    assert(rc == 0);

    rc = ble_gatts_add_svcs(gatt_svcs);
    assert(rc == 0);

    xTaskCreate(sensor_update_task, "ble_sensor_update", 4096, NULL, 5, NULL);
}
