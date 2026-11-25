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


#include "esp_log.h"
#include "include/app_netpacket.h"
#include "include/app_internal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include "include/config.h"

#define TAG         "UDP_Dispatch"

int parse_and_execut_scpi_command(const char *scpi, int len); 
 

void udp_packet_dispatch(unsigned short cmd, const char *data, int len)
{
    switch (cmd)
    {
    case NET_DEVICE_CMD_PARAM_LIST: 
        ESP_LOGI(TAG, "command: NET_DEVICE_CMD_PARAM_LIST");
        send_device_params_to_client();
        break;
    case NET_DEVICE_CMD_SCPI:
#ifdef DEMO_WAVE
        parse_and_execut_scpi_command(data + 2,len - 2);
#else
        scpi_execute_case(data + 2,len - 2);
#endif
        break;    
    default:
        ESP_LOGE(TAG, "ERROR: unknown command of client:%d.", cmd);
        break;
    }
}

#ifdef DEMO_WAVE
int parse_and_execut_scpi_command(const char *scpi, int len)
{ 
    char cmd[64] = {0};

    int copy_len = len < sizeof(cmd) - 1 ? len : sizeof(cmd) - 1;
    memcpy(cmd, scpi, copy_len);
    cmd[copy_len] = '\0'; 

    if (strstr(cmd, ":STOP") != NULL) {        
       // ESP_LOGI(TAG, "SCPI:RUN 执行，不返回任何包");
    } 
    else if (strstr(cmd, ":RUN") != NULL) {

        ESP_LOGI(TAG, "SCPI:RUN 执行，准备波形包");

        send_demo_wave_to_client();
    }
    else {
        ESP_LOGI(TAG, "未识别scpi, %s", cmd);
    }
 
    return 1;
}
#endif
