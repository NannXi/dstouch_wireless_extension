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


#ifndef APP_INTERNAL_H
#define APP_INTERNAL_H

#include <stdint.h>
#include <stddef.h> 
#include <stdbool.h>
#include "app_types.h"
#include "app_event_define.h"

#define MAX_UDP_PACKET_SZIZE    1470

typedef void(*DELAY_CALL)();

void app_device_run();
bool app_has_connected_pc();
bool save_firmware_reconnect_token();
uint8_t get_net_connection_state();
uint8_t get_net_reconnect_remaining_seconds();

void app_i2c_init();
void app_i2c_deinit();
void app_qspi_init();
void app_qspi_deinit();
void app_uart_init();
void app_uart_deinit();
void dso_control_init();
void dso_control_prepare_for_restart();
void app_key_init();
void app_led_init();
void app_delay_call(DELAY_CALL cb, int ms);
void app_async_send_command(unsigned short cmd);

const struct NetDeviceParam* get_device_params();
struct NetDeviceParam* get_device_params_object();
struct ServerConfig* get_server_config_object();
void update_device_param_from_dstouch();
void parse_i2c_regs_to_device_param();
void build_device_param_to_i2c_regs();

bool send_data_to_client_with_ack(unsigned short cmd, const char *data, int len);
bool send_data_to_client(const char *data, int len);
bool send_command_to_client_with_ack(unsigned short cmd);
bool waiting_for_all_ack_complete();
bool app_is_can_send_new_packet();

void udp_packet_dispatch(unsigned short cmd, const char *data, int len);
void send_device_params_to_client();
void send_demo_wave_to_client();
void init_scpi_command_table();
void scpi_execute_case(const char *scpi, int len);
void print_current_time(const char *tag); 

void post_app_event(int event_id);
void IRAM_ATTR post_app_event_from_isr(int event_id);
void add_event_callback(app_event_callback callback);
void remove_event_callback(app_event_callback callback);

void save_device_params();
void save_server_config(); 

void dns_server_start(void *ap_netif);
void dns_server_stop();

void app_wifi_service_start();
void app_wifi_service_stop();
void app_wifi_clear_cache();

void app_udp_server_start();
void firmware_update_handle_request(const char *data, int len);
void firmware_update_handle_packet(const char *data, int len);
void firmware_update_handle_query(const char *data, int len);
void firmware_update_reset(void);

void app_config_service_start();
void app_config_service_stop();

void app_udp_discover_start();

int app_wifi_start();
void app_wifi_stop();
bool init_wifi_module();

struct DeviceStateInfo* get_device_state_object();
const struct DeviceStateInfo* get_device_state();

int uart_sendData(const char *logName, const void *data, size_t len);
int uart_send_init_cmd(void);   
int uart_send_progress(uint8_t percent); 
int uart_send_error_cmd(void);   
int uart_send_done_cmd(void); 
int uart_send_write_config_to_osc_cmd(void);
int uart_send_read_config_from_osc_cmd(void);
int uart_send_transfer_request_cmd(void);
int uart_send_ctrl_mode_cmd(uint8_t mode);
int uart_send_run_cmd(void);
int uart_send_stop_cmd(void);

void i2c_update_pc_state(bool is_connected);
void i2c_set_transfer_running(bool running);
struct i2c_slave_state_t* get_i2c_state_object();
const struct i2c_slave_state_t* get_i2c_state();
void reset_i2c_connected_state();
const struct NetDeviceParam* get_i2c_dstouch_configs();
bool is_pc_connected();

uint32_t qspi_read_wave(uint8_t *buf, uint32_t depth_bytes);

void app_select_device(enum DeviceTypeId id);

#endif
