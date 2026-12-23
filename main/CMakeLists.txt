idf_component_register(SRCS "main.c"
                       PRIV_REQUIRES console esp_coex esp_event esp_netif nvs_flash
                                     openthread protocol_examples_common)
