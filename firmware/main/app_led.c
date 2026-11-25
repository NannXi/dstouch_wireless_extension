/*
 * This file is part of the DSTouch wireless extension module firmware.
 *
 * Copyright (C) 2026 Shenzhen DreamSource Exploration Technology Co., Ltd.
 *
 * This code is the property of Shenzhen DreamSource Exploration Technology Co., Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * We reserve the right to modify this code for improvements,
 * bug fixes, and security enhancements.
 * We are not liable for any use of this code.
 */

// 文件路径: d:\workdir\esp32\dstouch_ext_32\main\app_led.c
#include "driver/gpio.h"
#include "esp_log.h"
#include "include/app_event_define.h"
#include "include/app_internal.h"

#define TAG             "LED"
#define LED_RED_GPIO    14
#define LED_GREEN_GPIO  13

#define LED_STATE_NONE      0
#define LED_STATE_GREEN     1
#define LED_STATE_RED       2

static uint8_t  s_led_state = LED_STATE_NONE;


void open_led_red()
{
    if (s_led_state != LED_STATE_RED){
        gpio_set_level(LED_RED_GPIO, 1);
            gpio_set_level(LED_GREEN_GPIO, 0);
            ESP_LOGI(TAG, "WiFi disconnected or configuration mode, red ON.");
    }
}

void open_led_green()
{
    if (s_led_state != LED_STATE_GREEN){
         gpio_set_level(LED_RED_GPIO, 0);
            gpio_set_level(LED_GREEN_GPIO, 1);
            ESP_LOGI(TAG, "WiFi connected, green ON.");
    }
}

void led_event_listen(int event_id)
{
    switch (event_id) {
        case EVENT_WIFI_CONNECT:
            open_led_green();
            break;
        case EVENT_WIFI_DECONNECT:
        case EVENT_ENTER_CONFIG_MODE:
            open_led_red();
            break;
        default:
            break;
    }
}

void app_led_init()
{
    gpio_config_t io_conf = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = (1ULL << LED_RED_GPIO) | (1ULL << LED_GREEN_GPIO),
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));

    gpio_set_level(LED_RED_GPIO, 1);
    gpio_set_level(LED_GREEN_GPIO, 0);
    ESP_LOGI(TAG, "LED init done, red ON (WiFi not connected).");

    add_event_callback(led_event_listen);
}
