// SPDX-License-Identifier: MIT
#include "esp_coexist.h"
#include "esp_console.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_openthread.h"
#include "esp_openthread_border_router.h"
#include "esp_openthread_lock.h"
#include "esp_openthread_netif_glue.h"
#include "esp_vfs_eventfd.h"
#include "mdns.h"
#include "nvs_flash.h"
#include "openthread/dataset.h"
#include "protocol_examples_common.h"

void app_main(void)
{
    // netif, task queue, border router, native radio.
    const esp_vfs_eventfd_config_t eventfd_config = {.max_fds = 4};
    ESP_ERROR_CHECK(esp_vfs_eventfd_register(&eventfd_config));
    // Keep stored credentials intact if NVS initialization fails.
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(mdns_init());
    ESP_ERROR_CHECK(mdns_hostname_set("esp32c6-otbr"));

    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "esp32c6>";
    // Leave room for the "ot " prefix around the SDK's 255-byte CLI input.
    repl_config.max_cmdline_length = 260;
    const esp_console_dev_usb_serial_jtag_config_t console_config = ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&console_config, &repl_config, &repl));

    static const esp_openthread_config_t config = {
        .netif_config = ESP_NETIF_DEFAULT_OPENTHREAD(),
        .platform_config = {
            .radio_config = {.radio_mode = RADIO_MODE_NATIVE},
            .host_config = {.host_connection_mode = HOST_CONNECTION_MODE_NONE},
            .port_config = {
                .storage_partition_name = "nvs",
                .netif_queue_size = 10,
                .task_queue_size = 10,
            },
        },
    };
    ESP_ERROR_CHECK(esp_openthread_start(&config));
    ESP_ERROR_CHECK(example_connect());
    ESP_ERROR_CHECK(esp_coex_wifi_i154_enable());

    esp_openthread_lock_acquire(portMAX_DELAY);
    esp_openthread_set_backbone_netif(get_example_netif());
    ESP_ERROR_CHECK(esp_openthread_border_router_init());
    otInstance *instance = esp_openthread_get_instance();
    if (otDatasetIsCommissioned(instance)) {
        otOperationalDatasetTlvs dataset;
        ESP_ERROR_CHECK(otDatasetGetActiveTlvs(instance, &dataset) == OT_ERROR_NONE ? ESP_OK : ESP_FAIL);
        ESP_ERROR_CHECK(esp_openthread_auto_start(&dataset));
        ESP_LOGI("otbr", "Saved Thread network started");
    } else {
        ESP_LOGI("otbr", "Configure a Thread dataset using the ot CLI");
    }
    esp_openthread_lock_release();
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}
