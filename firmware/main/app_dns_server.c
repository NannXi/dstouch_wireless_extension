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

#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include <stdint.h>
#include "esp_log.h"
#include "esp_netif.h"

#define TAG "DNS_server"

typedef struct __attribute__((packed)) {
    uint16_t id;
    uint16_t flags;
    uint16_t qdcount;
    uint16_t ancount;
    uint16_t nscount;
    uint16_t arcount;
} dns_hdr_t;

static bool g_dns_active = false;
static int g_dns_fd = 0; 

static void dns_server_task(void *pv)
{
    esp_netif_t *ap_netif = (esp_netif_t*)pv;
    esp_netif_ip_info_t ap_ip;
    esp_netif_get_ip_info(ap_netif, &ap_ip);

    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
        ESP_LOGE(TAG, "DNS socket failed");
        g_dns_active = false;
        vTaskDelete(NULL);
        return;  
    }
    g_dns_fd = fd;

    struct sockaddr_in saddr = {0};
    saddr.sin_family = AF_INET;
    saddr.sin_addr.s_addr = htonl(INADDR_ANY);
    saddr.sin_port = htons(53);
    if (bind(fd, (struct sockaddr*)&saddr, sizeof(saddr)) < 0) {
        ESP_LOGE(TAG, "DNS bind 53 failed");
        close(fd);
        g_dns_active = false;
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "DNS running: all domain → " IPSTR, IP2STR(&ap_ip.ip));
    g_dns_active = true;

    uint8_t rx_buf[512], tx_buf[512];
    struct sockaddr_in client;
    socklen_t client_len = sizeof(client);

    while (g_dns_active) {
        int len = recvfrom(fd, rx_buf, sizeof(rx_buf), 0,
                          (struct sockaddr*)&client, &client_len);
        if (len <= 0) {
            if (!g_dns_active) break;
            continue;
        }

        dns_hdr_t *hdr = (dns_hdr_t*)rx_buf;
        if ((ntohs(hdr->flags) & 0x8000) != 0) continue;

        memcpy(tx_buf, rx_buf, len);
        dns_hdr_t *tx_hdr = (dns_hdr_t*)tx_buf;

        tx_hdr->flags = htons(0x8180);
        tx_hdr->ancount = htons(1);
        tx_hdr->qdcount = hdr->qdcount;  
        tx_hdr->nscount = 0;
        tx_hdr->arcount = 0;
        uint8_t *p = tx_buf + sizeof(dns_hdr_t);
        while (*p != 0) {
            p += (*p) + 1;   
        }
        p++;                  

        p += 4;

        *p++ = 0xC0; *p++ = 0x0C;      
        *p++ = 0x00; *p++ = 0x01;      
        *p++ = 0x00; *p++ = 0x01;      
        *p++ = 0x00; *p++ = 0x00;      
        *p++ = 0x00; *p++ = 0x1E;
        *p++ = 0x00; *p++ = 0x04;     

        uint32_t ip = ap_ip.ip.addr;
        *p++ = (ip >> 24) & 0xFF;
        *p++ = (ip >> 16) & 0xFF;
        *p++ = (ip >> 8) & 0xFF;
        *p++ = ip & 0xFF;

        sendto(fd, tx_buf, p - tx_buf, 0,
              (struct sockaddr*)&client, client_len);
    }

    if (g_dns_fd > 0) {
        close(g_dns_fd);
        g_dns_fd = 0;
    }
    g_dns_active = false;
    vTaskDelete(NULL);
    ESP_LOGI(TAG, "DNS server task stopped.");
}

void dns_server_stop()
{
    if (g_dns_active) {
        g_dns_active = false;
        int fd = g_dns_fd;
        g_dns_fd = 0;
        if (fd > 0) {
            shutdown(fd, 0);  
            close(fd);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
        ESP_LOGI(TAG, "DNS server stopped");
    }
}

void dns_server_start(void *ap_netif)
{
    dns_server_stop();
    xTaskCreate(dns_server_task, "dns_task", 8192, ap_netif, 5, NULL);
}
