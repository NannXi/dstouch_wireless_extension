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

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "string.h"
#include "driver/gpio.h"

#include "app_uart.h"

#include "config.h"

#ifdef DEVICE_C5
    #define TXD_PIN (GPIO_NUM_23)
#else
    #define TXD_PIN (GPIO_NUM_18)
#endif

#define RXD_PIN (UART_PIN_NO_CHANGE)

// #include <stdio.h>

static const int RX_BUF_SIZE = 256;

#define TAG         "app_uart"


/// @brief 
/// @param tag 
/// @param buffer 

void pri_text(const char *tag, const void *buffer)
{
    printf(" %s:",tag);
    char *char_buffer = (char *)buffer; 
    for (size_t i = 0; i < 50; i++)
    {
        if (char_buffer[i] == ' '||char_buffer[i] == ',')
        {
            // if (char_buffer[i] == ' ')
            // {
            //     /* code */
            // }

            printf("%c ", char_buffer[i]); 
            for (size_t y = 1; y <= 20; y++)
            {
                if (char_buffer[i + y] != ' ' && char_buffer[i + y] != '\r') 
                {
                    if (char_buffer[i + y] == ',')
                    {
                        printf(", ");
                    }
                    else
                    {
                        printf("%02X ", (uint8_t)char_buffer[i + y]); 
                    }
                }
                else
                {
                    printf("\n");
                    break;
                }
            }
            break;
        }
        else
        {
            printf("%c", char_buffer[i]); 
        }
    }
    printf("\n");
}

/// @brief 
/// @param tag 
/// @param buffer 
void pri_hex(const char *tag, const void *buffer)
{
    printf(" %s:", tag);

    uint8_t *char_buffer = (uint8_t *)buffer; 
    for (int i = 0; i < 50; i++)
    {

        printf("%02X ", char_buffer[i]); 
    }
    printf("\n");
}

void app_uart_init() 
{
    const uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    
    uart_driver_install(UART_NUM_1, RX_BUF_SIZE * 2, 0, 0, NULL, 0);
    uart_param_config(UART_NUM_1, &uart_config);
    uart_set_pin(UART_NUM_1, TXD_PIN, RXD_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
}

void app_uart_deinit(void)
{
    uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(200));
    esp_err_t error = uart_driver_delete(UART_NUM_1);
    if (error == ESP_OK) {
        ESP_LOGI(TAG, "UART service stopped for firmware update.");
    }
    else {
        ESP_LOGE(TAG, "failed to stop UART service: %s", esp_err_to_name(error));
    }
}

int IRAM_ATTR uart_sendData(const char* logName, const void* data, size_t len)
{
    const int txBytes = uart_write_bytes(UART_NUM_1, data, len);
    return txBytes;
}

int IRAM_ATTR uart_send_init_cmd(void)
{
    uint8_t cmd_buf[4] = {0xFF, 0x00, 0x00, 0x00};
    return uart_sendData(TAG, cmd_buf, sizeof(cmd_buf));
}

int IRAM_ATTR uart_send_progress(uint8_t percent)
{
    uint8_t cmd_buf[4] = {0xFF, 0x01, 0x02, percent};
    return uart_sendData(TAG, cmd_buf, sizeof(cmd_buf));
}

int IRAM_ATTR uart_send_error_cmd(void)
{
    uint8_t cmd_buf[4] = {0xFF, 0x01, 0x01, 0x00};
    return uart_sendData(TAG, cmd_buf, sizeof(cmd_buf));
}

int IRAM_ATTR uart_send_done_cmd(void)
{
    uint8_t cmd_buf[4] = {0xFF, 0x01, 0x00, 0x00};
    return uart_sendData(TAG, cmd_buf, sizeof(cmd_buf));
}

int IRAM_ATTR uart_send_write_config_to_osc_cmd(void)
{
    uint8_t cmd_buf[4] = {0xFF, 0x02, 0x00, 0x00};
    return uart_sendData(TAG, cmd_buf, sizeof(cmd_buf));
}

int IRAM_ATTR uart_send_read_config_from_osc_cmd(void)
{
    uint8_t cmd_buf[4] = {0xFF, 0x03, 0x00, 0x00};
    return uart_sendData(TAG, cmd_buf, sizeof(cmd_buf));
}

int IRAM_ATTR uart_send_transfer_request_cmd(void)
{
    uint8_t cmd_buf[4] = {0xFF, 0x01, 0x03, 0x00};
    return uart_sendData(TAG, cmd_buf, sizeof(cmd_buf));
}

int IRAM_ATTR uart_send_ctrl_mode_cmd(uint8_t mode)
{
    uint8_t cmd_buf[4] = {0xFF, 0x04, 0x00, mode};
    return uart_sendData(TAG, cmd_buf, sizeof(cmd_buf));
}

int IRAM_ATTR uart_send_run_cmd(void)
{
    uint8_t cmd_buf[4] = {0xFF, 0x08, 0x00, 0x01};
    return uart_sendData(TAG, cmd_buf, sizeof(cmd_buf));
}

int IRAM_ATTR uart_send_stop_cmd(void)
{
    uint8_t cmd_buf[4] = {0xFF, 0x08, 0x00, 0x00};
    return uart_sendData(TAG, cmd_buf, sizeof(cmd_buf));
}


void app_uart(void)
{
    app_uart_init();
/*
    // printf("uart_test:\n");
    static const char *tx_data = "TX_Data";
    esp_log_level_set(tx_data, ESP_LOG_INFO);
    uint8_t write_data[] = {0X12, 0X23};
    uart_sendData(tx_data, write_data, sizeof(write_data));
*/
}

