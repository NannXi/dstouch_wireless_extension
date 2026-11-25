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
#include "sdkconfig.h"
#include "esp_timer.h"
#include "esp_mac.h"
#include "esp_heap_caps.h"

#include "lwip/err.h"
#include "lwip/sys.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "lwip/netif.h"
#include <lwip/netdb.h> 
#include "include/app_netpacket.h"
#include "include/app_internal.h"
#include "include/app_version.h"


#define UDP_DISOCVER_PORT        63333 
#define TAG         "UDP_discover"


static bool s_is_stop_service = false;
static int s_fd = 0;

void handle_discover_error(int fd)
{
    if (fd >= 0) {
        close(fd);
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
}

void handle_udp_discover(int fd, const char *data, int len,
                                const struct sockaddr_storage *source_addr)
{

    if (len < sizeof(struct DeviceDiscoverQuery)){
        ESP_LOGI(TAG, "The packet of discover command is invalid.");
        return;
    }
   
    esp_netif_ip_info_t ip_info;
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!netif || esp_netif_get_ip_info(netif, &ip_info) != ESP_OK) {
        ESP_LOGE(TAG, "Discover: get IP failed");
    }

    uint8_t mac[6];
    char device_id[13];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(device_id, sizeof(device_id), "%02X%02X%02X%02X%02X%02X", 
                                            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    const struct DeviceStateInfo *st = get_device_state_object();
    
    struct DeviceDiscoverResponse res = {0};
    res.cmd = NET_DEVICE_CMD_DISCOVER;
    snprintf(res.id, sizeof(res.id), "%s", device_id);
    snprintf(res.name, sizeof(res.name), "%s", st->profile->name);
    snprintf(res.pid, sizeof(res.pid), "%s", st->profile->pid);
    snprintf(res.ip, sizeof(res.ip), "%s", ip4addr_ntoa((const ip4_addr_t*)&ip_info.ip));
    snprintf(res.firmware_version, sizeof(res.firmware_version), "%s", DSTOUCH_FIRMWARE_VERSION);
    snprintf(res.compatible_firmware_versions,
             sizeof(res.compatible_firmware_versions), "%s",
             DSTOUCH_COMPATIBLE_FIRMWARE_VERSIONS);
    res.connection_state = get_net_connection_state();
    res.reconnect_remaining_seconds = get_net_reconnect_remaining_seconds();
 
    sendto(fd,
           (char*)&res,
           sizeof(res),
           0,
           (struct sockaddr *)source_addr,
           sizeof(struct sockaddr_storage));

    char ip_str[25]={0};
    int port =0;
    const struct sockaddr_in *addr = (const struct sockaddr_in *)source_addr;
    inet_ntop(AF_INET, &addr->sin_addr, ip_str, sizeof(ip_str));
    port = ntohs(addr->sin_port);

    ESP_LOGI(TAG, "sended a discovery response, ip:%s, port:%d", ip_str, port);
}

void udp_discover_task(void *pvParameters)
{
    s_is_stop_service = false;

    char rev_buffer[128];
    
    while (!s_is_stop_service)
    {
        s_fd = 0;
        
        int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
        if (fd < 0){
            ESP_LOGE(TAG, "ERROR: Failed to create udp socket, errno: %d", errno);
            handle_discover_error(-1);
            continue;
        }
        
        struct sockaddr_in bind_addr;
        memset(&bind_addr, 0, sizeof(bind_addr));
        bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
        bind_addr.sin_family = AF_INET;
        bind_addr.sin_port = htons(UDP_DISOCVER_PORT);
       
        int err = bind(fd, (struct sockaddr *)&bind_addr, sizeof(bind_addr));
        if (err < 0){
            ESP_LOGE(TAG, "Failed to bind the udp server port, errno: %d", errno);
            handle_discover_error(fd);
            continue;
        }

        s_fd = fd;

        struct sockaddr_storage source_addr;
        socklen_t socklen = sizeof(source_addr);

        ESP_LOGI(TAG, "the discover socket ready to receive data.");

        while (!s_is_stop_service)
        {            
            const int len = recvfrom(fd, rev_buffer, sizeof(rev_buffer), 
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
            if (cmd == NET_DEVICE_CMD_DISCOVER){
                if (get_net_connection_state() == NET_DEVICE_CONNECTION_ONLINE) {
                    ESP_LOGI(TAG, "The PC has connected to this device. Cancel the discovery request.");
                }
                else {
                    handle_udp_discover(fd, rev_buffer, len, &source_addr);
                }
            }
            else{
                ESP_LOGE(TAG, "received an invalid cmd:%d", cmd); 
            }
        }

        ESP_LOGI(TAG, "colse the socket, the udp discover continue...");

        if (!s_is_stop_service){
            shutdown(fd, 0);
            close(fd);
            s_fd = 0;
        }        
    }

    vTaskDelete(NULL);
}

void app_udp_discover_stop()
{
    s_is_stop_service = true;

    if (s_fd > 0){
        shutdown(s_fd, SHUT_RDWR);
        close(s_fd);
        s_fd = 0;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }  
}

void app_udp_discover_start()
{
    app_udp_discover_stop();
    ESP_LOGI(TAG, "to run discover service.");
    xTaskCreate(udp_discover_task, "discover_task", 8192, NULL, 5, NULL);
}
