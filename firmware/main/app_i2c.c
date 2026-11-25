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

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_slave.h"
#include "include/config.h"
#include "include/app_event_define.h"
#include "include/app_internal.h"
#include "include/app_param_build.h"
#include "include/app_types.h"

#define TAG     "I2C--"

#ifdef DEVICE_C5
    #define I2C_SLAVE_SDA_IO     8
    #define I2C_SLAVE_SCL_IO     9
#else
    #define I2C_SLAVE_SDA_IO     47
    #define I2C_SLAVE_SCL_IO     48
#endif

#define I2C_SLAVE_NUM            I2C_NUM_0
#define ESP_SLAVE_ADDR           0x50

#define REG_TIMEBASE        0x09
#define REG_DEPTH           0x0A
#define REG_INTERPOLATION   0x0b
#define REG_COLLECT_MODE    0x0c
#define REG_TRIG_MODE       0x20
#define REG_TRIG_TYPE       0x21
#define REG_TRIG_CHANNEL    0x22
#define REG_TRIG_MARGIN     0x23
#define REG_TRIG_POSITION   0x24
#define REG_TRIG_HOLDOFF    0x25
#define REG_CH0_BASE        0x40    
#define REG_CH1_BASE        0x50    
#define REG_CH_OFFSET       4       
#define REG_CH_TRIGLEVEL    5       
#define REG_CH_VDIV         6       
#define REG_CH_UNIT         7       
#define REG_CH_RATIO        8       

static i2c_slave_dev_handle_t s_i2c_slave_handle = NULL;
static bool s_i2c_connected_posted = false;
static struct NetDeviceParam s_device_param = {0};

static portMUX_TYPE s_regs_lock = portMUX_INITIALIZER_UNLOCKED;

static struct i2c_slave_state_t s_i2c = {
    .transfer_running = false,
    .i2c_write_value = 0x50,
    .read_addr = 0,
    .has_pending_read_addr = false,
    .transfer_size = 0,
    .device_mode_id = 0,
    .i2c_error_id = 0,
    .osc_to_esp_config_regs = {0},
    .esp_to_osc_config_regs = {0},
    .from_osc_version = 0,
    .from_osc_parsed_version = 0,
    .i2c_state_request_id = 0,
};
 
const struct NetDeviceParam* get_i2c_dstouch_configs(){
    return &s_device_param;
}

struct i2c_slave_state_t* get_i2c_state_object(){
    return &s_i2c;
}

const struct i2c_slave_state_t* get_i2c_state(){
    return &s_i2c;
}


void i2c_set_transfer_running(bool running)
{
    s_i2c.transfer_running = running;
}

static uint64_t table_value_at(const uint64_t *table, uint8_t index)
{
    for (uint8_t i = 0; ; i++){
        if (table[i] == 0) return 0;
        if (i == index) return table[i];
    }
}

static uint16_t percent_byte_to_adc(uint8_t byte, int32_t mid, int32_t range)
{
    int32_t percent = (byte & 0x80) ? -(int32_t)(byte & 0x7F) : (int32_t)byte;
    int32_t adc = (percent * range) / 100 + mid;
    if (adc < 0) adc = 0;
    else if (adc > 255) adc = 255;
    return (uint16_t)adc;
}

static uint8_t adc_to_percent_byte(int32_t adc, int32_t mid, int32_t range)
{
    int32_t percent = (adc - mid) * 100 / range;
    if (percent < 0)
        return (uint8_t)(0x80 | (uint8_t)(-percent));
    return (uint8_t)percent;
}

void parse_i2c_regs_to_device_param()
{
    uint8_t from_osc[I2C_REG_MAX];
    portENTER_CRITICAL(&s_regs_lock);
    memcpy(from_osc, s_i2c.osc_to_esp_config_regs, sizeof(from_osc));
    s_i2c.from_osc_parsed_version = s_i2c.from_osc_version;
    portEXIT_CRITICAL(&s_regs_lock);

    const struct DeviceStateInfo *st = get_device_state();
    const int32_t mid_val = (st->profile->ref_max + st->profile->ref_min) / 2;
    const int32_t range = st->profile->ref_max - mid_val;

    s_device_param.time_base = table_value_at(st->profile->timebase_table, from_osc[REG_TIMEBASE]) * HORIZONTAL_GRID_NUM;
    s_device_param.select_depth = table_value_at(st->profile->depth_table, from_osc[REG_DEPTH]);
    /* Host and instrument: 0=linear, 1=sine. */
    s_device_param.interpolation = from_osc[REG_INTERPOLATION];
    s_device_param.collect_mode = from_osc[REG_COLLECT_MODE];

    int en_channel_num = 0;
    for (int ch = 0; ch < NET_DEVICE_MAX_ANALOG_PROBE_NUM; ch++){
        const uint8_t base = (ch == 0) ? REG_CH0_BASE : REG_CH1_BASE;
        struct NetDeviceAnalogChannelOption *opt = &s_device_param.analog_channel_options[ch];
        opt->enabled    = from_osc[base + 0];
        opt->invert     = from_osc[base + 1];
        opt->coupling   = from_osc[base + 2];
        opt->bandwidth  = from_osc[base + 3];
        opt->offset     = percent_byte_to_adc(from_osc[base + REG_CH_OFFSET], mid_val, range);
        opt->trig_level = percent_byte_to_adc(from_osc[base + REG_CH_TRIGLEVEL], mid_val, range);
        opt->vdiv       = table_value_at(st->profile->vdiv_table, from_osc[base + REG_CH_VDIV]);
        opt->unit       = from_osc[base + REG_CH_UNIT] ? 0 : 1;
        opt->ratio      = table_value_at(st->profile->ratio_table, from_osc[base + REG_CH_RATIO]);
        if (opt->enabled) en_channel_num++;
    }

    struct NetDeviceTrigOption *trig = &s_device_param.trig_option;
    trig->trig_mode    = from_osc[REG_TRIG_MODE];
    trig->trig_type    = from_osc[REG_TRIG_TYPE];
    trig->trig_channel = from_osc[REG_TRIG_CHANNEL];
    trig->trig_margin  = from_osc[REG_TRIG_MARGIN];

    uint64_t limit_samples = s_device_param.select_depth / ((en_channel_num > 0) ? en_channel_num : 1);
    trig->trig_position = (uint64_t)from_osc[REG_TRIG_POSITION] * limit_samples / 100;

    trig->trig_holdoff_time = ((uint64_t)from_osc[REG_TRIG_HOLDOFF] << 24) * 1000000ULL / 115ULL;

    /*
    ESP_LOGI(TAG, "parse configs: timebase idx:%u, depth idx:%u, trig_mode:%u, trig_type:%u, trig_pos raw:%u%% -> %llu samples, holdoff raw:0x%02X, en_ch:%d",
             from_osc[REG_TIMEBASE], from_osc[REG_DEPTH], trig->trig_mode, trig->trig_type,
             from_osc[REG_TRIG_POSITION], (unsigned long long)trig->trig_position,
             from_osc[REG_TRIG_HOLDOFF], en_channel_num);
    */

    ESP_LOGI(TAG, "print params from DSTouch begin");

    ESP_LOGI(TAG, "timebase:%llu, depth:%llu",
        s_device_param.time_base, s_device_param.select_depth);

    for (int ch = 0; ch < NET_DEVICE_MAX_ANALOG_PROBE_NUM; ch++)
    {
        const struct NetDeviceAnalogChannelOption *opt = &s_device_param.analog_channel_options[ch];

        ESP_LOGI(TAG, 
            "channel %d, enabled:%hu, invert:%lu, coupling:%lu, bandwidth:%lu, offset:%lu, trig_level:%lu, vdiv:%llu, unit:%lu, ratio:%llu",
            ch,
            opt->enabled,
            opt->invert,
            opt->coupling,
            opt->bandwidth,
            opt->offset,
            opt->trig_level,
            opt->vdiv,
            opt->unit,
            opt->ratio
        );
    }

    ESP_LOGI(TAG,
        "trig_mode:%hu, trigger options, type:%hu, channel:%hu, margin:%llu, position:%llu, holdoff_time:%llu",
        trig->trig_mode,
        trig->trig_type,
        trig->trig_channel,
        trig->trig_margin,
        trig->trig_position,
        trig->trig_holdoff_time
    );

    ESP_LOGI(TAG, "print params from DSTouch end");
}

void build_device_param_to_i2c_regs()
{
    const struct NetDeviceParam *param = get_device_params();
    const struct DeviceStateInfo *st = get_device_state();
    const int32_t mid_val = (st->profile->ref_max + st->profile->ref_min) / 2;
    const int32_t range = st->profile->ref_max - mid_val;

    bool regs_unparsed = false;
    uint32_t cur_version = 0;
    portENTER_CRITICAL(&s_regs_lock);
    regs_unparsed = (s_i2c.from_osc_version != s_i2c.from_osc_parsed_version);
    cur_version = s_i2c.from_osc_version;
    portEXIT_CRITICAL(&s_regs_lock);
    if (regs_unparsed){
        ESP_LOGW(TAG, "osc panel regs updated (v%lu) but not parsed yet, build with local params.",
                 (unsigned long)cur_version);
    }

    uint8_t to_osc[I2C_REG_MAX] = {0};

    to_osc[REG_TIMEBASE] = (uint8_t)get_param_value_index(st->profile->timebase_table, param->time_base / HORIZONTAL_GRID_NUM);
    to_osc[REG_DEPTH] = (uint8_t)get_param_value_index(st->profile->depth_table, param->select_depth);
    to_osc[REG_INTERPOLATION] = (uint8_t)param->interpolation;
    to_osc[REG_COLLECT_MODE] = (uint8_t)param->collect_mode;

    int en_channel_num = 0;
    for (int ch = 0; ch < NET_DEVICE_MAX_ANALOG_PROBE_NUM; ch++){
        const uint8_t base = (ch == 0) ? REG_CH0_BASE : REG_CH1_BASE;
        const struct NetDeviceAnalogChannelOption *opt = &param->analog_channel_options[ch];
        to_osc[base + 0] = opt->enabled;
        to_osc[base + 1] = opt->invert;
        to_osc[base + 2] = opt->coupling;
        to_osc[base + 3] = opt->bandwidth;
        to_osc[base + REG_CH_OFFSET]    = adc_to_percent_byte(opt->offset, mid_val, range);
        to_osc[base + REG_CH_TRIGLEVEL] = adc_to_percent_byte(opt->trig_level, mid_val, range);
        to_osc[base + REG_CH_VDIV]      = (uint8_t)get_param_value_index(st->profile->vdiv_table, opt->vdiv);
        to_osc[base + REG_CH_UNIT]      = opt->unit ? 0 : 1;
        to_osc[base + REG_CH_RATIO]     = (uint8_t)get_param_value_index(st->profile->ratio_table, opt->ratio);
        if (opt->enabled) en_channel_num++;
    }

    to_osc[REG_TRIG_MODE]    = param->trig_option.trig_mode;
    to_osc[REG_TRIG_TYPE]    = param->trig_option.trig_type;
    to_osc[REG_TRIG_CHANNEL] = param->trig_option.trig_channel;
    to_osc[REG_TRIG_MARGIN]  = (uint8_t)(param->trig_option.trig_margin & 0x0F);

    uint64_t limit_samples = param->select_depth / ((en_channel_num > 0) ? en_channel_num : 1);
    uint8_t trig_pos_percent = (uint8_t)(param->trig_option.trig_position * 100 / limit_samples);
    to_osc[REG_TRIG_POSITION] = trig_pos_percent;

    to_osc[REG_TRIG_HOLDOFF] = (uint8_t)((param->trig_option.trig_holdoff_time * 115ULL / 1000000ULL) >> 24);

    ESP_LOGI(TAG, "=== Sync NVS to I2C Registers ====");
    ESP_LOGI(TAG, "From NVS/param: trig_position=%llu samples, Limit samples:%llu",
             (unsigned long long)param->trig_option.trig_position,
             (unsigned long long)limit_samples);
    ESP_LOGI(TAG, "Calculated Trig pos percent:%u%% -> Write I2C addr 0x24", 
             trig_pos_percent);
    ESP_LOGI(TAG, "Global parameters:");
    ESP_LOGI(TAG, "  Timebase idx:%u, Depth idx:%u",
             to_osc[REG_TIMEBASE], to_osc[REG_DEPTH]);
    ESP_LOGI(TAG, "  Trig mode:%u, Trig type:%u, Trig channel:%u, Trig margin:%u", 
             to_osc[REG_TRIG_MODE], to_osc[REG_TRIG_TYPE],
             to_osc[REG_TRIG_CHANNEL], to_osc[REG_TRIG_MARGIN]);
    ESP_LOGI(TAG, "  Trig position:%u%%, Trig holdoff:0x%02X",
             trig_pos_percent, to_osc[REG_TRIG_HOLDOFF]);
    ESP_LOGI(TAG, "Channel 0 registers (base 0x40):");
    ESP_LOGI(TAG, "  enabled=%u, invert=%u, coupling=%u, bandwidth=%u",
             to_osc[REG_CH0_BASE+0], to_osc[REG_CH0_BASE+1],
             to_osc[REG_CH0_BASE+2], to_osc[REG_CH0_BASE+3]);
    ESP_LOGI(TAG, "  offset=%u, trig_level=%u, vdiv_idx=%u, unit=%u, ratio_idx=%u",
             to_osc[REG_CH0_BASE+REG_CH_OFFSET],
             to_osc[REG_CH0_BASE+REG_CH_TRIGLEVEL],
             to_osc[REG_CH0_BASE+REG_CH_VDIV],
             to_osc[REG_CH0_BASE+REG_CH_UNIT],
             to_osc[REG_CH0_BASE+REG_CH_RATIO]);
    ESP_LOGI(TAG, "Channel 1 registers (base 0x50):");
    ESP_LOGI(TAG, "  enabled=%u, invert=%u, coupling=%u, bandwidth=%u",
             to_osc[REG_CH1_BASE+0], to_osc[REG_CH1_BASE+1],
             to_osc[REG_CH1_BASE+2], to_osc[REG_CH1_BASE+3]);
    ESP_LOGI(TAG, "  offset=%u, trig_level=%u, vdiv_idx=%u, unit=%u, ratio_idx=%u",
             to_osc[REG_CH1_BASE+REG_CH_OFFSET],
             to_osc[REG_CH1_BASE+REG_CH_TRIGLEVEL],
             to_osc[REG_CH1_BASE+REG_CH_VDIV],
             to_osc[REG_CH1_BASE+REG_CH_UNIT],
             to_osc[REG_CH1_BASE+REG_CH_RATIO]);
    ESP_LOGI(TAG, "===============================");

    portENTER_CRITICAL(&s_regs_lock);
    memcpy(s_i2c.esp_to_osc_config_regs, to_osc, sizeof(to_osc));
    portEXIT_CRITICAL(&s_regs_lock);
}

/* Event posting handles ISR yields; callbacks need no additional yield request. */
static bool IRAM_ATTR i2c_slave_receive_cb(i2c_slave_dev_handle_t i2c_slave,
                                    const i2c_slave_rx_done_event_data_t *evt_data, void *arg)
{
    if (evt_data->length < 2) {
        if (evt_data->length == 1) {
            s_i2c.read_addr = evt_data->buffer[0];
            s_i2c.has_pending_read_addr = true;
        }
        return false;
    }

    uint8_t start_reg = evt_data->buffer[0];
    uint8_t data_cnt = evt_data->length - 1;

    if (start_reg < I2C_REG_MAX) {
        uint8_t copy_cnt = data_cnt;
        if (start_reg + copy_cnt > I2C_REG_MAX) {
            copy_cnt = I2C_REG_MAX - start_reg;
        }
        memcpy(&s_i2c.osc_to_esp_config_regs[start_reg], &evt_data->buffer[1], copy_cnt);
    }

    if (start_reg >= REG_TIMEBASE && data_cnt > 0){
        s_i2c.from_osc_version++;
    }

    switch (start_reg)
    {
    case 0x00:
        {
            s_i2c.device_mode_id = s_i2c.osc_to_esp_config_regs[0];
            post_app_event_from_isr(EVENT_DEVICE_MODEL_READY);
        }
        break;
    case 0x02:
        {
            if (data_cnt < 4){
                s_i2c.i2c_error_id = I2C_ERROR_BYTE_LESS;
                post_app_event_from_isr(EVENT_I2C_ERROR);
                return false;
            }
            s_i2c.transfer_size = ((uint32_t)s_i2c.osc_to_esp_config_regs[2] << 24) |
                                          ((uint32_t)s_i2c.osc_to_esp_config_regs[3] << 16) |
                                          ((uint32_t)s_i2c.osc_to_esp_config_regs[4] << 8)  |
                                          (uint32_t)s_i2c.osc_to_esp_config_regs[5];
            /* A contiguous write from 0x02 may also include the divider at 0x06-0x08. */
            if (data_cnt >= 7) {
                s_i2c.sample_rate_divider =
                    ((uint32_t)s_i2c.osc_to_esp_config_regs[6] << 16) |
                    ((uint32_t)s_i2c.osc_to_esp_config_regs[7] << 8) |
                    (uint32_t)s_i2c.osc_to_esp_config_regs[8];

                post_app_event_from_isr(EVENT_SAMPLE_RATE_DIVIDER_UPDATED);
            }
        }
        break;
    case 0x01:
        {
            uint8_t ctrl_val = s_i2c.osc_to_esp_config_regs[1];
            switch (ctrl_val)
            {
            case 0x55:
                {
                    if (!s_i2c.transfer_running){
                        post_app_event_from_isr(EVENT_WAVE_FRAME_READY);
                    }                
                }
                break;
            case 0xAA:
                {
                    if (s_i2c.transfer_running){
                        post_app_event_from_isr(EVENT_WAVE_FRAME_STOP);
                    }
                }
                break;
            case 0xF0:
                {
                    if (!s_i2c.transfer_running){
                        if (!is_control_mode()){
                            post_app_event_from_isr(EVENT_OSC_READ_CONFIG_COMLETE);
                        }
                        else{
                            post_app_event_from_isr(EVENT_OSC_CONFIG_CONFIRMED);
                        }
                    }
                }
                break;
            case 0xF5:
                {
                    if (!s_i2c.transfer_running){
                        s_i2c.i2c_error_id = I2C_ERROR_DSTOUCH_FAILED;
                        post_app_event_from_isr(EVENT_I2C_ERROR);
                    }
                }
                break;
            case 0xF8:
                {
                    post_app_event_from_isr(EVENT_OSC_EXIT_CONTROL_MODE);
                }
                break;
            default:
                break;
            }
        }
        break;
    case 0x09:   
    case 0x20:   
    case 0x40:   
    case 0x50:  
        break;
    default:
        s_i2c.i2c_error_id = I2C_ERROR_UNKNOWN_COMMAND;
        post_app_event_from_isr(EVENT_I2C_ERROR);
        break;
    }
  
    return false;
}

static uint32_t IRAM_ATTR get_i2c_config_read_length_bytes(uint8_t register_address)
{
    if (register_address == REG_TIMEBASE) {
        return (uint32_t)(REG_COLLECT_MODE  - REG_TIMEBASE + 1U);
    }

    if (register_address == REG_TRIG_MODE) {
        return (uint32_t)(REG_TRIG_HOLDOFF - REG_TRIG_MODE + 1U);
    }

    if (register_address == REG_CH0_BASE) {
        return (uint32_t)(REG_CH_RATIO + 1U);
    }

    if (register_address == REG_CH1_BASE) {
        return (uint32_t)(REG_CH_RATIO + 1U);
    }

    return 0U;
}

static bool IRAM_ATTR i2c_slave_request_cb(i2c_slave_dev_handle_t i2c_slave, 
                                const i2c_slave_request_event_data_t *evt_data, void *arg)
{
    uint32_t write_len = 0;
    s_i2c.i2c_state_request_id++;

    bool is_config_read = s_i2c.has_pending_read_addr && (s_i2c.read_addr != 0x00);
    uint8_t pending_read_addr = s_i2c.read_addr;
    s_i2c.has_pending_read_addr = false;

    if (is_config_read) {
        const uint32_t read_length_bytes = get_i2c_config_read_length_bytes(pending_read_addr);
        if (read_length_bytes > 0U) {
            i2c_slave_write(i2c_slave, &s_i2c.esp_to_osc_config_regs[pending_read_addr],
                            read_length_bytes, &write_len, 0);
        } else {
            s_i2c.i2c_error_id = I2C_ERROR_UNKNOWN_COMMAND;
            post_app_event_from_isr(EVENT_I2C_ERROR);
            i2c_slave_write(i2c_slave, &s_i2c.i2c_write_value, 1, &write_len, 0);
        }
    } else {
        i2c_slave_write(i2c_slave, &s_i2c.i2c_write_value, 1, &write_len, 0);
    }

    if (!s_i2c_connected_posted){
        s_i2c_connected_posted = true;
        post_app_event_from_isr(EVENT_DSTOUCH_CONNECTED);
    }
    
    return false;
}

void reset_i2c_connected_state()
{
    s_i2c_connected_posted = false;
}


void app_i2c_init(void)
{
    ESP_LOGI(TAG, "the default value of i2c: 0x%X", s_i2c.i2c_write_value);

    s_i2c.i2c_write_value = 0x50;
    
    i2c_slave_config_t i2c_slv_config = {
        .i2c_port = I2C_SLAVE_NUM,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .sda_io_num = I2C_SLAVE_SDA_IO,
        .scl_io_num = I2C_SLAVE_SCL_IO,
        .slave_addr = ESP_SLAVE_ADDR,
        .addr_bit_len = I2C_ADDR_BIT_LEN_7,
        .send_buf_depth = 128,
        .receive_buf_depth = 128,
        .intr_priority = 2, 
        .flags.enable_internal_pullup = 1,
        .flags.allow_pd = 0,
    };

    ESP_ERROR_CHECK(i2c_new_slave_device(&i2c_slv_config, &s_i2c_slave_handle));

    i2c_slave_event_callbacks_t cbs = {
        .on_receive = i2c_slave_receive_cb,
        .on_request = i2c_slave_request_cb,
    };
    ESP_ERROR_CHECK(i2c_slave_register_event_callbacks(s_i2c_slave_handle, &cbs, NULL));
}

void app_i2c_deinit(void)
{
    if (s_i2c_slave_handle == NULL) return;

    esp_err_t error = i2c_del_slave_device(s_i2c_slave_handle);
    if (error == ESP_OK) {
        s_i2c_slave_handle = NULL;
        ESP_LOGI(TAG, "I2C service stopped for firmware update.");
    }
    else {
        ESP_LOGE(TAG, "failed to stop I2C service: %s", esp_err_to_name(error));
    }
}
