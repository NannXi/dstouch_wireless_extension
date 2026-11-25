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
#include "esp_system.h"
#include "esp_log.h"

void app_device_run();

#define TAG     "main"

void app_main()
{
    esp_reset_reason_t reason = esp_reset_reason();
    ESP_LOGW("RESET", "reset reason = %d", reason);
  
    app_device_run();
}
