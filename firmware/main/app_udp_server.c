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
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"          // 适配新版ESP-IDF（替换旧的esp_event_loop.h）
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "sdkconfig.h"
#include "esp_timer.h"
#include "esp_mac.h"
#include "esp_heap_caps.h"
#include "esp_ota_ops.h"

#include "lwip/err.h"
#include "lwip/sys.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "lwip/netif.h"
#include <lwip/netdb.h> 
#include "include/app_netpacket.h"
#include "include/app_internal.h"
#include "include/app_event_define.h"


void redo_send_loss_packets();
bool waiting_for_all_ack_complete();

#define UDP_SERVICE_PORT        8888
#define CLIENT_LOGIN_KEY        0x18192a3b4c5d6fbb
#define TAG         "UDP_server"
#define SESSION_NVS_NAMESPACE "net-session"
#define SESSION_NVS_LAST_IP   "last-ip"
#define SESSION_NVS_OTA_TOKEN "ota-token"
#define SESSION_NVS_OTA_SOURCE "ota-source"
#define NORMAL_RECONNECT_SECONDS 30
#define OTA_RECONNECT_SECONDS    60

#define PACKET_BLOCK_INFO_SIZE          3
#define PACKET_BLOCK_BUFFER_SIZE        1500
#define WAITING_FOR_ACK_TIMEOUT_TIME    20

#define MAX_REV_BUFFER_COUNT            100
#define MAX_CLINET_PACKET_SIZE          MAX_UDP_PACKET_SZIZE
#define REV_PACKET_BLOCK_SIZE           (MAX_CLINET_PACKET_SIZE + 4)

#define TestBit64(v, n) \
        ((v) & (1ULL << (n)))

#define TestBit32(v, n) \
        ((v) & (1UL << (n)))

#ifdef UDP_ACK_WINDOW_NUM64
    #define TEST_BIT TestBit64
#else
    #define TEST_BIT TestBit32
#endif

void close_all_task_signal();

static int s_fd = 0;
static bool s_has_client = false;
static struct sockaddr_storage s_client_addr; 
static uint32_t s_session_token = 0;
static uint32_t s_last_client_ip = 0;
static bool s_has_last_client_ip = false;
static uint32_t s_ota_reconnect_token = 0;
static int64_t s_reconnect_deadline_us = 0;

static char *s_sended_packets_buffer = NULL;
static uint32_t s_waiting_ack_num;
static uint32_t s_checked_ack_num;
static TaskHandle_t s_ack_event_handle = NULL;

static char *s_received_packets_buffer = NULL;
static int s_writed_packet_index = 0;
static int s_readed_packet_index = 0;

static uint32_t s_current_batch_packet_id = 0;
static bool s_is_waiting_ack;
static int s_redo_send_times;
static uint64_t s_active_updated_id;
static SemaphoreHandle_t s_packet_sem_handle = NULL;
static bool s_is_alloced_buffer = false;
static bool s_is_stop_service = false;
static bool s_is_server_task_running = false;
static bool s_is_read_task_running = false;
static bool s_is_check_task_running = false;
static bool s_is_starting_service = false;
static bool s_reconnect_state_loaded = false;

static char s_send_tmp_sram_buf[1500] __attribute__((aligned(4)));

void reset_server_status()
{
    s_current_batch_packet_id++;
    s_waiting_ack_num = 0;
    s_checked_ack_num = 0;
    s_is_waiting_ack = false;
    s_redo_send_times = 0;
    s_active_updated_id = 0;
}

bool app_has_connected_pc(){
    return s_has_client;
}

uint8_t get_net_connection_state()
{
    if (s_has_client) return NET_DEVICE_CONNECTION_ONLINE;
    if (s_reconnect_deadline_us > esp_timer_get_time()) {
        return NET_DEVICE_CONNECTION_RECONNECTING;
    }
    return NET_DEVICE_CONNECTION_IDLE;
}

uint8_t get_net_reconnect_remaining_seconds()
{
    const int64_t remaining = s_reconnect_deadline_us - esp_timer_get_time();
    if (remaining <= 0) return 0;
    const int64_t seconds = (remaining + 999999) / 1000000;
    return (uint8_t)(seconds > 255 ? 255 : seconds);
}

static bool is_reconnect_protected()
{
    if (s_reconnect_deadline_us == 0) return false;
    if (esp_timer_get_time() < s_reconnect_deadline_us) return true;

    s_reconnect_deadline_us = 0;
    s_session_token = 0;
    s_ota_reconnect_token = 0;
    s_has_last_client_ip = false;
    s_last_client_ip = 0;
    nvs_handle_t handle;
    if (nvs_open(SESSION_NVS_NAMESPACE, NVS_READWRITE, &handle) == ESP_OK) {
        nvs_erase_key(handle, SESSION_NVS_LAST_IP);
        nvs_commit(handle);
        nvs_close(handle);
    }
    return false;
}

static void save_last_client_ip(uint32_t ip)
{
    if (s_has_last_client_ip && s_last_client_ip == ip) return;
    s_last_client_ip = ip;
    s_has_last_client_ip = true;
    nvs_handle_t handle;
    if (nvs_open(SESSION_NVS_NAMESPACE, NVS_READWRITE, &handle) == ESP_OK) {
        nvs_set_u32(handle, SESSION_NVS_LAST_IP, ip);
        nvs_commit(handle);
        nvs_close(handle);
    }
}

static void clear_last_client_ip()
{
    s_last_client_ip = 0;
    s_has_last_client_ip = false;
    nvs_handle_t handle;
    if (nvs_open(SESSION_NVS_NAMESPACE, NVS_READWRITE, &handle) == ESP_OK) {
        nvs_erase_key(handle, SESSION_NVS_LAST_IP);
        nvs_commit(handle);
        nvs_close(handle);
    }
}

static void load_reconnect_state()
{
    nvs_handle_t handle;
    if (nvs_open(SESSION_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return;

    if (nvs_get_u32(handle, SESSION_NVS_LAST_IP, &s_last_client_ip) == ESP_OK) {
        s_has_last_client_ip = true;
    }
    uint32_t ota_source_address = 0;
    const bool has_ota_token =
        nvs_get_u32(handle, SESSION_NVS_OTA_TOKEN, &s_ota_reconnect_token) == ESP_OK &&
        s_ota_reconnect_token != 0 &&
        nvs_get_u32(handle, SESSION_NVS_OTA_SOURCE, &ota_source_address) == ESP_OK;
    if (has_ota_token) {
        esp_err_t error = nvs_erase_key(handle, SESSION_NVS_OTA_TOKEN);
        if (error == ESP_OK) error = nvs_erase_key(handle, SESSION_NVS_OTA_SOURCE);
        if (error == ESP_OK) error = nvs_commit(handle);
        const esp_partition_t *running_partition = esp_ota_get_running_partition();
        if (error == ESP_OK && running_partition != NULL &&
            running_partition->address != ota_source_address) {
            s_reconnect_deadline_us = esp_timer_get_time() +
                (int64_t)OTA_RECONNECT_SECONDS * 1000000;
        }
        else {
            if (error != ESP_OK) {
                ESP_LOGE(TAG, "failed to consume OTA reconnect token: %s",
                         esp_err_to_name(error));
            }
            s_ota_reconnect_token = 0;
            if (s_has_last_client_ip) {
                s_reconnect_deadline_us = esp_timer_get_time() +
                    (int64_t)NORMAL_RECONNECT_SECONDS * 1000000;
            }
        }
    }
    else if (s_has_last_client_ip) {
        s_reconnect_deadline_us = esp_timer_get_time() +
            (int64_t)NORMAL_RECONNECT_SECONDS * 1000000;
    }
    nvs_close(handle);
}

bool save_firmware_reconnect_token()
{
    if (s_session_token == 0) return false;
    const esp_partition_t *running_partition = esp_ota_get_running_partition();
    if (running_partition == NULL) return false;
    nvs_handle_t handle;
    if (nvs_open(SESSION_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return false;
    esp_err_t error = nvs_set_u32(handle, SESSION_NVS_OTA_TOKEN, s_session_token);
    if (error == ESP_OK) {
        error = nvs_set_u32(handle, SESSION_NVS_OTA_SOURCE, running_partition->address);
    }
    if (error == ESP_OK) error = nvs_commit(handle);
    nvs_close(handle);
    return error == ESP_OK;
}

bool app_is_can_send_new_packet(){
    return !s_is_waiting_ack;
}

void sendto_quick(int fd, const char *data, int len, const struct sockaddr_storage *addr)
{
    memcpy(s_send_tmp_sram_buf, data, len);

    sendto(fd,
            s_send_tmp_sram_buf,
            len,
            0,
            (struct sockaddr *)addr,
            sizeof(struct sockaddr_storage)
        );
}

bool send_data_to_client(const char *data, int len)
{
    if (!s_has_client || !data || len < 1 || s_fd <= 0){
        ESP_LOGE(TAG, "ERROR: can't send data, the parameter is invalid.");
        return false;
    }

    const int sent = sendto(s_fd,
                            data,
                            len,
                            0,
                            (struct sockaddr *)&s_client_addr,
                            sizeof(struct sockaddr_storage));
    if (sent != len){
        ESP_LOGE(TAG, "ERROR: send data failed, len:%d sent:%d errno:%d", len, sent, errno);
        return false;
    }
    return true;
}

bool send_data_to_client_with_ack(unsigned short cmd, const char *data, int len)
{
    if (!s_has_client || len < 1 || !s_sended_packets_buffer){
        ESP_LOGE(TAG, "ERROR: can't to send data with ack, the param is invalid.");
        return false;
    }

    if (s_is_waiting_ack){
        ESP_LOGE(TAG, "ERROR: the socket is waiting for ack, can't to send data.");
        return false;        
    }

    if (s_waiting_ack_num >= NET_DEVICE_UDP_ACK_WINDOW){
        s_current_batch_packet_id++;
        s_waiting_ack_num = 0;
        s_checked_ack_num = 0;
    }

    int sended_len = 0;
    const int max_section_data_len = MAX_UDP_PACKET_SZIZE - sizeof(struct NetDeviceIndexPacketResponse);
    int total_section_num = len / max_section_data_len;
    if (len % max_section_data_len != 0){
        total_section_num++;
    }

    while (sended_len < len)
    {
        char *block_head = s_sended_packets_buffer + (s_waiting_ack_num * PACKET_BLOCK_BUFFER_SIZE);
        char *block_body = block_head + PACKET_BLOCK_INFO_SIZE;
        char *wr_buf = block_body;
        struct NetDeviceIndexPacketResponse *inf = (struct NetDeviceIndexPacketResponse*)wr_buf;
        inf->cmd = NET_DEVICE_CMD_INDEX_PACKET;
        inf->section_index = s_waiting_ack_num++;
        inf->batch_id = s_current_batch_packet_id;
        wr_buf += sizeof(struct NetDeviceIndexPacketResponse);
        *(uint16_t*)wr_buf = cmd; //user command
        wr_buf += 2;
        
        const int section_data_len = sended_len + max_section_data_len <= len ? max_section_data_len : len - sended_len;
        const uint16_t packet_data_len = sizeof(struct NetDeviceIndexPacketResponse) + 2 + section_data_len;

        *(block_head) = 0;  //ack check flag        
        *((uint16_t*)(block_head + 1)) = packet_data_len; //packet length

        memcpy(wr_buf, data + sended_len, section_data_len);
        sended_len += section_data_len;

        sendto_quick(s_fd,
                block_body,
                packet_data_len,
                &s_client_addr
           );
        
        if (s_waiting_ack_num >= NET_DEVICE_UDP_ACK_WINDOW){
            if (!waiting_for_all_ack_complete()){
                ESP_LOGE(TAG, "ERROR: waiting for all ack failed.");
                return false;
            }

            s_current_batch_packet_id++;
            s_waiting_ack_num = 0;
            s_checked_ack_num = 0;
        }
    }

    return true;
}

bool send_command_to_client_with_ack(unsigned short cmd)
{
    if (!s_has_client || !s_sended_packets_buffer){
        return false;
    }

    if (s_is_waiting_ack){
        ESP_LOGE(TAG, "ERROR: the socket is waiting for ack, can't to send data.");
        return false;        
    }

    if (s_waiting_ack_num >= NET_DEVICE_UDP_ACK_WINDOW){
        s_current_batch_packet_id++;
        s_waiting_ack_num = 0;
        s_checked_ack_num = 0;
    }

    char *block_head = s_sended_packets_buffer + (s_waiting_ack_num * PACKET_BLOCK_BUFFER_SIZE);
    char *block_body = block_head + PACKET_BLOCK_INFO_SIZE;
    char *wr_buf = block_body;
    struct NetDeviceIndexPacketResponse *inf = (struct NetDeviceIndexPacketResponse*)wr_buf;
    inf->cmd = NET_DEVICE_CMD_INDEX_PACKET;
    inf->section_index = s_waiting_ack_num++;
    inf->batch_id = s_current_batch_packet_id;
    wr_buf += sizeof(struct NetDeviceIndexPacketResponse);
    *(uint16_t*)wr_buf = cmd; //user command
    wr_buf += 2;

    const uint16_t packet_data_len = sizeof(struct NetDeviceIndexPacketResponse) + 2;
    *(block_head) = 0;  //ack check flag        
    *((uint16_t*)(block_head + 1)) = packet_data_len; //packet length

    sendto(s_fd,
                block_body,
                packet_data_len,
                0,
                (struct sockaddr *)&s_client_addr,
                sizeof(struct sockaddr_storage)
           );
    
    if (s_waiting_ack_num >= NET_DEVICE_UDP_ACK_WINDOW){
        if (!waiting_for_all_ack_complete()){
            return false;
        }

        s_current_batch_packet_id++;
        s_waiting_ack_num = 0;
        s_checked_ack_num = 0;
    }

    return true;
}

void redo_send_loss_packets()
{
    for (int i=0; i<s_waiting_ack_num; i++){
        char *block_head = s_sended_packets_buffer + (i * PACKET_BLOCK_BUFFER_SIZE);

        if (*block_head == 0){
            const uint16_t packet_data_len = *(uint16_t*)(block_head + 1);

            sendto_quick(s_fd,
                block_head + PACKET_BLOCK_INFO_SIZE,
                packet_data_len,
                &s_client_addr
            );
        }
    }
}

bool waiting_for_all_ack_complete()
{
    if (!s_has_client){
        ESP_LOGE(TAG, "ERROR: the clinet is offline, unable to waiting for acks.");
        return false;
    }

    s_is_waiting_ack = true;
    int resend_num = 0; 

    s_ack_event_handle = xTaskGetCurrentTaskHandle();

    while (s_waiting_ack_num != s_checked_ack_num)
    {   
        ulTaskNotifyValueClear(NULL, 0xFFFFFFFF);
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(3000));

        if (!s_has_client || s_is_stop_service){
            s_is_waiting_ack = false;
            return false;
        }

        if (s_waiting_ack_num != s_checked_ack_num){
            if (resend_num >= 3){
                ESP_LOGE(TAG, "ERROR: resend packet 3 times, but not received ack.");
                s_is_waiting_ack = false;
                return false;   
            }

            redo_send_loss_packets();
            resend_num++; 
        }
    }

    s_is_waiting_ack = false;
    return true;
}

void handle_ack_packet(int fd, char *data, int len)
{
    if (len < sizeof(struct NetDevicePacketAck)){
        ESP_LOGE(TAG, "ERROR: the ack packet is invalid.");
        return;
    }
    
    const struct NetDevicePacketAck *pak = (struct NetDevicePacketAck*)data;
    if (pak->batch_id < s_current_batch_packet_id){
        ESP_LOGE(TAG, "ERROR: the ack packet is delayed.");
        return;
    }

    const ack_bits_t ack_bits = *(ack_bits_t*)pak->received_sections;

    for (int i=0; i<s_waiting_ack_num; i++){
        char *block_head = s_sended_packets_buffer + (i * PACKET_BLOCK_BUFFER_SIZE);
        if (*block_head == 0 && TEST_BIT(ack_bits, i)){
            *block_head = 1;
            s_checked_ack_num++;
        }
    }
}

void handle_udp_socket_error(int fd)
{
    if (fd >= 0) {
        close(fd);
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
}

bool handle_udp_login(int fd, const char *data, int len,
                    const struct sockaddr_storage *source_addr)
{
    struct ClientLoginResponse res = {0};
    res.cmd = NET_DEVICE_CMD_LOGIN;
    res.error = CLIENT_LOGIN_SUCCESS;

    if (len < sizeof(struct ClientLoginRequest)){
        ESP_LOGE(TAG, "ERROR: the login packet is invalid.");
        return false;
    }

    const struct ClientLoginRequest *pk = (struct ClientLoginRequest*)data;
    if (pk->key != CLIENT_LOGIN_KEY){
        ESP_LOGE(TAG, "ERROR: the login packet is invalid, the key is error.");
        return false;
    }

    const uint32_t source_ip = source_addr->ss_family == AF_INET
        ? ((const struct sockaddr_in *)source_addr)->sin_addr.s_addr : 0;
    const bool protected = is_reconnect_protected();

    const bool same_client_ip = source_addr->ss_family == AF_INET
        && s_has_last_client_ip
        && source_ip == s_last_client_ip;
    const uint32_t previous_token = s_ota_reconnect_token != 0
        ? s_ota_reconnect_token : s_session_token;

    // The previous IP may start a new session even while a reconnect is reserved.
    if (!same_client_ip){
        if (s_has_client){
            if (pk->token == 0
                || pk->token != s_session_token){
                res.error = CLIENT_LOGIN_ERROR_ONE_ONLINE;
            }
        } else if (protected && s_ota_reconnect_token != 0){
            if (pk->token != s_ota_reconnect_token){
                res.error = CLIENT_LOGIN_ERROR_WAITING_RECONNECT;
            }
        } else if (protected && s_session_token != 0){
            if (pk->token == 0){
                res.error = CLIENT_LOGIN_ERROR_WAITING_RECONNECT;
            } else if (pk->token != s_session_token){
                res.error = CLIENT_LOGIN_ERROR_TOKEN_INVALID;
            }
        } else if (protected && s_has_last_client_ip){
            res.error = CLIENT_LOGIN_ERROR_WAITING_RECONNECT;
        } else if (pk->token != 0){
            res.error = CLIENT_LOGIN_ERROR_TOKEN_INVALID;
        }
    }

    if (res.error == CLIENT_LOGIN_SUCCESS){
        s_has_client = true;
        s_client_addr = *source_addr;

        if (pk->token != 0 && pk->token == previous_token){
            s_session_token = previous_token;
        } else{
            // A new session must invalidate delayed packets from the old tab.
            do{
                s_session_token = esp_random();
            } while (s_session_token == 0
                || s_session_token == previous_token);
        }

        s_ota_reconnect_token = 0;
        s_reconnect_deadline_us = 0;
        save_last_client_ip(source_ip);
        res.token = s_session_token;
    }
    else if (protected) {
        const int64_t remaining_us = s_reconnect_deadline_us - esp_timer_get_time();
        if (remaining_us > 0) {
            res.reconnect_remaining_seconds = (uint16_t)((remaining_us + 999999) / 1000000);
        }
    }

    sendto(fd,
           (char*)&res,
           sizeof(res),
           0,
           (struct sockaddr *)source_addr,
           sizeof(struct sockaddr_storage));

    return (res.error == CLIENT_LOGIN_SUCCESS);
}

void handle_udp_logout(int fd, const char *data, int len)
{
    if (!s_has_client){
        ESP_LOGE(TAG, "ERROR: Have no online client now, can't to do logout.");
        return;
    }

    s_has_client = false;
    s_session_token = 0;
    s_reconnect_deadline_us = 0;
    clear_last_client_ip();
    firmware_update_reset();
    ESP_LOGI(TAG, "the client logout.");
}

bool alloc_packets_buffer()
{
    size_t psram_size = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    if (psram_size == 0) {
        ESP_LOGE(TAG, "ERROR: PSRAM not detected.");
        return false;
    }
    ESP_LOGI(TAG, "PSRAM detected, total size: %zu bytes (%zu MB)",
             psram_size, psram_size / (1024 * 1024));

    s_sended_packets_buffer = (char*)heap_caps_malloc(
                                                    PACKET_BLOCK_BUFFER_SIZE * NET_DEVICE_UDP_ACK_WINDOW, 
                                                    MALLOC_CAP_SPIRAM
                                                );
    if (s_sended_packets_buffer == NULL){
        ESP_LOGE(TAG, "ERROR: failed to malloc for sending packets.");
        return false;
    }

    s_received_packets_buffer = (char*)heap_caps_malloc(
                                                    REV_PACKET_BLOCK_SIZE * MAX_REV_BUFFER_COUNT, 
                                                    MALLOC_CAP_SPIRAM
                                                );

    if (s_received_packets_buffer == NULL){
        ESP_LOGE(TAG, "ERROR: failed to malloc for receving packets.");
        return false;
    }

    return true;
}

void udp_server_task(void *pvParameters)
{
    s_is_server_task_running = true;
    char rev_buffer[MAX_UDP_PACKET_SZIZE];
    
    while (!s_is_stop_service)
    {
        s_fd = 0;
        if (s_has_client && s_session_token != 0) {
            s_reconnect_deadline_us = esp_timer_get_time() +
                (int64_t)NORMAL_RECONNECT_SECONDS * 1000000;
        }
        s_has_client = false;

        int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
        if (fd < 0){
            ESP_LOGE(TAG, "ERROR: Failed to create udp socket, errno: %d", errno);
            handle_udp_socket_error(-1);
            continue;
        }

        int reused_port = 1;
        if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reused_port, sizeof(reused_port)) < 0) {
            ESP_LOGE(TAG, "setsockopt SO_REUSEADDR failed: %d", errno);
            handle_udp_socket_error(fd);
            continue;
        }

        struct sockaddr_in bind_addr;
        memset(&bind_addr, 0, sizeof(bind_addr));
        bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
        bind_addr.sin_family = AF_INET;
        bind_addr.sin_port = htons(UDP_SERVICE_PORT);
       
        int err = bind(fd, (struct sockaddr *)&bind_addr, sizeof(bind_addr));
        if (err < 0){
            ESP_LOGE(TAG, "Failed to bind the udp server port, errno: %d", errno);
            handle_udp_socket_error(fd);
            continue;
        }

        struct sockaddr_storage source_addr;
        socklen_t socklen = sizeof(source_addr);
        s_fd = fd;

        ESP_LOGI(TAG, "the udp socket ready to receive data.");

        while (!s_is_stop_service)
        {            
            int len = recvfrom(fd, rev_buffer, sizeof(rev_buffer),
                                            0, (struct sockaddr*)&source_addr, &socklen);
            
            if (len < 0){ 
                if (errno == EINTR || errno == EAGAIN){
                    continue;
                }
                else {
                    ESP_LOGE(TAG, "ERROR: socket received error");
                    break;
                }
            }
            else if (len < 2){
                ESP_LOGE(TAG, "ERROR: received a small packet.");
                continue;
            }
  
            const uint16_t cmd = *(uint16_t* )rev_buffer;
            if (cmd != NET_DEVICE_CMD_LOGIN) {
                if (len < (int)(sizeof(uint16_t) + sizeof(uint32_t))) {
                    ESP_LOGE(TAG, "session packet is too short, cmd:%d", cmd);
                    continue;
                }
                uint32_t packet_token = 0;
                memcpy(&packet_token, rev_buffer + sizeof(uint16_t), sizeof(packet_token));
                if (!s_has_client || packet_token == 0 || packet_token != s_session_token) {
                    ESP_LOGE(TAG, "invalid session token, cmd:%d", cmd);
                    continue;
                }
                memmove(rev_buffer + sizeof(uint16_t),
                        rev_buffer + sizeof(uint16_t) + sizeof(uint32_t),
                        len - (int)(sizeof(uint16_t) + sizeof(uint32_t)));
                len -= sizeof(uint32_t);
            }
            if (cmd != NET_DEVICE_CMD_HEARTBEAT && cmd != NET_DEVICE_CMD_ACK &&
                cmd != NET_DEVICE_FIRMWARE_UPLOAD_PACKET){
                ESP_LOGI(TAG, "received command:%d", cmd);
            }
           
            switch (cmd)
            {
            case NET_DEVICE_CMD_LOGIN:{
                    ESP_LOGI(TAG, "command: NET_DEVICE_CMD_LOGIN");
                    if (handle_udp_login(fd, rev_buffer, len, &source_addr)){
                        ESP_LOGI(TAG, "login success.");
                        s_active_updated_id++;
                        reset_server_status();
                        post_app_event(EVENT_PC_CONNECT);
                    }
                }
                break;
            case NET_DEVICE_CMD_LOGOUT:{
                    ESP_LOGI(TAG, "command: NET_DEVICE_CMD_LOGOUT");
                    s_client_addr = source_addr;
                    handle_udp_logout(fd, rev_buffer, len);
                    close_all_task_signal();
                    post_app_event(EVENT_PC_DECONNECT);
                }
                break;   
            case NET_DEVICE_CMD_ACK:{
                    s_client_addr = source_addr;
                    s_active_updated_id++;
                    handle_ack_packet(fd, rev_buffer, len);

                    if (s_ack_event_handle != NULL){
                        xTaskNotifyGive(s_ack_event_handle);
                    }
                }
                break;
            case NET_DEVICE_CMD_HEARTBEAT:{
                    s_client_addr = source_addr;
                    s_active_updated_id++;

                    uint16_t res_cmd = NET_DEVICE_CMD_HEARTBEAT_ANSWER;

                    sendto(fd,
                            (char*)&res_cmd,
                            sizeof(res_cmd),
                            0,
                            (struct sockaddr *)&source_addr,
                            sizeof(struct sockaddr_storage));
                }
                break;
            case NET_DEVICE_FIRMWARE_UPLOAD_REQUEST:
            case NET_DEVICE_FIRMWARE_UPLOAD_PACKET:
            case NET_DEVICE_FIRMWARE_UPLOAD_QUERY:{
                    s_client_addr = source_addr;
                    s_active_updated_id++;
                    if (cmd == NET_DEVICE_FIRMWARE_UPLOAD_REQUEST){
                        firmware_update_handle_request(rev_buffer, len);
                    }
                    else if (cmd == NET_DEVICE_FIRMWARE_UPLOAD_PACKET){
                        firmware_update_handle_packet(rev_buffer, len);
                    }
                    else{
                        firmware_update_handle_query(rev_buffer, len);
                    }
                }
                break;
            default:{
                    s_client_addr = source_addr;
                    s_active_updated_id++;

                    int cur_write_index = s_writed_packet_index + 1;
                    if (cur_write_index >= MAX_REV_BUFFER_COUNT){
                        cur_write_index = 0;
                    }

                    if (cur_write_index == s_readed_packet_index){
                        ESP_LOGE(TAG, "there's no buffer to write the packet, cmd:%d, len:%d", cmd, len);
                        continue; 
                    }

                    char *block = s_received_packets_buffer + cur_write_index * REV_PACKET_BLOCK_SIZE;
                    *(uint16_t*)block = cmd;
                    *(uint16_t*)(block + 2) = len;
                    memcpy(block + 4, rev_buffer, len);
                    s_writed_packet_index = cur_write_index;

                    ESP_LOGI(TAG, "append new packet to task, cmd:%d", cmd);

                    if (s_packet_sem_handle != NULL){ 
                        xSemaphoreGive(s_packet_sem_handle);
                    }
                    else{
                        ESP_LOGE(TAG, "ERROR: no task signal.");
                    }
                }
                break;
            }
        }

        ESP_LOGI(TAG, "colse the socket, the udp service continue...");

        if (!s_is_stop_service){
            shutdown(fd, 0);
            close(fd);
            s_fd = 0;
        }        

        ESP_LOGI(TAG, "the udp socket stopped.");
    }

    s_is_server_task_running = false;
    vTaskDelete(NULL);
}

void client_packet_reading_task(void *arg)
{
    if (s_packet_sem_handle != NULL){
        vSemaphoreDelete(s_packet_sem_handle);
        s_packet_sem_handle = NULL;
    }
    s_packet_sem_handle = xSemaphoreCreateBinary();

    s_is_read_task_running = true;

    while (!s_is_stop_service)
    {
        xSemaphoreTake(s_packet_sem_handle, portMAX_DELAY);

        if (s_is_stop_service){
                break;
        }

        ESP_LOGI(TAG, "packet reading task awaken.");

        while (s_readed_packet_index != s_writed_packet_index)
        {
            s_readed_packet_index++;
            if (s_readed_packet_index >= MAX_REV_BUFFER_COUNT){
                s_readed_packet_index = 0;
            }

            const char *block = s_received_packets_buffer + s_readed_packet_index * REV_PACKET_BLOCK_SIZE;
            const uint16_t cmd = *(uint16_t*)block;
            const uint16_t len = *(uint16_t*)(block + 2);

            ESP_LOGI(TAG, "process command in task start, cmd: %d", cmd);
            udp_packet_dispatch(cmd, block + 4, len);
            ESP_LOGI(TAG, "process command in task end, cmd:%d", cmd);
        }    
    }

    s_is_read_task_running = false;
    vTaskDelete(NULL);
}

void close_all_task_signal()
{
    if (s_ack_event_handle != NULL){
        xTaskNotifyGive(s_ack_event_handle);
    }
    
    if (s_packet_sem_handle != NULL){ 
        xSemaphoreGive(s_packet_sem_handle);
    }
}

void client_active_checking_task(void *pvParameters)
{ 
    s_is_check_task_running = true;

    while (!s_is_stop_service)
    {   
        uint64_t active_checked_id = s_active_updated_id;
        int ck_times = 0;

        while (s_has_client && !s_is_stop_service)
        {
            vTaskDelay(pdMS_TO_TICKS(1000));

            if (active_checked_id != s_active_updated_id){
                active_checked_id = s_active_updated_id;
                ck_times = 0;
            }
            else{
                ck_times++;

                if (ck_times >= 5){
                    s_has_client = false;
                    s_reconnect_deadline_us = esp_timer_get_time() +
                        (int64_t)NORMAL_RECONNECT_SECONDS * 1000000;
                    ESP_LOGE(TAG, "ERROR: The client is offline.");
                    close_all_task_signal();
                    post_app_event(EVENT_PC_DECONNECT);
                }
            }
        } 

        if (!s_is_stop_service){
            is_reconnect_protected();
            vTaskDelay(pdMS_TO_TICKS(2 * 1000));
        }        
    }

    s_is_check_task_running = false;
    vTaskDelete(NULL);
}

void app_udp_server_stop()
{
    ESP_LOGI(TAG, "Service stop process begin.");
    s_is_stop_service = true;
    if (s_has_client) {
        s_has_client = false;
        if (s_session_token != 0 && s_ota_reconnect_token == 0) {
            s_reconnect_deadline_us = esp_timer_get_time() +
                (int64_t)NORMAL_RECONNECT_SECONDS * 1000000;
        }
        post_app_event(EVENT_PC_DECONNECT);
    }
    close_all_task_signal();

    if (s_packet_sem_handle != NULL){ 
        xSemaphoreGive(s_packet_sem_handle);
    }

    if (s_fd  > 0){
        shutdown(s_fd, SHUT_RDWR);
        close(s_fd);
        s_fd = 0;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    while (s_is_read_task_running || s_is_check_task_running || s_is_server_task_running)
    {
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    ESP_LOGI(TAG, "Service stop process end.");
}

bool is_pc_connected()
{
    return s_has_client;
}

void udp_service_starting_task(void *pvParameters)
{
    s_is_starting_service = true;

    app_udp_server_stop();

    if (!s_is_alloced_buffer && !alloc_packets_buffer()){
        vTaskDelete(NULL);
        return;
    }
    s_is_alloced_buffer = true;

    s_is_stop_service = false;

    if (!s_reconnect_state_loaded) {
        load_reconnect_state();
        s_reconnect_state_loaded = true;
    }

    reset_server_status();
    xTaskCreate(udp_server_task, "udp_server", 8192, NULL, 6, NULL);
    xTaskCreate(client_packet_reading_task, "read_task", 8192, NULL, 8, NULL);
    xTaskCreate(client_active_checking_task, "active_check", 8192, NULL, 5, NULL);

    ESP_LOGI(TAG, "udp server start.");
    ESP_LOGI(TAG, "udp window:%d", NET_DEVICE_UDP_ACK_WINDOW);
    s_is_starting_service = false;

    vTaskDelete(NULL);
}

void app_udp_server_start()
{
    ESP_LOGI(TAG, "to run udp service.");

    if (s_is_starting_service){
        ESP_LOGE(TAG, "EROR: the service is starting now.");
        return;
    }
    s_is_starting_service = true;
    xTaskCreate(udp_service_starting_task, "udp_server_start", 8192, NULL, 5, NULL);
}
