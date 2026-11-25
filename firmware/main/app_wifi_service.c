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
#include "nvs.h"
#include "esp_netif.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include <stdbool.h>
#include "esp_err.h"
#include "esp_timer.h"
#include "include/app_event_define.h"
#include "include/app_internal.h"

#define WIFI_CONNECTED_BIT BIT0

#define TAG         "WIFI_service"

static EventGroupHandle_t s_wifi_event_group = NULL;
static int  s_connect_failed_times = 0;
static bool s_is_starting_service = false;
static bool s_is_stop_service = false;
static bool s_is_wifi_started = false;

#define WIFI_CACHE_FILE "wifi-cache"

static struct WifiCache {
    uint8_t bssid[6];
    uint8_t channel;
    uint8_t valid;
} s_wifi_cache = {0};

static bool s_cache_retry_done = false;
static int64_t s_connect_start_us = 0;

void disable_wifi_power_save();

static void load_wifi_cache()
{
    nvs_handle_t handle;

    if (nvs_open(WIFI_CACHE_FILE, NVS_READONLY, &handle) == ESP_OK){
        size_t len = 0;
        esp_err_t err = nvs_get_blob(handle, "cache", NULL, &len);

        if (err == ESP_OK){
            if (len != sizeof(s_wifi_cache)){
                ESP_LOGW(TAG, "saved wifi cache size differs, skip restore");
                nvs_close(handle);
                return;
            }

            struct WifiCache loaded_cache = {0};
            err = nvs_get_blob(handle, "cache", &loaded_cache, &len);

            if (err == ESP_OK
                && len == sizeof(loaded_cache)){
                s_wifi_cache = loaded_cache;

                if (s_wifi_cache.valid){
                    ESP_LOGI(TAG, "wifi cache loaded: channel %d", s_wifi_cache.channel);
                }
            }
        }

        nvs_close(handle);
    }
}

static void save_wifi_cache(const uint8_t *bssid, uint8_t channel)
{
    memcpy(s_wifi_cache.bssid, bssid, 6);
    s_wifi_cache.channel = channel;
    s_wifi_cache.valid = 1;

    nvs_handle_t handle;
    if (nvs_open(WIFI_CACHE_FILE, NVS_READWRITE, &handle) == ESP_OK) {
        nvs_set_blob(handle, "cache", &s_wifi_cache, sizeof(s_wifi_cache));
        nvs_commit(handle);
        nvs_close(handle);
        ESP_LOGI(TAG, "wifi cache saved: channel %d", channel);
    }
}

static void clear_wifi_cache()
{
    memset(&s_wifi_cache, 0, sizeof(s_wifi_cache));

    nvs_handle_t handle;
    if (nvs_open(WIFI_CACHE_FILE, NVS_READWRITE, &handle) == ESP_OK) {
        nvs_erase_key(handle, "cache");
        nvs_commit(handle);
        nvs_close(handle);
    }
}

void app_wifi_clear_cache()
{
    clear_wifi_cache();
    ESP_LOGI(TAG, "wifi cache cleared by external request");
}

void connect_to_wifi_ssid(const char *ssid, const char *pwd)
{
    if (ssid == NULL || pwd == NULL) {
        ESP_LOGE(TAG, "SSID or password is NULL");
        return;
    }

    ESP_LOGI(TAG, "try to connect wifi, ssid:%s", ssid);

    s_connect_failed_times = 0;
    s_cache_retry_done = false;

    esp_wifi_disconnect();    
    app_wifi_stop(); 
    esp_wifi_set_mode(WIFI_MODE_STA);
   
    wifi_config_t wifi_cfg = {0};
    strncpy((char*)wifi_cfg.sta.ssid, ssid, sizeof(wifi_cfg.sta.ssid)-1);
    strncpy((char*)wifi_cfg.sta.password, pwd, sizeof(wifi_cfg.sta.password)-1);
    wifi_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    wifi_cfg.sta.pmf_cfg.capable = false;
    wifi_cfg.sta.pmf_cfg.required = false;

    wifi_cfg.sta.scan_method = WIFI_FAST_SCAN;
    wifi_cfg.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;

    if (s_wifi_cache.valid) {
        wifi_cfg.sta.channel = s_wifi_cache.channel;
        ESP_LOGI(TAG, "using cached channel: %d", s_wifi_cache.channel);
    }

    esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg);

    int ret = app_wifi_start();
    if (ret != 0) {
        ESP_LOGE(TAG, "wifi start failed: %s", esp_err_to_name(ret));
        return;
    }

    disable_wifi_power_save();

#ifdef  CONFIG_IDF_TARGET_ESP32C5
    {
        wifi_protocols_t protocol = {0};
        protocol.ghz_2g = WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N;
        protocol.ghz_5g = WIFI_PROTOCOL_11A | WIFI_PROTOCOL_11N | WIFI_PROTOCOL_11AX;
        esp_wifi_set_protocols(ESP_IF_WIFI_STA, &protocol);
    }
#else
    esp_wifi_set_protocol(ESP_IF_WIFI_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N);
#endif

    s_connect_start_us = esp_timer_get_time();
    ESP_LOGI(TAG, "[TIMING] wifi connect start");

    esp_wifi_connect();
}

void disable_wifi_power_save() 
{     
    esp_err_t ret = esp_wifi_set_ps(WIFI_PS_NONE);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "WiFi power save disabled");
    } else {
        ESP_LOGE(TAG, "Failed to disable power save: %s", esp_err_to_name(ret));
    }

    wifi_country_t country = {0};
    ret = esp_wifi_get_country(&country);
    if (ret == ESP_OK) {
        country.max_tx_power = 20;
        ret = esp_wifi_set_country(&country);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "WiFi tx power set to 20dBm");
        }
    }
}

int app_wifi_start()
{
    esp_err_t ret = ESP_OK;
    if (!s_is_wifi_started){
        ret = esp_wifi_start();
        s_is_wifi_started = true;
    }
    return ret;
}

void app_wifi_stop()
{
    if (s_is_wifi_started){
        s_is_wifi_started = false;
        esp_wifi_stop();
    }
}

void print_current_bandwidth()
{
    #ifdef  CONFIG_IDF_TARGET_ESP32C5
        wifi_bandwidths_t bw;
        esp_wifi_get_bandwidths(ESP_IF_WIFI_STA, &bw);

        if (bw.ghz_2g == WIFI_BW_HT20) {
            ESP_LOGI(TAG, "-----------current bandwidth: 20MHz");
        } else if (bw.ghz_2g == WIFI_BW_HT40) {
            ESP_LOGI(TAG, "-----------current bandwidth: 40MHz");
        } else {
            ESP_LOGI(TAG, "-----------current bandwidth: unknown");
        }
#else
        wifi_bandwidth_t bw;
        esp_wifi_get_bandwidth(ESP_IF_WIFI_STA, &bw);
        
        if (bw == WIFI_BW_HT20) {
            ESP_LOGI(TAG, "-----------current bandwidth: 20MHz");
        } else if (bw == WIFI_BW_HT40) {
            ESP_LOGI(TAG, "-----------current bandwidth: 40MHz");
        } else {
            ESP_LOGI(TAG, "-----------current bandwidth: unknown");
        }
#endif
}

void wifi_event_handler(void* arg, esp_event_base_t event_base,
                          int32_t event_id, void* event_data)
{ 
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_CONNECTED) {
        s_connect_failed_times = 0;
        ESP_LOGI(TAG, "[TIMING] STA associated: %lld ms", (esp_timer_get_time() - s_connect_start_us) / 1000);
        ESP_LOGI(TAG, "WiFi connected, try to set 40MHz");

        wifi_ap_record_t ap_info;
        esp_err_t ret = esp_wifi_sta_get_ap_info(&ap_info);
        if (ret == ESP_OK) {
            save_wifi_cache(ap_info.bssid, ap_info.primary);

            if (ap_info.primary <= 14) {
                ESP_LOGI(TAG, "Connected to 2.4GHz band, channel: %d", ap_info.primary);

#ifdef  CONFIG_IDF_TARGET_ESP32C5
                wifi_bandwidths_t bw_cfg;
                bw_cfg.ghz_2g = WIFI_BW_HT40;
                bw_cfg.ghz_5g = WIFI_BW_HT20;

                ret = esp_wifi_set_bandwidths(ESP_IF_WIFI_STA, &bw_cfg);
#else
                ret = esp_wifi_set_bandwidth(ESP_IF_WIFI_STA, WIFI_BW_HT40);
#endif
                if (ret == ESP_OK) {
                    ESP_LOGI(TAG, "40MHz bandwidth set successfully");
                } else {
                    ESP_LOGE(TAG, "failed to set 40MHz (router may not support it)");
                }

                print_current_bandwidth();
            }
            else {
                ESP_LOGI(TAG, "Connected to 5GHz band, channel: %d", ap_info.primary);
                ESP_LOGI(TAG, "5GHz band only supports 20MHz, skip HT40 setting");
            }
        }
    }
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*)event_data;
        ESP_LOGI(TAG, "[TIMING] Got IP (total): %lld ms", (esp_timer_get_time() - s_connect_start_us) / 1000);
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);

        app_udp_server_start();
        app_udp_discover_start(); 
        post_app_event(EVENT_WIFI_CONNECT);
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *disc_event = (wifi_event_sta_disconnected_t *)event_data;

        if (s_is_stop_service) {
            ESP_LOGI(TAG, "WiFi disconnected by service stop (reason: %d)", disc_event->reason);
            return;
        }

        ESP_LOGE(TAG, "WiFi disconnected (reason: %d), reconnecting...", disc_event->reason);
        xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);        
        post_app_event(EVENT_WIFI_DECONNECT);

        s_connect_failed_times++;

        if (s_connect_failed_times < 3){
            if (disc_event->reason == WIFI_REASON_NO_AP_FOUND && s_wifi_cache.valid && !s_cache_retry_done) {
                s_cache_retry_done = true;
                clear_wifi_cache();

                wifi_config_t wifi_cfg = {0};
                struct ServerConfig *server_cfg = get_server_config_object();
                strncpy((char*)wifi_cfg.sta.ssid, server_cfg->ssid, sizeof(wifi_cfg.sta.ssid)-1);
                strncpy((char*)wifi_cfg.sta.password, server_cfg->pwd, sizeof(wifi_cfg.sta.password)-1);
                wifi_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
                wifi_cfg.sta.pmf_cfg.capable = false;
                wifi_cfg.sta.pmf_cfg.required = false;
                wifi_cfg.sta.scan_method = WIFI_FAST_SCAN;
                wifi_cfg.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
                esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg);
                ESP_LOGI(TAG, "AP not found on cached channel, retry with full fast scan");
            }

            if (disc_event->reason == WIFI_REASON_AUTH_EXPIRE) {
                ESP_LOGI(TAG, "AUTH_EXPIRE: restart WiFi for clean retry");
                app_wifi_stop();
                vTaskDelay(pdMS_TO_TICKS(200));
                app_wifi_start();
                disable_wifi_power_save();
            }

            esp_wifi_connect();
        }
        else{
            esp_event_handler_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler);
            esp_event_handler_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler); 
            ESP_LOGE(TAG, "WiFi reconnecting failed 3 times, will switch to ap mode, and run the http-server.");
            app_config_service_start();
        }        
    }
}

bool init_wifi_module()
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(ret));
        return false;
    }
 
    ret = esp_event_loop_create_default();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Event loop create failed: %s", esp_err_to_name(ret));
        return false;
    }

    esp_netif_init();
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    load_wifi_cache();

    return true;
}

void wifi_init_sta()
{
    if (s_wifi_event_group != NULL){
        vEventGroupDelete(s_wifi_event_group);
        s_wifi_event_group = NULL;
    }
    s_wifi_event_group = xEventGroupCreate();

    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL); 

    struct ServerConfig *server_cfg = get_server_config_object();
    connect_to_wifi_ssid(server_cfg->ssid, server_cfg->pwd);   
}

void app_wifi_service_stop()
{
    s_is_stop_service = true;
    esp_event_handler_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler);
    esp_event_handler_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler); 

    esp_wifi_disconnect();
    app_wifi_stop();
}

void wifi_service_start()
{
    app_config_service_stop();
    app_wifi_service_stop();

    s_is_stop_service = false;

    ESP_LOGI(TAG, "Initializing WiFi service...");

    wifi_init_sta();

    ESP_LOGI(TAG, "WiFi service init done.");
}

void wifi_service_starting_task(void *pvParameters)
{
    s_is_starting_service = true;
    wifi_service_start();
    s_is_starting_service = false;
    vTaskDelete(NULL);
}

void app_wifi_service_start()
{   
    if (s_is_starting_service){
        ESP_LOGE(TAG, "EROR: the service is starting now.");
        return;
    }
    s_is_starting_service = true;
    xTaskCreate(wifi_service_starting_task, "wifi_service_start", 8192, NULL, 5, NULL);
}