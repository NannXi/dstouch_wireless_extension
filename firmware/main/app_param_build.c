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


#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include "esp_log.h"
#include "include/scpi_id_define.h"
#include "include/app_internal.h"
#include "include/app_types.h"
#include "include/app_uart.h"
#include "include/app_param_build.h"

#define TAG         "param_build"

int get_param_value_index(const uint64_t *table, uint64_t value)
{   
    int dex = 0;

    if (table != NULL){
        while (*table > 0){
            if (*table == value){
                return dex;
            }
            dex++;
            table++;
        }
    }

    return -1;
}

bool is_control_mode()
{
    return get_device_state()->is_control_mode;
}

bool is_running()
{
    return get_device_state()->is_running;
}

void set_device_running(bool running)
{
    get_device_state_object()->is_running = running;
}

void set_device_control_mode(bool mode)
{
    get_device_state_object()->is_control_mode = mode;
}

static bool s_waiting_config_confirm = false;

bool is_waiting_config_confirm()
{
    return s_waiting_config_confirm;
}

void set_waiting_config_confirm(bool waiting)
{
    s_waiting_config_confirm = waiting;
}

void write_run_cmd()
{
    if (!is_control_mode()){
        ESP_LOGE(TAG, "can't to execute run on the no control mode");
        return;
    }
    set_device_running(true);

    write_all_params_to_dstouch();
    set_waiting_config_confirm(true);
}

void write_stop_cmd()
{    
    set_waiting_config_confirm(false);
    set_device_running(false);
    uart_send_stop_cmd();
    uart_send_transfer_request_cmd();
}

void write_param_ctrl_mode(uint64_t value)
{
    uart_send_ctrl_mode_cmd((uint8_t)(value != 0));
}

void write_param_hori_time(int id, uint64_t value)
{
    uint64_t total_sample_time  = value;
    uint64_t real_time_base = total_sample_time / HORIZONTAL_GRID_NUM;
    const struct DeviceStateInfo *st = get_device_state();
    int index = get_param_value_index(st->profile->timebase_table, real_time_base);
    if (index == -1){
        ESP_LOGE(TAG, "ERROR: can't find the index of timebase, value:%llu", real_time_base);
        return;
    }
    ESP_LOGI(TAG, "set timebase, value:%llu", real_time_base);

    struct scpi_param_result result;
    result.param_num = 1;
    result.id = id;
    result.param_array[0] = index;
    write_param_to_uart(&result);
}

void write_param_hori_depth(int id, uint64_t value)
{
    struct scpi_param_result result;
    uint64_t depth_value = value;
    const struct DeviceStateInfo *st = get_device_state();
    int index = get_param_value_index(st->profile->depth_table, depth_value);
    if (index == -1){
        ESP_LOGE(TAG, "ERROR: can't find the index of depth, value:%llu", depth_value);
        return;
    }
    ESP_LOGI(TAG, "set store depth, value:%llu", depth_value);

    result.param_num = 1;
    result.id = id;
    result.param_array[0] = index;
    write_param_to_uart(&result);

}

void write_param_analog_channel_enabled(int id, uint8_t ch, uint64_t value)
{
    struct scpi_param_result result;
    result.param_num = 2;
    result.id = id;
    result.param_array[0] = ch;
    result.param_array[1] = value;
    write_param_to_uart(&result);
}


void write_param_analog_channel_invert(int id, uint8_t ch, uint64_t value)
{
    struct scpi_param_result result;
    result.param_num = 2;
    result.id = id;
    result.param_array[0] = ch;
    result.param_array[1] = value;
    write_param_to_uart(&result);
}

void write_param_analog_channel_coupling(int id, uint8_t ch, uint64_t value)
{
    struct scpi_param_result result;
    result.param_num = 2;
    result.id = id;
    result.param_array[0] = ch;
    result.param_array[1] = value;
    write_param_to_uart(&result);
}

void write_param_channel_bwlimit(int id, uint8_t ch, uint64_t value)
{
    struct scpi_param_result result;
    result.param_num = 2;
    result.id = id;
    result.param_array[0] = ch;
    result.param_array[1] = value;
    write_param_to_uart(&result);
}

void write_param_analog_channel_vdiv(int id, uint8_t ch, uint64_t value)
{
    uint64_t vdiv_value = value;
    const struct DeviceStateInfo *st = get_device_state();
    int index = get_param_value_index(st->profile->vdiv_table, vdiv_value);
    if (index == -1){
        ESP_LOGE(TAG, "ERROR: can't find the index of vdiv, value:%llu", vdiv_value);
        return;
    }

    ESP_LOGI(TAG, "set vdiv, ch:%u, value:%llu", ch, vdiv_value);
    
    struct scpi_param_result result;
    result.param_num = 2;
    result.id = id;
    result.param_array[0] = ch;
    result.param_array[1] = index;
    write_param_to_uart(&result);
}

void write_param_analog_channel_offset(int id, uint8_t ch, uint64_t value)
{
    const struct DeviceStateInfo *st = get_device_state();
    const int32_t host_val = value;
    ESP_LOGI(TAG, "ch: %d, ADC vakue: %d", ch, host_val);

    const int32_t mid_val = (st->profile->ref_max + st->profile->ref_min) / 2;
    const int32_t range = st->profile->ref_max - mid_val;
    const int32_t delta = host_val - mid_val;
    int32_t percent = (delta * 100) / range;

    if (percent < -100)
        percent = -100;
    else if (percent > 100)
        percent = 100;

    const uint8_t trig_value = percent < 0 ? (0x80 | (-percent)) : (uint8_t)percent;
    
    struct scpi_param_result result;
    result.param_num = 2;
    result.id = id;
    result.param_array[0] = ch;
    result.param_array[1] = trig_value;
    write_param_to_uart(&result);
    ESP_LOGI(TAG, "set offset, channel:%d, offset:%lu, percent:%d", ch, host_val, percent);
}

void write_param_channel_unit(int id, uint8_t ch, uint64_t value)
{
    struct scpi_param_result result;
    result.param_num = 2;
    result.id = id;
    result.param_array[0] = ch;
    result.param_array[1] = value ? 0 : 1;
    write_param_to_uart(&result);
}

void write_param_channel_ratio(int id, uint8_t ch, uint64_t value)
{
    uint64_t ratio_value = value;
    const struct DeviceStateInfo *st = get_device_state();
    int index = get_param_value_index(st->profile->ratio_table, ratio_value);
    if (index == -1){
        ESP_LOGE(TAG, "ERROR: can't find the index of ratio, value:%llu", ratio_value);
        return;
    }
    ESP_LOGI(TAG, "set ratio, ch:%u, value:%llu, index:%d", ch, ratio_value, index);
    
    struct scpi_param_result result;
    result.param_num = 2;
    result.id = id;
    result.param_array[0] = ch;
    result.param_array[1] = index;
    write_param_to_uart(&result);
}

void write_param_interpolation(uint16_t interpolation)
{
    const struct scpi_param_result result = {
        .id = SET_ID_INTERPOLATION,
        .param_num = 1,
        .param_array = {interpolation},
    };
    write_param_to_uart(&result);
}

void write_param_collect_mode(uint16_t collect_mode)
{
    const struct scpi_param_result result = {
        .id = SET_ID_COLLECT_MODE,
        .param_num = 1,
        .param_array = {collect_mode},
    };
    write_param_to_uart(&result);
}

void write_param_trigger_mode(int id, uint64_t value)
{
    struct scpi_param_result result;
    result.param_num = 1;
    result.id = id;
    result.param_array[0] = value;
    write_param_to_uart(&result);
}

void write_param_trigger_channel(int id, uint64_t value)
{
    uint64_t trigger_ch = value;
    struct scpi_param_result result; 
    result.param_num = 1;
    result.param_array[0] = trigger_ch; 
    result.id = id;
    write_param_to_uart(&result);
}

void write_param_analog_channel_triggerlevel(int id, uint8_t ch, uint64_t value)
{
    const struct DeviceStateInfo *st = get_device_state();
    const int32_t host_val = (int32_t)value;
    ESP_LOGI(TAG, "ch: %d, ADC vakue: %d", ch, host_val);

    const int32_t mid_val = (st->profile->ref_max + st->profile->ref_min) / 2;
    const int32_t range = st->profile->ref_max - mid_val;
    const int32_t delta = host_val - mid_val;
    int32_t percent = (delta * 100) / range;

    if (percent < -100)
        percent = -100;
    else if (percent > 100)
        percent = 100;

    const uint8_t trig_value = percent < 0 ? (0x80 | (-percent)) : (uint8_t)percent;

    struct scpi_param_result result;
    result.param_num = 2;
    result.id = id;
    result.param_array[0] = ch;
    result.param_array[1] = trig_value;
    write_param_to_uart(&result);
}

void write_param_trigger_type(int id, uint64_t value)
{
    struct scpi_param_result result;
    result.param_num = 1;
    result.id = id;
    result.param_array[0] = value;
    write_param_to_uart(&result);
}

void write_param_trigger_margin(int id, uint64_t value)
{
    uint8_t trig_margin = (uint8_t)(value & 0x0F);
    struct scpi_param_result result;
    result.param_num = 1;
    result.param_array[0] = trig_margin;
    result.id = id;
    write_param_to_uart(&result);
}

void write_param_trigger_sample_index(int id, uint64_t value)
{
    struct NetDeviceParam *param_obj = get_device_params_object();
    uint64_t sample_index = value;

    int en_channel_num = 0;
    for (int i = 0; i < NET_DEVICE_MAX_ANALOG_PROBE_NUM; i++) {
        if (param_obj->analog_channel_options[i].enabled) {
            en_channel_num++;
        }
    }
    if (en_channel_num == 0) en_channel_num = 1;

    if (param_obj->select_depth == 0) {
        ESP_LOGE(TAG, "select_depth is 0, cannot calculate trig position");
        return;
    }

    uint64_t limit_samples = param_obj->select_depth / en_channel_num;
    uint64_t pos_percent = sample_index * 100 / limit_samples;
    if (pos_percent > 100) pos_percent = 100;

    ESP_LOGI(TAG, "trig sample_index: %llu, depth: %llu, en_ch: %d, pos_percent: %llu",
                sample_index, limit_samples, en_channel_num, pos_percent);        
    
    struct scpi_param_result result;
    result.param_num = 1;
    result.param_array[0] = pos_percent;
    result.id = id;
    write_param_to_uart(&result);
}

void write_param_trigger_holdtime(int id, uint64_t value)
{
    uint64_t holdoff_ps = value;
    uint64_t counts = holdoff_ps * 115ULL / 1000000ULL;
    uint32_t code = (uint32_t)(counts >> 16);
    if (code > 0xFFFF) code = 0xFFFF;
    uint8_t high_byte = (code >> 8) & 0xFF;
    uint8_t mid_byte  = code & 0xFF;
    
    struct scpi_param_result result;
    result.param_array[0] = high_byte;
    result.param_array[1] = mid_byte;
    result.param_num = 2;  
    result.id = id;
    write_param_to_uart(&result);
}

void write_all_params_to_dstouch()
{
    build_device_param_to_i2c_regs();
    uart_send_write_config_to_osc_cmd();
}

void write_param_to_uart(const struct scpi_param_result *result)
{
    char data[50];
    int len = make_uart_packet_data(data, result);
    if (len > 0){
        write_bytes_as_uart(data, len);
    }
}

int make_uart_packet_data(char *buffer, const struct scpi_param_result *result)
{
    buffer[0] = 0xFF;
    buffer[1] = (uint8_t)result->id;

    if (result->param_num == 2) {
        buffer[2] = (uint8_t)result->param_array[0];
        buffer[3] = (uint8_t)result->param_array[1];
    } 
    else if (result->param_num == 1) {
        buffer[2] = 0x00;
        buffer[3] = (uint8_t)result->param_array[0];
    } 
    else {
        buffer[2] = 0x00;
        buffer[3] = 0x00;
    }

    return 4;
}

void write_bytes_as_uart(const char *data, int len)
{
    if (len >= 4)
    {
        ESP_LOGI(TAG, "uart packet = [0x%02X 0x%02X 0x%02X 0x%02X]  flag:0xFF  cmd:0x%02X  par:0x%02X  val:0x%02X",
             (uint8_t)data[0], (uint8_t)data[1], (uint8_t)data[2], (uint8_t)data[3],
             (uint8_t)data[1], (uint8_t)data[2], (uint8_t)data[3]); 
    }
     
    //dstouch
    uart_sendData(TAG, data, len);
}
