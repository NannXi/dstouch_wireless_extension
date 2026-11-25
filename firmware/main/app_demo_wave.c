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


#include "include/config.h"

#ifdef DEMO_WAVE

#include <inttypes.h>
#include <string.h>
#include <stdlib.h>      // malloc/free
#include <math.h>        // sin/M_PI
#include "esp_log.h"    // ESP_LOG
#include "esp_timer.h"  // esp_timer_get_time
#include "freertos/FreeRTOS.h"
#include "freertos/task.h" // vTaskDelete
#include "app_internal.h"
#include "app_netpacket.h"
#include "app_types.h"


#define TAG          "Demo-wave"

void _generate_fake_sine_wave(
    uint8_t *buf,
    uint32_t sample_count,
    int cycles,
    uint8_t high,
    uint8_t low
)
{
    double amplitude = (high - low) / 2.0;
    double offset = (high + low) / 2.0;

    for (uint32_t i = 0; i < sample_count; i++) {
        double pos = (double)i / (sample_count - 1) * cycles;
        double angle = pos * 2.0 * M_PI;
        double value = amplitude * sin(angle) + offset;
        *buf++ = (uint8_t)value;
    }
}

void calc_wave_adc_high_low(int offset, double vidiv_scale, int *out_high, int *out_low)
{ 
    int ref_max = 245;
    int ref_min = 10;

    double adc_sp = (ref_max - ref_min) / 8.0;
    double adc_per = adc_sp * vidiv_scale / 2;

    *out_high = offset + adc_per;
    *out_low = offset - adc_per;
}


void send_demo_wave_to_client()
{
    ESP_LOGI(TAG, "启动发数据任务");

    const struct NetDeviceParam *dev_param = get_device_params();
        uint64_t base_packet_samples = DST_K2Sa(40);
        
        uint8_t *data_buffer = (uint8_t*)malloc(base_packet_samples * 2);
        if(!data_buffer){
            ESP_LOGI(TAG, "波形数据内存申请失败");
            return;
        }

        int64_t start_time = esp_timer_get_time();
        uint8_t *buffer = data_buffer;
        for (int i=0; i<2; i++)
        {
            int high = 0;
            int low = 0;
            //float offset_volt = dev_param->analog_channel_options[i].offset * (ADC_REF_VOLTAGE / 255.0f);
            float vdiv_volt   = dev_param->analog_channel_options[i].vdiv / 1000000.0f; // uV → V
            calc_wave_adc_high_low(
                dev_param->analog_channel_options[i].offset, 
                vdiv_volt, 
                &high,
                 &low);
            ESP_LOGE(TAG, "high:%d; low:%d, ch:%d",high, low, i);
            //ESP_LOGE(TAG, "offset_volt:%f;  vdiv_volt:%f", offset_volt,  vdiv_volt);
            _generate_fake_sine_wave(buffer, base_packet_samples, 4, high, low);
            buffer += base_packet_samples;
        }
 
        int64_t end_time = esp_timer_get_time();
        int64_t wave_gen_cost_us = end_time - start_time;  // 总耗时（微秒）
        double wave_gen_cost_ms = wave_gen_cost_us / 1000.0; // 转换为毫秒，更易读
        ESP_LOGI(TAG, "波形数据生成完成 | 总采样数：%llu | 生成耗时：%lld 微秒 (%.2f 毫秒)",
                 base_packet_samples, wave_gen_cost_us, wave_gen_cost_ms);


        struct NetDeviceWaveHeadResponse head;
        head.cmd = NET_DEVICE_CMD_WAVE_HEAD;
        head.is_coross = 0;
        head.bytes_num = dev_param->select_depth * 2;

        bool is_send_success = send_data_to_client_with_ack(NET_DEVICE_CMD_WAVE_HEAD, (const char*)&head, 
                                            sizeof(struct NetDeviceWaveHeadResponse));

        int send_times = dev_param->select_depth / 2 / base_packet_samples;
        ESP_LOGI(TAG, "to send times:%d", send_times);
        if (send_times == 0){
            send_times = 1;
        }
         
        for (int ch=0; ch<2 && is_send_success; ch++)
        {
            for (int i=0; i<send_times; i++){                 
                char *section_src = (const char*)data_buffer + ch * base_packet_samples;

                if (!send_data_to_client_with_ack(NET_DEVICE_CMD_WAVE_DATA_SECTION, 
                                section_src, base_packet_samples)){
                    ESP_LOGE(TAG, "ERROR: failed to send wave data.");
                    is_send_success = false;
                    break;
                }
            }
        }

        if (is_send_success){
            send_command_to_client_with_ack(NET_DEVICE_CMD_WAVE_END);
            waiting_for_all_ack_complete();
        }
 
        int64_t transfer_time = esp_timer_get_time();
        int64_t transfer_cost_us = transfer_time - end_time ;  // 总耗时（微秒）
        double transfer_cost_ms = transfer_cost_us / 1000.0; // 转换为毫秒，更易读
        ESP_LOGI(TAG, "transfer_cost_ms：(%.2f 毫秒)",
                transfer_cost_ms);

       free(data_buffer);
} 

#endif