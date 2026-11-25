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

#ifndef APP_NETPACKET_H
#define APP_NETPACKET_H

#include <stdint.h>
#include <stddef.h>
#include "app_types.h"

#define NET_DEVICE_CMD_PARAM_LIST           1
#define NET_DEVICE_CMD_WAVE_DATA            3
#define NET_DEVICE_CMD_SCPI                 4
#define NET_DEVICE_CMD_WORK_STOPPED         5

#define NET_DEVICE_CMD_WAVE_HEAD            6
#define NET_DEVICE_CMD_WAVE_DATA_SECTION    7
#define NET_DEVICE_CMD_WAVE_END             8
#define NET_DEVICE_CMD_ERROR                9
#define NET_DEVICE_CMD_WAVE_CANCEL          10
#define NET_DEVICE_CMD_EXIT_CTRL_MODE       11

#define NET_DEVICE_CMD_LOGIN                100
#define NET_DEVICE_CMD_LOGOUT               101
#define NET_DEVICE_CMD_HEARTBEAT            102
#define NET_DEVICE_CMD_ACK                  103
#define NET_DEVICE_CMD_HEARTBEAT_ANSWER     104

#define NET_DEVICE_CMD_INDEX_PACKET         500

#define NET_DEVICE_FIRMWARE_UPLOAD_REQUEST  600
#define NET_DEVICE_FIRMWARE_UPLOAD_PACKET   601
#define NET_DEVICE_FIRMWARE_UPLOAD_QUERY    602
#define NET_DEVICE_FIRMWARE_UPLOAD_QUERY_RESPONSE 603

#define NET_DEVICE_CMD_DISCOVER             666

#define NET_DEVICE_CONNECTION_IDLE          0
#define NET_DEVICE_CONNECTION_ONLINE        1
#define NET_DEVICE_CONNECTION_RECONNECTING  2


//#define UDP_ACK_WINDOW_NUM64

#ifdef UDP_ACK_WINDOW_NUM64
#define NET_DEVICE_UDP_ACK_WINDOW           64
#define NET_DEVICE_UDP_ACK_BYTES            8
typedef uint64_t    ack_bits_t;
#else
#define NET_DEVICE_UDP_ACK_WINDOW           32
#define NET_DEVICE_UDP_ACK_BYTES            4
typedef uint32_t    ack_bits_t;
#endif


struct DeviceDiscoverQuery
{
    uint16_t    cmd;
    uint16_t    ask_port;
};

struct DeviceDiscoverResponse
{
    uint16_t    cmd;    
    char        id[15];
    char        name[15];
    char        pid[20];
    char        ip[16];
    char        firmware_version[16];
    char        compatible_firmware_versions[128];
    uint8_t     connection_state;
    uint8_t     reconnect_remaining_seconds;
};

struct ClientLoginRequest
{
    uint16_t    cmd;
    uint64_t    key;
    uint32_t    token;
};

enum ClientLoginResult
{
    CLIENT_LOGIN_SUCCESS,
    CLIENT_LOGIN_ERROR_ONE_ONLINE,
    CLIENT_LOGIN_ERROR_WAITING_RECONNECT,
    CLIENT_LOGIN_ERROR_TOKEN_INVALID,
};

struct ClientLoginResponse
{
    uint16_t    cmd;
    int         error;
    uint32_t    token;
    uint16_t    reconnect_remaining_seconds;
};

struct DevcieParamResponse
{
    uint16_t    cmd;
    struct NetDeviceParam params;
};

struct NetDeviceWaveHeadResponse
{
    uint16_t    cmd;
    uint16_t    is_coross;
    uint16_t    en_ch_num;
    uint32_t    sample_rate_divider;
    uint64_t    bytes_num;
    uint64_t    select_depth;
    uint64_t    max_sample_rate;
};

struct NetDeviceIndexPacketResponse
{   
    uint16_t    cmd; 
    uint16_t    section_index;
    uint32_t    batch_id;
};

struct NetDevicePacketAck
{
    uint16_t    cmd;
    uint32_t    batch_id;
    uint8_t     received_sections[NET_DEVICE_UDP_ACK_BYTES];
};

#pragma pack(push, 1)
struct NetDeviceFirmwareUpdateRequest
{
    uint16_t cmd;
    uint16_t packet_num;
    uint64_t total_byte_num;
};

struct NetDeviceFirmwareUpdatePacket
{
    uint16_t cmd;
    uint16_t index;
    uint16_t bytes_num;
};

struct NetDeviceFirmwareUpdateQuery
{
    uint16_t cmd;
    uint16_t start_index;
    uint16_t end_index;
};

struct NetDeviceFirmwareUpdateQueryResponse
{
    uint16_t cmd;
    uint16_t start_index;
    uint16_t end_index;
    uint64_t success_indexs;
};
#pragma pack(pop)

#endif
