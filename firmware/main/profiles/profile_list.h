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


#ifndef PROFILE_LIST_H
#define PROFILE_LIST_H

#include "param_value_table.h"

static const struct DeviceProfile s_all_device_profile_list[] = {
    {
        DEVICE_ID_252,
        "DS4T252",
        "0x0000000333388888",
        245,
        10,
        200000000ULL,
        TIMEBASE_TABLE_252,
        VDIV_TABLE_252,
        DEPTH_TABLE_252,
        RATIO_TABLE,
    },
    {
        DEVICE_ID_1012,
        "DS4T1012",
        "0x0000000333388889",
        245,
        10,
        1000000000ULL,
        TIMEBASE_TABLE_1012,
        VDIV_TABLE_1012,
        DEPTH_TABLE_1012,
        RATIO_TABLE,
    },
};


static const struct DeviceProfile* FindDeviceProfile(enum DeviceTypeId type_id)
{
    int num = sizeof(s_all_device_profile_list) / sizeof(s_all_device_profile_list[0]);

    for (int i=0; i<num; i++){
        if (s_all_device_profile_list[i].type_id == type_id){
            return &s_all_device_profile_list[i];
        }
    }

    return NULL;
}

#endif