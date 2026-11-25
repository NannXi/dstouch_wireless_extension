# This file is part of the DSTouch wireless extension module firmware.
#
# Copyright (C) 2026 Shenzhen DreamSource Exploration Technology Co., Ltd.
#
# This code is the property of Shenzhen DreamSource Exploration Technology Co., Ltd.
#
# SPDX-License-Identifier: Apache-2.0
#
# We reserve the right to modify this code for improvements,
# bug fixes, and security enhancements.
# We are not liable for any use of this code.

idf_component_register(
    SRCS 
        "app_i2c.c"
        "app_qspi.c"
        "app_uart.c"
        "app_key.c"
        "app_main.c"        
        "app_udp_server.c"
        "app_udp_discover.c"
        "app_wifi_service.c"
        "app_dso_control.c"
        "app_udp_dispatch.c"
        "app_firmware_update.c"
        "app_demo_wave.c"
        "app_scpi_dispatch.c"
        "app_param_build.c"
        "app_config_service.c"
        "app_main_service.c"
        "app_led.c"
       
    INCLUDE_DIRS 
        "."
        "include"
    REQUIRES
        nvs_flash
        driver
        esp_driver_uart
        esp_driver_i2c
        esp_wifi
        lwip
        esp_netif
        esp_event
        freertos
        log
        soc
        hal
        esp_timer
        spi_flash
        esp_http_server
        app_update
)
