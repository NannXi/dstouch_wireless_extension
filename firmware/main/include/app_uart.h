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


#ifndef _app_uart_H_
#define _app_uart_H_

#include <stddef.h>
#include <stdint.h>

#include "esp_log.h"
#include "driver/uart.h"

void app_uart(void);

// int uart_sendData(const char* logName, const void* data);

void pri_text(const char *tag, const void *buffer);
void pri_hex(const char *tag, const void *buffer);

int uart_sendData(const char* logName, const void* data, size_t len);
 
#endif 
