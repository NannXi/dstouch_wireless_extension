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

#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <stdint.h>
#include <stddef.h> 
#include <stdbool.h>

#define DST_pS(n)       ((uint64_t)(n))
#define DST_n2pS(n)     ((uint64_t)(n) * (1000ULL))
#define DST_u2pS(n)     ((uint64_t)(n) * (1000ULL * 1000ULL))
#define DST_m2pS(n)     ((uint64_t)(n) * (1000ULL * 1000ULL * 1000ULL))
#define DST_SEC2pS(n)   ((uint64_t)(n) * (1000ULL * 1000ULL * 1000ULL * 1000ULL))
#define DST_MIN2pS(n)   ((uint64_t)(n) * (1000ULL * 1000ULL * 1000ULL * 1000ULL * 60ULL))
#define DST_HOU2pS(n)   ((uint64_t)(n) * (1000ULL * 1000ULL * 1000ULL * 1000ULL * 3600ULL))
#define DST_DAY2pS(n)   ((uint64_t)(n) * (1000ULL * 1000ULL * 1000ULL * 1000ULL * 86400ULL))

#define DST_Sa(n)       (n)
#define DST_K2Sa(n)     ((n) * (uint64_t)(1000ULL))
#define DST_M2Sa(n)     ((n) * (uint64_t)(1000ULL * 1000ULL))
#define DST_G2Sa(n)     ((n) * (uint64_t)(1000ULL * 1000ULL * 1000ULL))

#define DST_BYTE(n)     (n)
#define DST_K2BYTE(n)   ((n) * (uint64_t)(1024ULL))
#define DST_M2BYTE(n)   ((n) * (uint64_t)(1024ULL * 1024ULL))
#define DST_G2BYTE(n)   ((n) * (uint64_t)(1024ULL * 1024ULL * 1024ULL))

#define DST_uV(n)       ((n) * (int64_t)(1ULL))
#define DST_m2uV(n)     ((n) * (int64_t)(1000ULL))
#define DST_V2uV(n)     ((n) * (int64_t)(1000ULL * 1000ULL))
#define DST_K2uV(n)     ((n) * (int64_t)(1000ULL * 1000ULL * 1000ULL))
#define DST_uV_MAX      ((1) * (int64_t)(9223372036854775807ULL))

#define DST_Hz(n)       (n)
#define DST_K2Hz(n)     ((n) * (uint64_t)(1000ULL))
#define DST_M2Hz(n)     ((n) * (uint64_t)(1000ULL * 1000ULL))
#define DST_G2Hz(n)     ((n) * (uint64_t)(1000ULL * 1000ULL * 1000ULL))

#define DSO_VDIVS       8
#define DSO_REF_MAX     245
#define DSO_REF_MIN     10
#define ADC_REF_VOLTAGE 5.0

#define NET_DEVICE_MAX_ANALOG_PROBE_NUM     2
#define I2C_REG_MAX              0x60        


struct NetDeviceAnalogChannelOption
{
    uint16_t    enabled; 
    uint16_t    invert; 
    uint16_t    coupling; 
    uint16_t    bandwidth;   
    uint16_t    offset;
    uint16_t    trig_level;
    uint64_t    vdiv;
    uint16_t    unit;
    uint64_t    ratio; 
};


struct NetDeviceTrigOption
{
    uint16_t    trig_mode; 
    uint16_t    trig_type; 
    uint16_t    trig_channel;
    uint64_t    trig_margin;
    uint64_t    trig_position;
    uint64_t    trig_holdoff_time;
};


struct NetDeviceParam
{   
    uint64_t                        time_base;             
    uint64_t                        select_depth;
    uint16_t                        interpolation;
    uint16_t                        collect_mode;
    uint32_t                        sample_rate_divider;
    uint64_t                        max_sample_rate;   

    struct NetDeviceAnalogChannelOption analog_channel_options[NET_DEVICE_MAX_ANALOG_PROBE_NUM];
    struct NetDeviceTrigOption      trig_option;
};

struct ServerConfig
{
    char ssid[30];
    char pwd[30];
};

enum DeviceTypeId
{
    DEVICE_ID_252,
    DEVICE_ID_1012,
};

struct DeviceProfile
{   
    enum DeviceTypeId   type_id;
    const char          *name;
    const char          *pid;
    uint8_t             ref_max;
    uint8_t             ref_min;
    uint64_t            max_sample_rate;
    const uint64_t      *timebase_table;
    const uint64_t      *vdiv_table;
    const uint64_t      *depth_table;
    const uint64_t      *ratio_table;
};

struct DeviceStateInfo
{
    bool                        is_dstouch_connected;
    bool                        is_pc_conneced;
    bool                        is_control_mode;
    bool                        is_running;
    const struct DeviceProfile *profile;
};

enum i2c_error_id
{
    I2C_ERROR_NONE,
    I2C_ERROR_BYTE_LESS,
    I2C_ERROR_UNKNOWN_COMMAND,
    I2C_ERROR_DSTOUCH_FAILED, 
};

struct i2c_slave_state_t
{
    bool     transfer_running;
    uint8_t  i2c_write_value;
    uint8_t  read_addr;          
    bool     has_pending_read_addr; 
    uint32_t transfer_size;
    uint32_t sample_rate_divider;
    uint8_t  device_mode_id;
    uint32_t i2c_error_id;
    uint8_t  osc_to_esp_config_regs[I2C_REG_MAX];
    uint8_t  esp_to_osc_config_regs[I2C_REG_MAX];
    volatile uint32_t from_osc_version;    
    uint32_t from_osc_parsed_version;      
    uint64_t i2c_state_request_id;
};


#define MODEL_CODE_252           0x25
#define MODEL_CODE_1012          0x00
#define DEFAULT_DEV              DEVICE_ID_252


#endif
