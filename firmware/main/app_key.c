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

#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "app_internal.h"
#include "app_event_define.h"

#define TAG "KEY"

#define KEY_GPIO_PIN       24
#define KEY_DEBOUNCE_MS    20
#define KEY_LONG_PRESS_MS  2000
#define KEY_COOLDOWN_MS    3000

static esp_timer_handle_t s_debounce_timer = NULL;
static esp_timer_handle_t s_long_press_timer = NULL;
static esp_timer_handle_t s_cooldown_timer = NULL; 

static bool s_in_debounce = false;
static bool s_key_pressed = false;
static bool s_in_cooldown = false;


static void cooldown_timer_callback(void *arg)
{
    s_in_cooldown = false;
    ESP_LOGD(TAG, "按键冷却结束，可再次触发");
}


static void long_press_timer_callback(void *arg)
{
    if (s_in_cooldown) {
        return;
    }

    ESP_LOGI(TAG, "长按2秒，触发配网模式");
    ESP_LOGI(TAG, "👉 发送配网通知 EVENT_ENTER_CONFIG_MODE");
    post_app_event(EVENT_ENTER_CONFIG_MODE);
    
    s_in_cooldown = true;
    esp_timer_start_once(s_cooldown_timer, KEY_COOLDOWN_MS * 1000);
    ESP_LOGI(TAG, "👉 已开启3秒冷却，期间无法再次触发"); // 
}


static void debounce_timer_callback(void *arg)
{
    int gpio_num = (int)arg;
    int current_level = gpio_get_level(gpio_num);

    s_in_debounce = false;

    if (current_level == 0) {
        if (s_in_cooldown) return;
        
        s_key_pressed = true;
        esp_timer_start_once(s_long_press_timer, KEY_LONG_PRESS_MS * 1000);
        ESP_LOGI(TAG, "👉 按键已按下，启动2秒长按计时");
    } else {
        ESP_LOGI(TAG, "👉 检测到按键松开动作"); 
        if (s_key_pressed) {
            s_key_pressed = false;
            esp_timer_stop(s_long_press_timer); 
            ESP_LOGI(TAG, "👉 已停止长按计时，无任何通知发送"); 
        }
    }
}


static void IRAM_ATTR key_isr_handler(void *arg)
{
    if (s_in_debounce || s_in_cooldown) {
        return;
    }

    s_in_debounce = true;
    esp_timer_start_once(s_debounce_timer, KEY_DEBOUNCE_MS * 1000);
}


void app_key_init()
{
    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << KEY_GPIO_PIN,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_ANYEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));

    esp_err_t ret = gpio_install_isr_service(0);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "GPIO中断安装失败");
        return;
    }
    ESP_ERROR_CHECK(gpio_isr_handler_add(KEY_GPIO_PIN, key_isr_handler, (void*)KEY_GPIO_PIN));

    esp_timer_create_args_t debounce_args = {
        .callback = debounce_timer_callback,
        .arg = (void*)KEY_GPIO_PIN,
        .name = "key_debounce"
    };
    ESP_ERROR_CHECK(esp_timer_create(&debounce_args, &s_debounce_timer));

    esp_timer_create_args_t long_press_args = {
        .callback = long_press_timer_callback,
        .name = "key_long_press"
    };
    ESP_ERROR_CHECK(esp_timer_create(&long_press_args, &s_long_press_timer));

    esp_timer_create_args_t cooldown_args = {
        .callback = cooldown_timer_callback,
        .name = "key_cooldown"
    };
    ESP_ERROR_CHECK(esp_timer_create(&cooldown_args, &s_cooldown_timer));

    ESP_LOGI(TAG, "按键初始化完成 ✅");
}