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


#ifndef APP_EVENT_DEFINE_H
#define APP_EVENT_DEFINE_H

enum APP_EVENT
{
    EVENT_PC_CONNECT,
    EVENT_PC_DECONNECT,
    EVENT_WIFI_CONNECT,
    EVENT_WIFI_DECONNECT,
    EVENT_WAVE_FRAME_READY,
    EVENT_WAVE_FRAME_STOP,
    EVENT_ENTER_CONFIG_MODE,
    EVENT_DEVICE_MODEL_READY,
    EVENT_I2C_ERROR,
    EVENT_DSTOUCH_CONNECTED,
    EVENT_OSC_READ_CONFIG_COMLETE,
    EVENT_OSC_CONFIG_CONFIRMED,
    EVENT_OSC_EXIT_CONTROL_MODE,
    EVENT_SAMPLE_RATE_DIVIDER_UPDATED,
};

typedef void (*app_event_callback)(int event_id);

void add_event_callback(app_event_callback cb);
void post_app_event(int event_id);

#endif
