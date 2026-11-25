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

#include <string.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "include/app_netpacket.h"
#include "include/app_internal.h"

#define TAG "FirmwareUpdate"
#define FIRMWARE_PACKET_DATA_SIZE 1200U
#define FIRMWARE_MAX_IMAGE_SIZE   (3U * 1024U * 1024U)

static uint8_t *s_image;
static uint8_t *s_received;
static uint32_t s_total_bytes;
static uint16_t s_packet_count;
static uint16_t s_received_count;
static bool s_ota_task_started;

void firmware_update_reset(void)
{
    if (s_image) heap_caps_free(s_image);
    if (s_received) free(s_received);
    s_image = NULL;
    s_received = NULL;
    s_total_bytes = 0;
    s_packet_count = 0;
    s_received_count = 0;
    s_ota_task_started = false;
}

void firmware_update_handle_request(const char *data, int len)
{
    if (len < (int)sizeof(struct NetDeviceFirmwareUpdateRequest)) {
        ESP_LOGE(TAG, "upload request is too short, len=%d expected=%u",
                 len, (unsigned)sizeof(struct NetDeviceFirmwareUpdateRequest));
        return;
    }
    const struct NetDeviceFirmwareUpdateRequest *request =
        (const struct NetDeviceFirmwareUpdateRequest *)data;
    if (!request->packet_num || !request->total_byte_num ||
        request->total_byte_num > FIRMWARE_MAX_IMAGE_SIZE ||
        request->packet_num != (request->total_byte_num + FIRMWARE_PACKET_DATA_SIZE - 1) /
                               FIRMWARE_PACKET_DATA_SIZE) {
        ESP_LOGE(TAG, "invalid upload request");
        return;
    }

    firmware_update_reset();
    s_image = heap_caps_malloc((size_t)request->total_byte_num, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_received = calloc(request->packet_num, 1);
    if (!s_image || !s_received) {
        ESP_LOGE(TAG, "unable to allocate firmware buffer, bytes=%llu",
                 (unsigned long long)request->total_byte_num);
        firmware_update_reset();
        return;
    }
    s_total_bytes = (uint32_t)request->total_byte_num;
    s_packet_count = request->packet_num;
    ESP_LOGI(TAG, "firmware upload prepared, bytes=%lu packets=%u",
             (unsigned long)s_total_bytes, s_packet_count);
}

void firmware_update_handle_packet(const char *data, int len)
{
    if (!s_image || len < (int)sizeof(struct NetDeviceFirmwareUpdatePacket)) {
        ESP_LOGE(TAG, "firmware packet rejected, prepared=%d len=%d", s_image != NULL, len);
        return;
    }
    const struct NetDeviceFirmwareUpdatePacket *packet =
        (const struct NetDeviceFirmwareUpdatePacket *)data;
    const size_t header_size = sizeof(*packet);
    if (packet->index >= s_packet_count || packet->bytes_num > FIRMWARE_PACKET_DATA_SIZE ||
        len != (int)(header_size + packet->bytes_num)) {
        ESP_LOGE(TAG, "invalid firmware packet, index=%u bytes=%u len=%d packets=%u",
                 packet->index, packet->bytes_num, len, s_packet_count);
        return;
    }
    const uint32_t offset = (uint32_t)packet->index * FIRMWARE_PACKET_DATA_SIZE;
    const uint32_t expected = offset + FIRMWARE_PACKET_DATA_SIZE < s_total_bytes ?
        FIRMWARE_PACKET_DATA_SIZE : s_total_bytes - offset;
    if (packet->bytes_num != expected) {
        ESP_LOGE(TAG, "invalid firmware packet size, index=%u bytes=%u expected=%lu",
                 packet->index, packet->bytes_num, (unsigned long)expected);
        return;
    }

    memcpy(s_image + offset, data + header_size, packet->bytes_num);
    if (!s_received[packet->index]) {
        s_received[packet->index] = 1;
        s_received_count++;
        if ((s_received_count % 100U) == 0U || s_received_count == s_packet_count) {
            ESP_LOGI(TAG, "firmware upload progress, received=%u/%u",
                     s_received_count, s_packet_count);
        }
    }
}

static void firmware_ota_task(void *argument)
{
    (void)argument;
    /* Allow the final QUERY response to leave before stopping device services. */
    vTaskDelay(pdMS_TO_TICKS(1500));
    dso_control_prepare_for_restart();
    ESP_LOGI(TAG, "device services stopped, starting OTA write");
    const esp_partition_t *partition = esp_ota_get_next_update_partition(NULL);
    esp_ota_handle_t handle = 0;
    esp_err_t error = partition ? esp_ota_begin(partition, s_total_bytes, &handle) : ESP_FAIL;
    if (error == ESP_OK) error = esp_ota_write(handle, s_image, s_total_bytes);
    if (error == ESP_OK) error = esp_ota_end(handle);
    else if (handle) esp_ota_abort(handle);
    if (error == ESP_OK) error = esp_ota_set_boot_partition(partition);
    if (error == ESP_OK) {
        ESP_LOGI(TAG, "OTA complete, restarting");
        vTaskDelay(pdMS_TO_TICKS(200));
        esp_restart();
    }
    ESP_LOGE(TAG, "OTA failed: %s", esp_err_to_name(error));
    firmware_update_reset();
    vTaskDelete(NULL);
}

void firmware_update_handle_query(const char *data, int len)
{
    if (len < (int)sizeof(struct NetDeviceFirmwareUpdateQuery)) {
        ESP_LOGE(TAG, "upload query is too short, len=%d expected=%u",
                 len, (unsigned)sizeof(struct NetDeviceFirmwareUpdateQuery));
        return;
    }
    const struct NetDeviceFirmwareUpdateQuery *query =
        (const struct NetDeviceFirmwareUpdateQuery *)data;
    if (!s_received || query->start_index > query->end_index ||
        query->end_index >= s_packet_count ||
        query->end_index - query->start_index >= 64) {
        ESP_LOGE(TAG, "invalid upload query, start=%u end=%u packets=%u prepared=%d",
                 query->start_index, query->end_index, s_packet_count, s_received != NULL);
        return;
    }

    struct NetDeviceFirmwareUpdateQueryResponse response = {0};
    response.cmd = NET_DEVICE_FIRMWARE_UPLOAD_QUERY_RESPONSE;
    response.start_index = query->start_index;
    response.end_index = query->end_index;
    for (uint16_t index = query->start_index; index <= query->end_index; ++index) {
        if (s_received[index]) response.success_indexs |= 1ULL << (index - query->start_index);
    }
    ESP_LOGI(TAG, "upload query response, range=%u-%u received=%u/%u bits=0x%llx",
             query->start_index, query->end_index, s_received_count, s_packet_count,
             (unsigned long long)response.success_indexs);
    if (!send_data_to_client((const char *)&response, sizeof(response))) {
        ESP_LOGE(TAG, "failed to send upload query response");
        return;
    }

    if (s_received_count == s_packet_count && !s_ota_task_started) {
        s_ota_task_started = true;
        if (xTaskCreate(firmware_ota_task, "firmware_ota", 6144, NULL, 8, NULL) != pdPASS) {
            ESP_LOGE(TAG, "failed to create OTA task");
            s_ota_task_started = false;
        }
    }
}
