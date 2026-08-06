/*
 * ESP32 BLE GATT demo
 * --------------------
 * Portfolio / proof-of-concept piece: advertises a custom GATT service with
 * one readable+notifiable "sensor" characteristic (simulated reading,
 * updates every 2s) and one writable "control" characteristic that drives
 * the onboard LED. Uses the NimBLE host stack.
 *
 * See main/gatt_svc.c for the service/characteristic definitions and UUIDs.
 */

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "driver/gpio.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"

#include "gatt_svc.h"

static const char *TAG = "ble_demo";

static uint8_t s_own_addr_type;

static void ble_app_advertise(void);

static int ble_gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        ESP_LOGI(TAG, "connection %s; status=%d",
                 event->connect.status == 0 ? "established" : "failed",
                 event->connect.status);
        if (event->connect.status != 0) {
            ble_app_advertise();
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "disconnected; reason=%d", event->disconnect.reason);
        gatt_svc_reset_conn();
        ble_app_advertise();
        break;

    case BLE_GAP_EVENT_SUBSCRIBE:
        gatt_svc_subscribe_cb(event->subscribe.conn_handle,
                               event->subscribe.attr_handle,
                               event->subscribe.cur_notify != 0);
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        ble_app_advertise();
        break;

    default:
        break;
    }
    return 0;
}

static void ble_app_advertise(void)
{
    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.tx_pwr_lvl_is_present = 1;
    fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;

    const char *name = ble_svc_gap_device_name();
    fields.name = (uint8_t *)name;
    fields.name_len = strlen(name);
    fields.name_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_set_fields failed: %d", rc);
        return;
    }

    struct ble_gap_adv_params adv_params;
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                            &adv_params, ble_gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_start failed: %d", rc);
        return;
    }

    ESP_LOGI(TAG, "advertising as '%s'", name);
}

static void ble_app_on_sync(void)
{
    int rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_id_infer_auto failed: %d", rc);
        return;
    }
    ble_app_advertise();
}

static void ble_app_on_reset(int reason)
{
    ESP_LOGW(TAG, "NimBLE host reset; reason=%d", reason);
}

static void nimble_host_task(void *param)
{
    nimble_port_run(); /* blocks until nimble_port_stop() is called */
    nimble_port_freertos_deinit();
}

static void led_init(void)
{
    gpio_reset_pin(CONFIG_DEMO_LED_GPIO);
    gpio_set_direction(CONFIG_DEMO_LED_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(CONFIG_DEMO_LED_GPIO, 0);
}

void app_main(void)
{
    esp_err_t nvs_ret = nvs_flash_init();
    if (nvs_ret == ESP_ERR_NVS_NO_FREE_PAGES || nvs_ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        /* NVS partition layout changed (e.g. different IDF version previously
         * flashed) -- erase and retry rather than aborting/boot-looping. */
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_ret);

    led_init();

    ESP_ERROR_CHECK(nimble_port_init());

    ble_hs_cfg.sync_cb = ble_app_on_sync;
    ble_hs_cfg.reset_cb = ble_app_on_reset;

    gatt_svc_init();

    ble_svc_gap_device_name_set(CONFIG_DEMO_BLE_DEVICE_NAME);

    nimble_port_freertos_init(nimble_host_task);
}
