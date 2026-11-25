idf_component_register(SRCS "button_controller.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_event esp_netif esp_timer esp_wifi nvs_flash lwip)
