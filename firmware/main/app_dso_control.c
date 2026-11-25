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

#include "include/app_uart.h"
#include "include/app_internal.h" 
#include "include/app_netpacket.h" 
#include "include/app_param_build.h"
#include "include/generic_scpi.h"
#include "include/app_event_define.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "include/config.h"

#define TAG "DSO_CONTROL"
#define WAVE_BUFFER_SIZE (16 * 1024)

#define DSTOUCH_READ_TIMEOUT_US   (1000 * 1000)  
#define DSTOUCH_WATCHDOG_PERIOD_MS  1000          

#define DSTOUCH_INIT_RETRY_INTERVAL_US   (2 * 1000 * 1000)

void begin_send_dstouch_init();

static WORD_ALIGNED_ATTR uint8_t s_wave_buf[WAVE_BUFFER_SIZE];

extern void scpi_execute_case(const char *scpi, int len);
void read_wave_data_task(void *pvParameters);
void dstouch_watchdog_task(void *pvParameters);

static volatile bool s_service_stoped = false;
static volatile bool s_read_data_task_running = false;
static volatile bool s_watchdog_task_running = false;
static SemaphoreHandle_t s_read_data_sem_handle = NULL;
static bool s_transfer_stop = false; 
static bool s_dstouch_initialized = false;  
static uint64_t s_i2c_state_check_id = 0;
static bool s_has_wave_data = false;
static bool s_init_started = false;
static uint64_t s_last_init_cmd_us = 0;

static void on_pc_connect(void)
{
    get_device_state_object()->is_pc_conneced = true;
    get_i2c_state_object()->i2c_write_value = 0x51;
    ESP_LOGI(TAG, "the pc connected.");
}

static void on_pc_disconnect(void)
{
    get_device_state_object()->is_pc_conneced = false;
    get_i2c_state_object()->i2c_write_value = 0x50;
    ESP_LOGI(TAG, "the pc disconnected.");

    if (is_control_mode()){
        if (is_running()){
            uart_send_stop_cmd();
            set_device_running(false);
        }
        set_waiting_config_confirm(false);
        set_device_control_mode(false);
        uart_send_ctrl_mode_cmd(0);
        ESP_LOGI(TAG, "pc lost in control mode, notify osc to exit sync mode (CMD04 0).");
    }
}

static void on_wave_frame_ready(void)
{
    if (s_read_data_sem_handle != NULL && is_pc_connected()) {
        xSemaphoreGive(s_read_data_sem_handle);
    }
    s_has_wave_data = false;
}

static void on_device_model_ready(void)
{
    uint8_t mode_id = get_i2c_state()->device_mode_id;
    ESP_LOGI(TAG, "got mode id:0x%02X", mode_id);
    enum DeviceTypeId mode_type_id = DEVICE_ID_252;
    switch (mode_id)
    {
    case MODEL_CODE_252:
        mode_type_id = DEVICE_ID_252;
        break;
    case MODEL_CODE_1012:
        mode_type_id = DEVICE_ID_1012;
        break;
    }

    app_select_device(mode_type_id);
    s_dstouch_initialized = true;
}

static void on_wave_frame_stop(void)
{
    s_transfer_stop = true;
    ESP_LOGE(TAG, "ERROR: The task of data transmission has been terminated.");
    app_async_send_command(NET_DEVICE_CMD_WAVE_CANCEL);
}

static void on_i2c_error(void)
{
    uint32_t error_id = get_i2c_state()->i2c_error_id;
    switch (error_id)
    {
    case I2C_ERROR_BYTE_LESS:
        ESP_LOGE(TAG, "ERROR: the received bytes of i2c is less.");
        break;
    case I2C_ERROR_UNKNOWN_COMMAND:
        ESP_LOGE(TAG, "ERROR: recived an unknown command of i2c.");
        break;
    case I2C_ERROR_DSTOUCH_FAILED:
        if (is_waiting_config_confirm()){
            set_waiting_config_confirm(false);
            set_device_running(false);
            ESP_LOGE(TAG, "config write failed (0xF5), abort run.");
        }
        else{
            ESP_LOGW(TAG, "dstouch reported config write failed (0xF5).");
        }
        break;
    }
}

void dso_event_listen(int event_id)
{
    switch (event_id) {
        case EVENT_PC_CONNECT:
            on_pc_connect();
            break;
        case EVENT_PC_DECONNECT:
            on_pc_disconnect();
            break;
        case EVENT_WAVE_FRAME_READY:
            s_has_wave_data = true;            
            if (get_device_state()->is_control_mode){
                i2c_set_transfer_running(true);
                on_wave_frame_ready();
            }else{
                uart_send_read_config_from_osc_cmd();
            }
            break;
        case EVENT_DEVICE_MODEL_READY:
            on_device_model_ready();                      
            break;
        case EVENT_WAVE_FRAME_STOP:
            on_wave_frame_stop();
            break;
        case EVENT_OSC_READ_CONFIG_COMLETE:
            update_device_param_from_dstouch();
            if (s_has_wave_data){
                i2c_set_transfer_running(true);
                on_wave_frame_ready(); 
            }
            break;
        case EVENT_OSC_EXIT_CONTROL_MODE:
            if (is_control_mode()){
                // The host stops acquisition and waits for the waveform before exiting.
                ESP_LOGI(TAG, "osc requested exit sync mode (0xF8), notify host.");
                app_async_send_command(NET_DEVICE_CMD_EXIT_CTRL_MODE);
            }
            break;
        case EVENT_I2C_ERROR:
            on_i2c_error();
            break;
        case EVENT_OSC_CONFIG_CONFIRMED:
            if (is_waiting_config_confirm()){
                set_waiting_config_confirm(false);
                ESP_LOGI(TAG, "config confirmed (0xF0), send CMD08 run.");
                uart_send_run_cmd();
            }
            break;
        case EVENT_WIFI_CONNECT:
            vTaskDelay(pdMS_TO_TICKS(1000));
            begin_send_dstouch_init();           
            break;
        default:
            break;
    }
}

void read_wave_data_task(void *pvParameters)
{  
    s_read_data_task_running = true;
    if (s_read_data_sem_handle != NULL){
        vSemaphoreDelete(s_read_data_sem_handle);
        s_read_data_sem_handle = NULL;
    }
    s_read_data_sem_handle = xSemaphoreCreateBinary();

    while (!s_service_stoped)
    {
        xSemaphoreTake(s_read_data_sem_handle, portMAX_DELAY);
        if (s_service_stoped) {
            break;
        }
        ESP_LOGI(TAG, "begin read wave data.");

        s_transfer_stop = false;
        i2c_set_transfer_running(true);
        uint32_t total_size = get_i2c_state()->transfer_size;
        ESP_LOGI(TAG, "start transmission, total bytes: %lu bytes", total_size);

        const struct NetDeviceParam *dev_param = get_device_params();
        uint16_t en_channel_num = 0;
        
        for (int i=0; i<NET_DEVICE_MAX_ANALOG_PROBE_NUM; i++){
            if (dev_param->analog_channel_options[i].enabled){
                en_channel_num++;
            }
        }

        if (en_channel_num == 0){
            ESP_LOGE(TAG, "there is not the enable channel and terminate the transmission.");
            uart_send_error_cmd(); 
            i2c_set_transfer_running(false);
            continue;
        }

        struct NetDeviceWaveHeadResponse head = {0};
        head.cmd = NET_DEVICE_CMD_WAVE_HEAD;
        head.is_coross = 1;
        head.bytes_num = total_size;
        head.en_ch_num = en_channel_num;
        head.select_depth = dev_param->select_depth;
        head.max_sample_rate = dev_param->max_sample_rate;
        head.sample_rate_divider = dev_param->sample_rate_divider;
        
        bool send_ok = send_data_to_client_with_ack(NET_DEVICE_CMD_WAVE_HEAD, 
                                                    (const char*)&head, sizeof(head));
        if (!send_ok){
            ESP_LOGE(TAG, "Waveform header transmission failed");
            uart_send_error_cmd(); 
            i2c_set_transfer_running(false);
            continue;
        }

        uint64_t total_len = total_size; 
        uint64_t sent_len = 0;
        uint32_t read_len = 0;
        uint32_t chunk_size = 0;
        int progress = 0;
        int last_progress = -1;

        while (sent_len < total_len)
        {
            if (s_transfer_stop)
            {
                ESP_LOGW(TAG, "Received termination instruction 0xAA. The user has initiated the termination of the transmission.");
                send_command_to_client_with_ack(NET_DEVICE_CMD_ERROR);
                break;
            }

            chunk_size = total_len - sent_len;
            if (chunk_size > WAVE_BUFFER_SIZE){
                chunk_size = WAVE_BUFFER_SIZE;
            }

            read_len = qspi_read_wave(s_wave_buf, chunk_size);
            if (read_len == 0){
                ESP_LOGE(TAG, "QSPI read 0 bytes, transmission failed");
                send_command_to_client_with_ack(NET_DEVICE_CMD_ERROR);
                uart_send_error_cmd();
                break;
            }

            // /*
            if (sent_len == 0){ 

                const uint8_t* head_buffer = s_wave_buf;
                const uint8_t* raw_buffer = s_wave_buf;

                if (total_size > dev_param->select_depth 
                        && read_len >= total_size - dev_param->select_depth){
                    ESP_LOGI(TAG, "print the offset buffer.");
                    head_buffer += total_size - dev_param->select_depth;
                }

                if (en_channel_num == 1){
                    ESP_LOGI(TAG, "raw buffer: %u, %u, %u",
                                 raw_buffer[0], raw_buffer[1], raw_buffer[2]);

                    ESP_LOGI(TAG, "wave buffer: %u, %u, %u",
                                 head_buffer[0], head_buffer[1], head_buffer[2]);
                }
                else{
                    ESP_LOGI(TAG, "raw buffer: %u, %u, %u, %u, %u, %u", 
                            raw_buffer[0], raw_buffer[1], raw_buffer[2], 
                            raw_buffer[3], raw_buffer[4], raw_buffer[5]);

                    ESP_LOGI(TAG, "wave buffer: %u, %u, %u, %u, %u, %u", 
                            head_buffer[0], head_buffer[1], head_buffer[2], 
                            head_buffer[3], head_buffer[4], head_buffer[5]);
                }
            }
            // */

            send_ok = send_data_to_client_with_ack(NET_DEVICE_CMD_WAVE_DATA_SECTION,
                                                    (char*)s_wave_buf, read_len);
            if (!send_ok)
            {
                ESP_LOGE(TAG, "UDP data transmission failed");
                send_command_to_client_with_ack(NET_DEVICE_CMD_ERROR);
                uart_send_error_cmd();  
                break;
            }

            sent_len += read_len;

            progress = (int)(sent_len * 100 / total_len);
            if (progress != last_progress)
            {
                uart_send_progress((uint8_t)progress);
                last_progress = progress;
            }

        }

        if (sent_len >= total_len && !s_transfer_stop && send_ok)
        {
            send_command_to_client_with_ack(NET_DEVICE_CMD_WAVE_END);
            waiting_for_all_ack_complete();
            uart_send_done_cmd(); 
            ESP_LOGI(TAG, "The entire transmission has been completed.");
        }

        i2c_set_transfer_running(false);
        s_transfer_stop = false;
    }

    app_delay_call(&save_device_params, 500);

    s_read_data_task_running = false;
    vTaskDelete(NULL);
}

void dstouch_watchdog_task(void *pvParameters)
{
    s_watchdog_task_running = true;
    s_i2c_state_check_id =  get_i2c_state()->i2c_state_request_id;

    while (!s_service_stoped)
    {
        vTaskDelay(pdMS_TO_TICKS(DSTOUCH_WATCHDOG_PERIOD_MS));

        if (!s_dstouch_initialized) {
            if (s_init_started) {
                uint64_t now = esp_timer_get_time();
                if (now - s_last_init_cmd_us >= DSTOUCH_INIT_RETRY_INTERVAL_US) {
                    s_last_init_cmd_us = now;
                    uart_send_init_cmd();
                    ESP_LOGI(TAG, "dstouch not initialized, retry cmd00.");
                }
            }
            continue;
        }

        uint64_t current_check_id =  get_i2c_state()->i2c_state_request_id;
 
        if (current_check_id == s_i2c_state_check_id) {       
            begin_send_dstouch_init();
            ESP_LOGI(TAG, "Re-send cmd00, dstouch re-init.");
        }
        else{
            s_i2c_state_check_id = current_check_id;
        }
    }

    s_watchdog_task_running = false;
    vTaskDelete(NULL);
}

void dso_control_prepare_for_restart()
{
    ESP_LOGI(TAG, "stopping DSTouch services before firmware update.");
    if (!save_firmware_reconnect_token()) {
        ESP_LOGE(TAG, "failed to save firmware reconnect token; IP recovery will be used.");
    }
    remove_event_callback(dso_event_listen);
    s_transfer_stop = true;
    s_service_stoped = true;
    if (s_read_data_sem_handle != NULL) {
        xSemaphoreGive(s_read_data_sem_handle);
    }

    for (int i = 0; i < 30 && (s_read_data_task_running || s_watchdog_task_running); ++i) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (s_read_data_task_running || s_watchdog_task_running) {
        ESP_LOGW(TAG, "DSTouch service tasks did not stop before timeout; continuing restart.");
    }

    app_qspi_deinit();
    app_i2c_deinit();
    app_uart_deinit();
    ESP_LOGI(TAG, "DSTouch services stopped.");
}

void begin_send_dstouch_init()
{
    s_i2c_state_check_id = get_i2c_state()->i2c_state_request_id;
    s_dstouch_initialized = false;
    s_init_started = true;
    s_last_init_cmd_us = esp_timer_get_time();
    get_device_state_object()->is_dstouch_connected = false;
    set_device_control_mode(false);
    set_device_running(false);
    set_waiting_config_confirm(false);
    reset_i2c_connected_state();
    uart_send_init_cmd();
    ESP_LOGI(TAG, "Send cmd00, dstouch init, after wifi.");
}

void dso_control_init()
{
    init_scpi_command_table();
    add_event_callback(dso_event_listen);

    app_i2c_init();
    app_uart_init();
    app_qspi_init();

    //begin_send_dstouch_init();
    
    xTaskCreate(read_wave_data_task, "read_wave_task", 8192, NULL, 5, NULL);
    xTaskCreate(dstouch_watchdog_task, "dstouch_wdog", 3072, NULL, 5, NULL);
}
