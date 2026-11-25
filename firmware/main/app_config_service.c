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
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "include/app_internal.h"
#include "esp_mac.h"
#include "lwip/ip4_addr.h"

#define TAG             "WIFI_config"
#define AP_SSID_BASE    "DSTouch-"
#define AP_PASSWORD     ""

static httpd_handle_t g_http_server = NULL;

static esp_err_t root_get_handler(httpd_req_t *req) 
{
   const char *html = 
    "<!DOCTYPE html><html><head>"
    "<meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<style>body{font-size:16px;max-width:500px;margin:0 auto;}</style>"
    "<title>WiFi config</title></head>"
    "<body style='padding-left:50px'>"
    "<h3>DSTouch wifi config</h3>"
    "<form method='POST' action='/wifi'>"
    "WiFi name:<br><input type='text' name='ssid'><br><br>"
    "WiFi password:<br><input type='password' name='pass'><br><br>"
    "<input type='submit' value='Save'>"
    "</form></body></html>";
    
    httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static void url_decode(char *dst, const char *src) {
    int len = strlen(src);
    int i, j = 0;
    for (i = 0; i < len; i++, j++) {
        if (src[i] == '%' && i + 2 < len) {
            // 处理 %XX 格式
            char hex[3] = {src[i+1], src[i+2], '\0'};
            dst[j] = strtol(hex, NULL, 16);
            i += 2;
        } else if (src[i] == '+') {
            // 表单空格会变成 +，解码为空格
            dst[j] = ' ';
        } else {
            dst[j] = src[i];
        }
    }
    dst[j] = '\0';
}

static esp_err_t wifi_post_handler(httpd_req_t *req) 
{
    char buf[100];
    int ret = httpd_req_recv(req, buf, sizeof(buf)-1);
    if (ret <= 0) return ESP_FAIL;
    buf[ret] = '\0';
    
    char decoded_buf[256];
    url_decode(decoded_buf, buf);

    char target_ssid[30] = {0}; 
    char target_pass[30] = {0};
    //sscanf(buf, "ssid=%[^&]&pass=%s", target_ssid, target_pass);
    sscanf(decoded_buf, "ssid=%29[^&]&pass=%29[^\r\n]", target_ssid, target_pass);  
    ESP_LOGI(TAG, "got config: ssid=%s", target_ssid);

    struct ServerConfig *server_cfg = get_server_config_object();
    strcpy(server_cfg->ssid,  target_ssid);
    strcpy(server_cfg->pwd, target_pass);
    save_server_config();
 
    /* 用户提交了新的WiFi配置，清除旧的信道缓存，避免用旧信道连新路由器 */
    app_wifi_clear_cache();

    httpd_resp_send(req, "config success.", HTTPD_RESP_USE_STRLEN);
    app_wifi_service_start();

    return ESP_OK;
}

static void start_http_server() 
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    httpd_uri_t root = {
        .uri       = "/",
        .method    = HTTP_GET,
        .handler   = root_get_handler,
        .user_ctx  = NULL
    };

    httpd_uri_t wifi_post = {
        .uri       = "/wifi",
        .method    = HTTP_POST,
        .handler   = wifi_post_handler,
        .user_ctx  = NULL
    };

    if (httpd_start(&g_http_server, &config) == ESP_OK) {
        httpd_register_uri_handler(g_http_server, &root);
        httpd_register_uri_handler(g_http_server, &wifi_post);
        ESP_LOGI(TAG, "wifi config service started.");
    }
}

void get_ap_ssid_suffix(char *suffix, int len)
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(suffix, len, "%02X%02X%02X", mac[3], mac[4], mac[5]);
}

void wifi_init_softap() 
{  
    esp_wifi_disconnect();
    app_wifi_stop();   
    
#ifndef DEVICE_C5
    vTaskDelay(pdMS_TO_TICKS(300));
#endif

esp_netif_t *new_ap_netif = NULL;

#ifdef DEVICE_C5
    ESP_LOGI(TAG, "destroy the current netcard.");
    esp_netif_t *sta_netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (sta_netif) {
        esp_netif_destroy(sta_netif);
    }
    esp_netif_t *ap_netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (ap_netif) {
        esp_netif_destroy(ap_netif);
    }
#else
    new_ap_netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
#endif

    if (new_ap_netif == NULL){
        new_ap_netif = esp_netif_create_default_wifi_ap();
    }

    esp_netif_dhcps_stop(new_ap_netif);

    esp_netif_ip_info_t ap_ip_info = {0};
    IP4_ADDR(&ap_ip_info.ip, 192, 168, 1, 1);
    IP4_ADDR(&ap_ip_info.gw, 192, 168, 1, 1);
    IP4_ADDR(&ap_ip_info.netmask, 255, 255, 255, 0);
    esp_netif_set_ip_info(new_ap_netif, &ap_ip_info);

    esp_netif_dns_info_t dns_info = {0};
    dns_info.ip.type = ESP_IPADDR_TYPE_V4;
    dns_info.ip.u_addr.ip4.addr = ap_ip_info.ip.addr;
    esp_netif_set_dns_info(new_ap_netif, ESP_NETIF_DNS_MAIN, &dns_info);

    esp_netif_dhcps_start(new_ap_netif);
    esp_wifi_set_mode(WIFI_MODE_AP);
    
    char ssid_name[25];
    strcpy(ssid_name, AP_SSID_BASE);
    int base_len = strlen(AP_SSID_BASE);
    get_ap_ssid_suffix(ssid_name + base_len, sizeof(ssid_name) - base_len);

    wifi_config_t ap_config = {0}; 
    strcpy((char*)ap_config.ap.ssid, ssid_name);
    ap_config.ap.ssid_len = strlen(ssid_name);
    strcpy((char*)ap_config.ap.password, AP_PASSWORD);
    ap_config.ap.max_connection = 4;
    ap_config.ap.authmode = WIFI_AUTH_OPEN;   
    esp_wifi_set_config(WIFI_IF_AP, &ap_config);

    int ret = app_wifi_start();
    if (ret != 0) {
        ESP_LOGE(TAG, "wifi start failed: %s", esp_err_to_name(ret));
        return;
    }

    ESP_LOGI(TAG, "ap is opend: SSID=%s, pwd=%s", ssid_name, AP_PASSWORD);
}

void app_config_service_stop()
{
    if (g_http_server != NULL) {
        httpd_stop(g_http_server);
        g_http_server = NULL;
    }
    app_wifi_stop();  
}

void app_config_starting_task(void *pvParameters)
{ 
    app_wifi_service_stop();
    app_config_service_stop();
    wifi_init_softap();
    vTaskDelay(pdMS_TO_TICKS(1000));
    start_http_server();

    vTaskDelete(NULL);
}

void app_config_service_start()
{
    ESP_LOGI(TAG, "to run config service.");
    xTaskCreate(app_config_starting_task, "config_service_start", 8192, NULL, 5, NULL);
}