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


#ifndef APP_PARAM_BUILD_H
#define APP_PARAM_BUILD_H

#include <stdint.h>
#include <stdbool.h>

#define     MAX_SCPI_PARAM_COUNT    3
#define     HORIZONTAL_GRID_NUM     10

struct scpi_param_result
{   
    int         id;
    int         param_num;
    uint64_t    param_array[MAX_SCPI_PARAM_COUNT];
};

int get_param_value_index(const uint64_t *table, uint64_t value);
bool is_control_mode();
bool is_running();
void set_device_running(bool running);
void set_device_control_mode(bool mode);
bool is_waiting_config_confirm();
void set_waiting_config_confirm(bool waiting);
void write_param_to_uart(const struct scpi_param_result *result);
int make_uart_packet_data(char *buffer, const struct scpi_param_result *result);
void write_bytes_as_uart(const char *data, int len);

void write_run_cmd();
void write_stop_cmd();
void write_param_ctrl_mode(uint64_t value);
void write_param_hori_time(int id, uint64_t value);
void write_param_hori_depth(int id, uint64_t value);
void write_param_interpolation(uint16_t interpolation);
void write_param_collect_mode(uint16_t collect_mode);
void write_param_analog_channel_enabled(int id, uint8_t ch, uint64_t value);
void write_param_analog_channel_invert(int id, uint8_t ch, uint64_t value);
void write_param_analog_channel_coupling(int id, uint8_t ch, uint64_t value);
void write_param_channel_bwlimit(int id, uint8_t ch, uint64_t value);
void write_param_analog_channel_vdiv(int id, uint8_t ch, uint64_t value);
void write_param_analog_channel_offset(int id, uint8_t ch, uint64_t value);
void write_param_channel_unit(int id, uint8_t ch, uint64_t value);
void write_param_channel_ratio(int id, uint8_t ch, uint64_t value);
void write_param_trigger_mode(int id, uint64_t value);
void write_param_trigger_channel(int id, uint64_t value);
void write_param_analog_channel_triggerlevel(int id, uint8_t ch, uint64_t value);
void write_param_trigger_type(int id, uint64_t value);
void write_param_trigger_margin(int id, uint64_t value);
void write_param_trigger_sample_index(int id, uint64_t value);
void write_param_trigger_holdtime(int id, uint64_t value);
void write_all_params_to_dstouch();

#endif
