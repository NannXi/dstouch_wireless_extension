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
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "esp_log.h"
#include "include/scpi_id_define.h"
#include "include/app_types.h"
#include "include/app_internal.h"
#include "include/dso_scpi.h"
#include "include/generic_scpi.h"
#include "include/app_uart.h"
#include "include/app_param_build.h"

#define     MAX_SCPI_COMMAND_COUNT   50

#define TAG         "SCPI_dispatch"

struct scpi_item_config
{
    const char *cmd;
    int         id;
    int         param_count;
};

static uint16_t scpi_command_len_array[MAX_SCPI_COMMAND_COUNT];

static struct scpi_item_config scpi_id_table[] = {
    
    {SCPI_CONTROL_ENABLED,               SET_ID_CTRL_MODE,                      2},
    {SCPI_WORK_RUN,                        SET_ID_WORK_RUN,                       2},
    {SCPI_WORK_STOP,                       SET_ID_WORK_STOP,                      2},
    {SCPI_HORI_TIME,                       SET_ID_HORI_TIME,                      1},
    {SCPI_HORI_DEPTH,                      SET_ID_HORI_DEPTH,                     1},
    {SCPI_INTERPOLATION,                   SET_ID_INTERPOLATION,                  2},
    {SCPI_COLLECT_MODE,                    SET_ID_COLLECT_MODE,                   2},

    {SCPI_ANALOG_CHANNEL_ENABLED,          SET_ID_ANALOG_CHANNEL_ENABLED,         2},
    {SCPI_ANALOG_CHANNEL_INVERT,           SET_ID_ANALOG_CHANNEL_INVERT,          2},
    {SCPI_ANALOG_CHANNEL_COUPLING,         SET_ID_ANALOG_CHANNEL_COUPLING,        2},
    {SCPI_CHANNEL_BWLIMIT,                 SET_ID_CHANNEL_BWLIMIT,                2},
    {SCPI_ANALOG_CHANNEL_VDIV,             SET_ID_ANALOG_CHANNEL_VDIV,            2},
    {SCPI_ANALOG_CHANNEL_OFFSET,           SET_ID_ANALOG_CHANNEL_OFFSET,          2},
    {SCPI_CHANNEL_UNIT,                    SET_ID_CHANNEL_UNIT,                   2},
    {SCPI_CHANNEL_RATIO,                   SET_ID_CHANNEL_RATIO,                  2},

    {SCPI_TRIGGER_MODE,                    SET_ID_TRIGGER_MODE,                   1},
    {SCPI_TRIGGER_CHANNEL,                 SET_ID_TRIGGER_CHANNEL,                2},
    {SCPI_ANALOG_CHANNEL_TRIGGERLEVEL,     SET_ID_ANALOG_CHANNEL_TRIGGERLEVEL,    2},
    {SCPI_TRIGGER_TYPE,                    SET_ID_TRIGGER_TYPE,                   1},
    {SCPI_TRIGGER_MARGIN,                  SET_ID_TRIGGER_MARGIN,                 1},
    {SCPI_TRIGGER_SAMPLE_INDEX,            SET_ID_TRIGGER_SAMPLE_INDEX,           1},
    {SCPI_TRIGGER_HOLDTIME,                SET_ID_TRIGGER_HOLDTIME,               1},
    /*
    {SCPI_DEVICE_INFO,                     SET_ID_DEVICE_INFO,                    0},
    {SCPI_DEVICE_INDEX,                    SET_ID_DEVICE_INDEX,                   1},
    {SCPI_REPEAT_MODE_ENABLED,             SET_ID_REPEAT_MODE_ENABLED,            1},
    {SCPI_ROLL_MODE_ENABLED,               SET_ID_ROLL_MODE_ENABLED,              1}, 
    {SCPI_LOOP_MODE_ENABLED,               SET_ID_LOOP_MODE_ENABLED,              1},
    {SCPI_TRANSFER_MODE_ENABLED,           SET_ID_TRANSFER_MODE_ENABLED,          1},
    {SCPI_TRIGGER_ENABLED,                 SET_ID_TRIGGER_ENABLED,                1},
    {SCPI_DIGITAL_CHANNEL_ENABLED,         SET_ID_DIGITAL_CHANNEL_ENABLED,        2},
    {SCPI_AUTORATE_ENABLED,                SET_ID_AUTORATE_ENABLED,               1},
    {SCPI_DIGITAL_THRESHOLD,               SET_ID_DIGITAL_THRESHOLD,              2},
    {SCPI_ZERO_FLAG,                       SET_ID_ZERO_FLAG,                      1},
    {SCPI_ZERO_COMB_FGAIN_FLAG,            SET_ID_ZERO_COMB_FGAIN_FLAG,           1},
    {SCPI_ZERO_COMB_FLAG,                  SET_ID_ZERO_COMB_FLAG,                 1},
    {SCPI_ZERO_CTRL,                       SET_ID_ZERO_CTRL,                      1},
    {SCPI_ID_ANALOG_SAMPLE_RATE,           SET_ID_ANALOG_SAMPLE_RATE,             1},
    {SCPI_ID_DIGITAL_SAMPLE_RATE,          SET_ID_DIGITAL_SAMPLE_RATE,            1},
    {SCPI_ID_ANALOG_SAMPLE_DEPTH,          SET_ID_ANALOG_SAMPLE_DEPTH,            1},
    {SCPI_ID_DIGITAL_SAMPLE_DEPTH,         SET_ID_DIGITAL_SAMPLE_DEPTH,           1},
    {SCPI_TRIG_PULSE_WIDTH,                SET_ID_TRIG_PULSE_WIDTH,               1},
    */
};


void init_scpi_command_table()
{
    const int table_len = sizeof(scpi_id_table) / sizeof(struct scpi_item_config);
    const struct scpi_item_config *p_head = scpi_id_table;

    if (table_len > MAX_SCPI_COMMAND_COUNT){
        ESP_LOGI(TAG, "the length of scpi table is too long. %d", table_len);
    }

    for (int i=0; i<table_len; i++){
        scpi_command_len_array[i] = strlen(p_head->cmd);            
        p_head++;
    }
}

void try_parse_param(const char *str, const char *str_end, struct scpi_param_result *out_result)
{
    char param_buf[20];
    const char *str_head = str;
    int section_len = 0;
    out_result->param_num = 0;

    while (str < str_end)
    {
        if (*str != ' ' && *str != ','){
            if (section_len < (sizeof(param_buf)-1)) {
                section_len++;
            }
        }
        else if (section_len > 0){
            memcpy(param_buf, str_head, section_len);
            param_buf[section_len] = 0;
            
            if (out_result->param_num < MAX_SCPI_PARAM_COUNT) {
                out_result->param_array[out_result->param_num] = strtoull(param_buf, 0, 16);

                out_result->param_num++;
            }
            str_head = str + 1;
            section_len = 0;
        }
        str++;
    }

    if (section_len > 0){
        memcpy(param_buf, str_head, section_len);
        param_buf[section_len] = 0;

        if (out_result->param_num < MAX_SCPI_PARAM_COUNT) {
            out_result->param_array[out_result->param_num] = strtoull(param_buf, 0, 16);

            out_result->param_num++;
        }
    }
}

bool try_parse_scpi(const char *scpi, int len, struct scpi_param_result *out_result)
{
    out_result->id = -1;
    out_result->param_num = 0;

    if (*(scpi + (len - 1)) == '\n'){
        len--;
    }

    const char *scpi_end = scpi + len;
    const int table_len = sizeof(scpi_id_table) / sizeof(struct scpi_item_config);
    const struct scpi_item_config *p_head = scpi_id_table;
  
    for (int i=0; i<table_len; i++)
    {
        if (strncmp(scpi, p_head->cmd, scpi_command_len_array[i]) == 0){
            out_result->id = p_head->id;
            const char *params_section = scpi + scpi_command_len_array[i];
            
            if (p_head->param_count > 0){
                while (*params_section == ' ' && params_section  < scpi_end)
                {
                    params_section++;
                }
                
                try_parse_param(params_section, scpi_end, out_result);
                return out_result->param_num == p_head->param_count;
            }
            return true;
        }        
        p_head++;
    }
 
    return false;
}

void scpi_execute_case(const char *scpi, int len)
{
    char end_flag = *(scpi + len - 1);
    if (end_flag == '\0'){
        ESP_LOGI(TAG, "received scpi: %.*s", len-2, scpi);
    }
    else if (end_flag == '\n'){
        ESP_LOGI(TAG, "received scpi: %.*s", len-1, scpi);
    }
    else{
        ESP_LOGE(TAG, "received an invalid scpi: %.*s", len, scpi);
        return;
    }    

    struct scpi_param_result result;
    struct NetDeviceParam *param_obj = get_device_params_object();

    if (!param_obj) return;
    if (!try_parse_scpi(scpi, len, &result)){
        return;
    }

    const int id = result.id;

    switch (id)
    {
    case SET_ID_CTRL_MODE:
        if (result.param_array[1] == 0){
            set_waiting_config_confirm(false);
            set_device_running(false);
        }

        set_device_control_mode(result.param_array[1] != 0);
        write_param_ctrl_mode(result.param_array[1]);
        break;

    case SET_ID_WORK_RUN:
        write_run_cmd();
        break;

    case SET_ID_WORK_STOP:
        write_stop_cmd();
        break;

    case SET_ID_HORI_TIME:
    {
        param_obj->time_base = result.param_array[0];
        save_device_params();
        
        if (is_running()){
            write_param_hori_time(id, param_obj->time_base);
        }
        break;
    }
    case SET_ID_HORI_DEPTH:
    {
        param_obj->select_depth = result.param_array[0];
        save_device_params();
        
        if (is_running()){
            write_param_hori_depth(id, param_obj->select_depth);
        }
        break;
    }
    case SET_ID_INTERPOLATION:
    {
        if (result.param_array[1] > 1) {
            ESP_LOGE(TAG, "invalid interpolation value");
            return;
        }
        param_obj->interpolation = (uint16_t)result.param_array[1];
        save_device_params();
        if (is_running()) {
            write_param_interpolation(param_obj->interpolation);
        }
        break;
    }
    case SET_ID_COLLECT_MODE:
    {
        if (result.param_array[1] > 1) {
            ESP_LOGE(TAG, "invalid collect mode value");
            return;
        }
        param_obj->collect_mode = (uint16_t)result.param_array[1];
        save_device_params();
        if (is_running()) {
            write_param_collect_mode(param_obj->collect_mode);
        }
        break;
    }
    case SET_ID_ANALOG_CHANNEL_ENABLED:
    {
        uint8_t ch = (uint8_t)result.param_array[0];
        param_obj->analog_channel_options[ch].enabled = result.param_array[1];
        if (is_running()){
            write_param_analog_channel_enabled(id, ch, result.param_array[1]);
        }

        save_device_params();
        break;
    }
    case SET_ID_ANALOG_CHANNEL_INVERT:
    {
        uint8_t ch = (uint8_t)result.param_array[0];
        param_obj->analog_channel_options[ch].invert = result.param_array[1];
        save_device_params();

        if (is_running()){
            write_param_analog_channel_invert(id, ch, param_obj->analog_channel_options[ch].invert);
        }
        break; 
    }
    case SET_ID_ANALOG_CHANNEL_COUPLING:
    {
        uint8_t ch = (uint8_t)result.param_array[0];
        param_obj->analog_channel_options[ch].coupling = result.param_array[1];
        save_device_params();

        if (is_running()){
            write_param_analog_channel_coupling(id, ch, param_obj->analog_channel_options[ch].coupling);
        }
        break;
    }
    case SET_ID_CHANNEL_BWLIMIT:
    {
        uint8_t ch = (uint8_t)result.param_array[0];
        param_obj->analog_channel_options[ch].bandwidth = result.param_array[1];
        save_device_params();

        if (is_running()){
            write_param_channel_bwlimit(id, ch, param_obj->analog_channel_options[ch].bandwidth);
        } 
        break;
    }
    case SET_ID_ANALOG_CHANNEL_VDIV:
    {
        uint8_t ch = (uint8_t)result.param_array[0];
        param_obj->analog_channel_options[ch].vdiv = result.param_array[1];
        save_device_params();

        if (is_running()){
            write_param_analog_channel_vdiv(id, ch, param_obj->analog_channel_options[ch].vdiv);
        } 
        break;
    }
    case SET_ID_ANALOG_CHANNEL_OFFSET:
    {  
        const uint8_t ch = (uint8_t)result.param_array[0];
        param_obj->analog_channel_options[ch].offset = result.param_array[1];
        save_device_params();

        if (is_running()){
            write_param_analog_channel_offset(id, ch, param_obj->analog_channel_options[ch].offset);
        } 
        break;
    }
    case SET_ID_CHANNEL_UNIT:
    {
        uint8_t ch = (uint8_t)result.param_array[0];
        param_obj->analog_channel_options[ch].unit = (uint16_t)result.param_array[1];
        save_device_params();
        
        if (is_running()){
            write_param_channel_unit(id, ch, param_obj->analog_channel_options[ch].unit);
        } 
        break;
    }
     case SET_ID_CHANNEL_RATIO: 
    {
        uint8_t ch = (uint8_t)result.param_array[0];
        param_obj->analog_channel_options[ch].ratio = result.param_array[1];
        save_device_params();

        if (is_running()){
            write_param_channel_ratio(id, ch, param_obj->analog_channel_options[ch].ratio);
        } 
        break;
    }
    case SET_ID_TRIGGER_MODE: 
        param_obj->trig_option.trig_mode = result.param_array[0];
        save_device_params();

        if (is_running()){
            write_param_trigger_mode(id, param_obj->trig_option.trig_mode);
        } 
        break;
    case SET_ID_TRIGGER_CHANNEL: 
    {
        param_obj->trig_option.trig_channel = result.param_array[0];
        save_device_params();

        if (is_running()){
            write_param_trigger_channel(id, param_obj->trig_option.trig_channel);
        } 
        break;
    }
    case SET_ID_ANALOG_CHANNEL_TRIGGERLEVEL:
    {
        const uint8_t ch = (uint8_t)result.param_array[0];
        param_obj->analog_channel_options[ch].trig_level = result.param_array[1];
        save_device_params();

        if (is_running()){
            write_param_analog_channel_triggerlevel(id, ch, param_obj->analog_channel_options[ch].trig_level);
        } 
        break;
    }
    case SET_ID_TRIGGER_TYPE: 
        param_obj->trig_option.trig_type = result.param_array[0];
        save_device_params();

        if (is_running()){
            write_param_trigger_type(id, param_obj->trig_option.trig_type);
        } 
        break;
    case SET_ID_TRIGGER_MARGIN:
    {
        param_obj->trig_option.trig_margin = result.param_array[0];
        save_device_params();

        if (is_running()){
            write_param_trigger_margin(id, param_obj->trig_option.trig_margin);
        } 
        break;
    }
     case SET_ID_TRIGGER_SAMPLE_INDEX:
    {
        param_obj->trig_option.trig_position = result.param_array[0];
        save_device_params();

        if (is_running()){
            write_param_trigger_sample_index(id, param_obj->trig_option.trig_position);
        } 
        break;
    }
    case SET_ID_TRIGGER_HOLDTIME:
    {
        param_obj->trig_option.trig_holdoff_time = result.param_array[0];
        save_device_params();
        
        if (is_running()){
            write_param_trigger_holdtime(id, param_obj->trig_option.trig_holdoff_time);
        }       
        break;
    }    
    default:
        ESP_LOGI(TAG, "unknown scpi command. %d", result.id);
        break;
    }
}
