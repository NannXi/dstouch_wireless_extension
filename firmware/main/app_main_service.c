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
#include "esp_timer.h" 
#include "include/app_types.h"
#include "include/app_netpacket.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_event.h"
#include "include/app_internal.h"
#include "include/config.h"
#include "profiles/profile_list.h"
#include "include/app_event_define.h"
#include "include/app_version.h"

#define MAX_EVENT_CALLBACK_NUM  10
#define MAX_EVENT_LIST_SIZE     20

#define DEVICE_PARAM_FILE   "device-param"
#define SERVER_CONFIG_FILE  "server-config"
#define TAG     "MAIN_service"


void post_app_event_task(void *pvParameters);
void load_device_params();
void load_server_config();
void init_params();

static struct NetDeviceParam s_device_param = {0};
static struct ServerConfig s_server_config = {0};
static int s_cur_event_callback_num = 0;
static app_event_callback s_event_callbacks[MAX_EVENT_CALLBACK_NUM] = {0};
static TaskHandle_t s_pos_event_task_handle = NULL;
static struct DeviceStateInfo s_device_state = {0};
static int s_event_list[MAX_EVENT_LIST_SIZE];
static int s_event_write_pos = 0;
static int s_event_read_pos = 0;
static int s_delay_ms = 0;
static uint32_t s_save_param_new_id = 0;
static uint32_t s_save_param_done_id = 0;
static bool s_save_param_task_running = false;


void main_event_listen(int event_id);


void app_device_run()
{
#ifdef DEMO_WAVE
    ESP_LOGI(TAG, "build for demo wave.");
#else
    ESP_LOGI(TAG, "build for dstouch.");
#endif

    ESP_LOGI(TAG, "------------------the firmware version:%s", DSTOUCH_FIRMWARE_VERSION);

    if (!init_wifi_module()){
        ESP_LOGE(TAG, "ERROR: failed to run device.");
        return;
    }

    xTaskCreate(post_app_event_task, "event_task", 8192, NULL, 5, NULL);

    add_event_callback(main_event_listen);
    app_select_device(DEVICE_ID_252);
    init_params(); 
    load_device_params();
    load_server_config();    
    app_key_init();
    app_led_init();

    dso_control_init(); 
    
    if (s_server_config.ssid[0] != 0 && s_server_config.pwd[0] != 0){
        ESP_LOGI(TAG, "the config is exits, go to connect wifi.");
        app_wifi_service_start();
    }
    else{
        ESP_LOGI(TAG, "has no config, go to run config service");
        app_config_service_start();
    }
}

const struct NetDeviceParam* get_device_params()
{
    return &s_device_param;
}

struct NetDeviceParam* get_device_params_object()
{
    return &s_device_param;
}

void update_device_param_from_dstouch()
{
    parse_i2c_regs_to_device_param();
    const struct NetDeviceParam *obj = get_i2c_dstouch_configs();

    if (obj != NULL){
        uint64_t cur_max_rate = s_device_param.max_sample_rate;
        uint32_t cur_divider = s_device_param.sample_rate_divider;
        s_device_param = *obj;
        s_device_param.max_sample_rate = cur_max_rate;
        s_device_param.sample_rate_divider = cur_divider;
        save_device_params();
        send_device_params_to_client();
    }
}

struct DeviceStateInfo* get_device_state_object()
{
    return &s_device_state;
}

const struct DeviceStateInfo* get_device_state()
{
    return &s_device_state;
}

struct ServerConfig* get_server_config_object()
{
    return &s_server_config;
}

void init_params()
{
    memset(&s_device_param, 0, sizeof(struct NetDeviceParam));
    
    s_device_param.time_base = DST_u2pS(100);    
    s_device_param.sample_rate_divider = 0;
    s_device_param.select_depth = DST_K2Sa(200); 
    s_device_param.interpolation = 1; /* sine */
    s_device_param.collect_mode = 0;  /* realtime */
    s_device_param.sample_rate_divider = 2;

    struct NetDeviceAnalogChannelOption* ch1 = &s_device_param.analog_channel_options[0];
    ch1->enabled = 1;
    ch1->invert = 0;
    ch1->coupling = 1;
    ch1->bandwidth = 1;
    ch1->vdiv = DST_V2uV(1);
    ch1->offset = 173;
    ch1->trig_level = ch1->offset;
    ch1->ratio = 1000;

    struct NetDeviceAnalogChannelOption* ch2 = &s_device_param.analog_channel_options[1];
    ch2->enabled = 1;
    ch2->invert = 0; 
    ch2->coupling = 1; 
    ch2->bandwidth = 1;
    ch2->vdiv = DST_V2uV(1); 
    ch2->offset = 85;
    ch2->trig_level = ch2->offset;
    ch2->ratio = 1000;

    struct NetDeviceTrigOption* trig = &s_device_param.trig_option;
    trig->trig_mode = 0; 
    trig->trig_type = 0; 
    trig->trig_channel = 0;
    trig->trig_margin = 9; 
    trig->trig_position = 45000;    
    trig->trig_holdoff_time = 145888834783ULL;  
}

void send_device_params_to_client()
{
    const struct NetDeviceParam *p = get_device_params();
    
    ESP_LOGI(TAG, "=== PARAM_LIST Full Device Params ===");
    ESP_LOGI(TAG, "time_base:%llu ps", (unsigned long long)p->time_base);
    ESP_LOGI(TAG, "select_depth:%llu Sa", (unsigned long long)p->select_depth);
    ESP_LOGI(TAG, "max_sample_rate:%llu Hz, divider:%lu",
        (unsigned long long)p->max_sample_rate, (unsigned long)p->sample_rate_divider);
    ESP_LOGI(TAG, "trig_option.trig_mode:%u", p->trig_option.trig_mode);
    ESP_LOGI(TAG, "trig_option.trig_type:%u", p->trig_option.trig_type);
    ESP_LOGI(TAG, "trig_option.trig_channel:%u", p->trig_option.trig_channel);
    ESP_LOGI(TAG, "trig_option.trig_margin:%u mV", p->trig_option.trig_margin);
    ESP_LOGI(TAG, "trig_option.trig_position:%llu samples", 
             (unsigned long long)p->trig_option.trig_position);
    ESP_LOGI(TAG, "trig_option.trig_holdoff_time:%llu ns", 
             (unsigned long long)p->trig_option.trig_holdoff_time);
    
    for (int ch = 0; ch < NET_DEVICE_MAX_ANALOG_PROBE_NUM; ch++) {
        const struct NetDeviceAnalogChannelOption *opt = &p->analog_channel_options[ch];
        ESP_LOGI(TAG, "CH%d: enabled=%u, vdiv:%llu uV, offset:%u ADC, trig_level:%u ADC",
                 ch+1, opt->enabled, (unsigned long long)opt->vdiv, 
                 opt->offset, opt->trig_level);
        ESP_LOGI(TAG, "CH%d: coupling=%u, bandwidth=%u, ratio:%lu, invert=%u, unit=%u",
                 ch+1, opt->coupling, opt->bandwidth, opt->ratio, opt->invert, opt->unit);
    }
    ESP_LOGI(TAG, "===============================");

    struct DevcieParamResponse res;
    res.cmd = NET_DEVICE_CMD_PARAM_LIST;
    res.params = *p; 
    send_data_to_client_with_ack(NET_DEVICE_CMD_PARAM_LIST, (const char *)&res, sizeof(res));
    waiting_for_all_ack_complete();
}

void print_current_time(const char *tag)
{
    uint64_t now_us = esp_timer_get_time();

    uint64_t now_ms = now_us / 1000;
    uint32_t hours = (now_ms / (1000 * 60 * 60));
    uint32_t minutes = (now_ms / (1000 * 60)) % 60;
    uint32_t seconds = (now_ms / 1000) % 60;
    uint32_t ms = now_ms % 1000;

    ESP_LOGE(tag, "[%02lu:%02lu:%02lu.%03lu]", hours, minutes, seconds, ms);
}

void post_app_event_task(void *pvParameters)
{
    s_pos_event_task_handle = xTaskGetCurrentTaskHandle();

    while (1)
    {
        ulTaskNotifyValueClear(NULL, 0xFFFFFFFF);
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        int write_pos = s_event_write_pos;

        while (s_event_read_pos != write_pos)
        {
            s_event_read_pos++;
            if (s_event_read_pos >= MAX_EVENT_LIST_SIZE){
                s_event_read_pos = 0;
            }

            int event_id = s_event_list[s_event_read_pos];

            for (int i=0; i<s_cur_event_callback_num; i++){
                app_event_callback cb = s_event_callbacks[i];
                cb(event_id);
            }
        }
    }
    
    vTaskDelete(NULL);
}

void post_app_event(int event_id)
{
    int write_pos = s_event_write_pos + 1;
    if (write_pos >= MAX_EVENT_LIST_SIZE){
        write_pos = 0;
    }
    s_event_list[write_pos] = event_id;
    s_event_write_pos = write_pos;

    if (s_pos_event_task_handle != NULL){
        xTaskNotifyGive(s_pos_event_task_handle);
    }
}

void IRAM_ATTR post_app_event_from_isr(int event_id)
{
    int write_pos = s_event_write_pos + 1;
    if (write_pos >= MAX_EVENT_LIST_SIZE){
        write_pos = 0;
    }
    s_event_list[write_pos] = event_id;
    s_event_write_pos = write_pos;
     
    BaseType_t higher_priority_task_woken = pdFALSE;
    if (s_pos_event_task_handle != NULL) {
        vTaskNotifyGiveFromISR(s_pos_event_task_handle, &higher_priority_task_woken);
    }
    portYIELD_FROM_ISR(higher_priority_task_woken);
}

void add_event_callback(app_event_callback callback)
{
    for (int i=0; i<s_cur_event_callback_num; i++){
        if (s_event_callbacks[i] == callback){
            return;
        }
    }

    if (s_cur_event_callback_num < MAX_EVENT_CALLBACK_NUM){
        s_event_callbacks[s_cur_event_callback_num++] = callback;
    }
}

void remove_event_callback(app_event_callback callback)
{
    int dex = -1;
    for (int i=0; i<s_cur_event_callback_num; i++){
        if (s_event_callbacks[i] == callback){
            dex = i;
            break;
        }
    }

    if (dex != -1){
        s_event_callbacks[dex] = NULL;
        s_cur_event_callback_num--;

        while (++dex < MAX_EVENT_CALLBACK_NUM){
            if (s_event_callbacks[dex] != NULL){
                s_event_callbacks[dex-1] = s_event_callbacks[dex];
                s_event_callbacks[dex] = NULL;
            }
            else{
                break;
            }
        }
    }
}

void do_save_device_params()
{
    ESP_LOGI(TAG, "save device param begin.");
    nvs_handle_t handle;
    esp_err_t err = nvs_open(DEVICE_PARAM_FILE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs open failed: %s", esp_err_to_name(err));
        return;
    }

    err = nvs_set_blob(handle, "params", &s_device_param, sizeof(s_device_param));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_set_blob failed: %s", esp_err_to_name(err));
        nvs_close(handle);
        return;
    }

    err = nvs_commit(handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_commit failed: %s", esp_err_to_name(err));
    }

    nvs_close(handle);
    ESP_LOGI(TAG, "save device param success!");
}

void async_save_device_params_proc(void *pvParameters)
{
    (void)pvParameters;

    uint32_t cur_new_id = 0;

    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(1000));
        cur_new_id = s_save_param_new_id;
        do_save_device_params();
        s_save_param_done_id = cur_new_id;

        if (s_save_param_done_id == s_save_param_new_id){
            break;
        }
    }

    s_save_param_task_running = false;
    vTaskDelete(NULL);
}

void save_device_params()
{   
    s_save_param_new_id++;
    if (!s_save_param_task_running){
        s_save_param_task_running = true;
        xTaskCreate(async_save_device_params_proc, 
                        "async_save_param", 
                        8192, 
                        NULL,
                        5, 
                        NULL);
    }
}

void load_device_params()
{
    ESP_LOGI(TAG, "load device param begin.");
    nvs_handle_t handle;
    esp_err_t err = nvs_open(DEVICE_PARAM_FILE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs open failed: %s", esp_err_to_name(err));
        return;
    }

    size_t len = 0;
    err = nvs_get_blob(handle, "params", NULL, &len);

    if (err == ESP_OK){
        if (len != sizeof(s_device_param)){
            ESP_LOGW(TAG, "saved params size differs, use default");
            nvs_close(handle);
            return;
        }

        struct NetDeviceParam loaded_params = {0};
        err = nvs_get_blob(handle, "params", &loaded_params, &len);

        if (err == ESP_OK && len == sizeof(loaded_params)){
            s_device_param = loaded_params;
        }
    }

    if (err == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW(TAG, "no saved params, use default");
    } else if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_get_blob failed: %s", esp_err_to_name(err));
    }

    nvs_close(handle);
    ESP_LOGI(TAG, "load device param end.");
}

void save_server_config()
{
    ESP_LOGI(TAG, "save server config begin.");

    nvs_handle_t handle;
    esp_err_t err = nvs_open(SERVER_CONFIG_FILE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs open failed: %s", esp_err_to_name(err));
        return;
    }

    err = nvs_set_blob(handle, "config", &s_server_config, sizeof(s_server_config));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_set_blob failed: %s", esp_err_to_name(err));
        nvs_close(handle);
        return;
    }

    err = nvs_commit(handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_commit failed: %s", esp_err_to_name(err));
    }

    nvs_close(handle);
    ESP_LOGI(TAG, "save server config success!");
}

void load_server_config()
{
    ESP_LOGI(TAG, "load server config begin.");

    nvs_handle_t handle;
    esp_err_t err = nvs_open(SERVER_CONFIG_FILE, NVS_READONLY, &handle);

    if (err != ESP_OK){
        ESP_LOGE(TAG, "nvs open failed: %s", esp_err_to_name(err));
        return;
    }

    size_t len = 0;
    err = nvs_get_blob(handle, "config", NULL, &len);

    if (err == ESP_OK){
        if (len != sizeof(s_server_config)){
            ESP_LOGW(TAG, "saved server config size differs, use default");
            nvs_close(handle);
            return;
        }

        struct ServerConfig loaded_config = {0};
        err = nvs_get_blob(handle, "config", &loaded_config, &len);

        if (err == ESP_OK
            && len == sizeof(loaded_config)){
            s_server_config = loaded_config;
        }
    }

    if (err == ESP_ERR_NVS_NOT_FOUND){
        ESP_LOGW(TAG, "no saved server config, use default");
    } else if (err != ESP_OK){
        ESP_LOGE(TAG, "nvs_get_blob failed: %s", esp_err_to_name(err));
    }

    nvs_close(handle);
    ESP_LOGI(TAG, "load server config end.");
}

void app_select_device(enum DeviceTypeId id)
{
    s_device_state.profile = FindDeviceProfile(id);
    if (s_device_state.profile == NULL){
        ESP_LOGE(TAG, "ERROR: failed to find the device profile. id:%d", (int)id);
    }
    else{
        ESP_LOGI(TAG, "-----------------------select the device mode:%s",  s_device_state.profile->name);
        s_device_param.max_sample_rate = s_device_state.profile->max_sample_rate;
        ESP_LOGI(TAG, "select max sample rate:%llu",  s_device_state.profile->max_sample_rate);
    }
}

void main_event_listen(int event_id)
{
    switch (event_id) {
        case EVENT_ENTER_CONFIG_MODE:{
                ESP_LOGI(TAG, "Long press triggered network configuration mode.");
                app_config_service_start();
            }
            break;
  
        case EVENT_SAMPLE_RATE_DIVIDER_UPDATED:
            {
                const uint32_t sample_rate_divider = get_i2c_state()->sample_rate_divider;
                s_device_param.sample_rate_divider = sample_rate_divider;

                ESP_LOGI(TAG, "got DSTouch sample rate divider: %lu (0x%06lX)",
                 (unsigned long)sample_rate_divider,
                 (unsigned long)sample_rate_divider);                
            }
            break;

        case EVENT_DSTOUCH_CONNECTED:
            {
                get_device_state_object()->is_dstouch_connected = true;
                ESP_LOGI(TAG, "DSTouch connected.");
            }
            break;
    }
}

void delay_call_task(void *pvParameters)
{
    DELAY_CALL cb = (DELAY_CALL)pvParameters;
    if (cb != NULL){
        vTaskDelay(pdMS_TO_TICKS(s_delay_ms));
        cb();
    }
    vTaskDelete(NULL);
}

void app_delay_call(DELAY_CALL cb, int ms)
{
    if (cb != NULL){
        s_delay_ms = ms;
        xTaskCreate(delay_call_task, "delay_call", 8192, (void*)cb, 5, NULL);
    }    
}


static void async_send_command_proc(void *pvParameters)
{
    (void)pvParameters;

    unsigned short cmd = (unsigned short)pvParameters;
    int times = 0;
    bool ret = false;

    while (times <= 15)
    {
        if (app_is_can_send_new_packet()){
            ESP_LOGI(TAG, "begin send command:%u.", cmd);
            send_command_to_client_with_ack(cmd);
            ret = true;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
        times++;
    }   

    if (!ret){
        ESP_LOGE(TAG, "ERROR: send command:%u timeout.", cmd);
    }

    vTaskDelete(NULL);
}

void app_async_send_command(unsigned short cmd)
{
    xTaskCreate(async_send_command_proc, "async_cmd_task", 8192, (void*)cmd, 5, NULL);
}