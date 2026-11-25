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


#ifndef GENERIC_SCPI_H
#define GENERIC_SCPI_H

#define SCPI_DEVICE_INFO            "*IDN?"
#define SCPI_DEVICE_INDEX           ":Device:Index"

#define SCPI_WORK_RUN               ":Work:RUN"
#define SCPI_WORK_STOP              ":Work:STOP"
//0: 非同步; 1: 同步
#define SCPI_CONTROL_ENABLED        ":CONTROLenabled"
//return {RUN|STOP}
#define SCPI_WORK_STATUS            ":Work:Status?"

//0: DISABLE; 1: ENABLE
#define SCPI_REPEAT_MODE_ENABLED      ":REPEATModeEnable"
#define SCPI_REPEAT_MODE_ENABLED_GET  ":REPEATModeEnable?"

//0: DISABLE; 1: ENABLE
#define SCPI_ROLL_MODE_ENABLED      ":ROLLModeEnable"
#define SCPI_ROLL_MODE_ENABLED_GET  ":ROLLModeEnable?"

//0: DISABLE; 1: ENABLE
#define SCPI_LOOP_MODE_ENABLED      ":LOOPModeEnable"
#define SCPI_LOOP_MODE_ENABLED_GET  ":LOOPModeEnable?"

//0: DISABLE; 1: ENABLE
#define SCPI_TRANSFER_MODE_ENABLED      ":TRANSFERModeEnable"
#define SCPI_TRANSFER_MODE_ENABLED_GET  ":TRANSFERModeEnable?"

//0: DISABLE; 1: ENABLE
//no use
#define SCPI_AUTORATE_MODE_ENABLED  ":AUTORATEModeEnable"

//0: DISABLE; 1: ENABLE
#define SCPI_TRIGGER_ENABLED        ":TRIGger:Enable"
#define SCPI_TRIGGER_ENABLED_GET    ":TRIGger:Enable?"


//0: DISABLE; 1: ENABLE
//set param: <channel>,<code>
//param is a channel index
//the query command must include the channel index as a parameter.
#define SCPI_ANALOG_CHANNEL_ENABLED         ":ANALOG:CHANNEL:Enable" 
#define SCPI_ANALOG_CHANNEL_ENABLED_QUERY   ":ANALOG:CHANNEL:Enable?"


//0: DISABLE; 1: ENABLE
//set param: <channel>,<code>
//param is a channel index 
#define SCPI_DIGITAL_CHANNEL_ENABLED         ":DIGITAL:CHANNEL:Enable" 

//0: DISABLE; 1: ENABLE
//set param: <code>
#define SCPI_AUTORATE_ENABLED               ":AUTORATEModeEnable" 

#endif