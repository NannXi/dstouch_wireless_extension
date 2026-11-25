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

#include "esp_log.h"
#include "driver/spi_master.h"
#include <string.h>
#include "include/config.h"

#define TAG             "QSPI_PROJ"
#define SPI_HOST        SPI2_HOST

#ifdef DEVICE_C5
    #define PIN_IO0       7
    #define PIN_IO1       2
    #define PIN_SCLK      6
    #define PIN_CS        10
    #define PIN_IO2       5
    #define PIN_IO3       4
#else
    #define PIN_SCLK    12
    #define PIN_IO0     11
    #define PIN_IO1     13
    #define PIN_IO2     14
    #define PIN_IO3     9
    #define PIN_CS      10
#endif

#define QSPI_MAX_BUF_SIZE    (32 * 1024)

static spi_device_handle_t g_spi_handle = NULL;

void app_qspi_init()
{
    spi_bus_config_t bus_cfg = {
        .mosi_io_num     = PIN_IO0,
        .miso_io_num     = PIN_IO1,
        .sclk_io_num     = PIN_SCLK,
        .quadwp_io_num   = PIN_IO2,
        .quadhd_io_num   = PIN_IO3,
        .max_transfer_sz = QSPI_MAX_BUF_SIZE,
        .flags           = SPICOMMON_BUSFLAG_QUAD, 
    };

    spi_bus_initialize(SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO);

    spi_device_interface_config_t dev_cfg = {
        .mode               = 0,
        .clock_speed_hz     = SPI_MASTER_FREQ_20M,
        .spics_io_num       = PIN_CS,
        .queue_size         = 8,
        .command_bits       = 0,
        .address_bits       = 0,
        .dummy_bits         = 0,
        .flags              = SPI_DEVICE_HALFDUPLEX,
        //.input_delay_ns = 7, 
    };
    spi_bus_add_device(SPI_HOST, &dev_cfg, &g_spi_handle);

    ESP_LOGI(TAG, "QSPI 初始化完成 | 40MHz | DMA模式");
}

uint32_t qspi_read_wave(uint8_t *buf, uint32_t depth_bytes)
{
    if (!buf || depth_bytes == 0 || depth_bytes > QSPI_MAX_BUF_SIZE) {
        return 0;
    }

    spi_transaction_t trans = {
        .flags      = SPI_TRANS_MODE_QIO,
        .rxlength   = depth_bytes * 8,
        .rx_buffer  = buf,
    };

    esp_err_t ret = 0;
#ifdef DEVICE_C5
    ret = spi_device_transmit(g_spi_handle, &trans);
#else
    ret = spi_device_polling_transmit(g_spi_handle, &trans); 
#endif
    return (ret == ESP_OK) ? depth_bytes : 0;
}

void app_qspi_deinit(void)
{
    if (g_spi_handle != NULL) {
        esp_err_t error = spi_bus_remove_device(g_spi_handle);
        if (error != ESP_OK) {
            ESP_LOGE(TAG, "failed to remove QSPI device: %s", esp_err_to_name(error));
            return;
        }
        g_spi_handle = NULL;
    }

    esp_err_t error = spi_bus_free(SPI_HOST);
    if (error == ESP_OK) {
        ESP_LOGI(TAG, "QSPI service stopped for firmware update.");
    }
    else {
        ESP_LOGE(TAG, "failed to stop QSPI bus: %s", esp_err_to_name(error));
    }
}
