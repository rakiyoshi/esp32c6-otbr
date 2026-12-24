// SPDX-License-Identifier: MIT
#include "esp_err.h"
#include "esp_event.h"
#include "esp_openthread.h"
#include "esp_vfs_eventfd.h"
#include "nvs_flash.h"

#if !CONFIG_OPENTHREAD_RADIO || !CONFIG_OPENTHREAD_RCP_USB_SERIAL_JTAG || !CONFIG_ESP_CONSOLE_NONE
#error "USB RCP requires radio-only mode, USB transport, and no text console; regenerate sdkconfig"
#endif

void app_main(void)
{
    // OpenThread task queue and native radio.
    const esp_vfs_eventfd_config_t eventfd_config = {.max_fds = 2};
    ESP_ERROR_CHECK(esp_vfs_eventfd_register(&eventfd_config));
    // Keep stored credentials intact if NVS initialization fails.
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    static const esp_openthread_config_t config = {
        .platform_config = {
            .radio_config = {.radio_mode = RADIO_MODE_NATIVE},
            .host_config = {
                .host_connection_mode = HOST_CONNECTION_MODE_RCP_USB,
                .host_usb_config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT(),
            },
            .port_config = {
                .storage_partition_name = "nvs",
                .netif_queue_size = 10,
                .task_queue_size = 10,
            },
        },
    };
    ESP_ERROR_CHECK(esp_openthread_start(&config));
}
