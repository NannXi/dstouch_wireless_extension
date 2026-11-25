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

#ifndef SCPI_ID_DEFINE_H
#define SCPI_ID_DEFINE_H

//=============================================
//  tai.c 没有
//=============================================

#define SET_ID_DEVICE_INFO                          1                 //"*IDN?"
#define SET_ID_DEVICE_INDEX                         2                 //":Device:Index"

#define SET_ID_CTRL_MODE                            0x04              //":CtrlMode"  0非同步/1同步

#define SET_ID_WORK_RUN                             0x08              //":Work:RUN"
#define SET_ID_WORK_STOP                            0x100             // Internal dispatch only; UART: FF 08 00 00

#define SET_ID_WORK_STATUS                          0x00              //":Work:Status?"


//=============================================
//  Basic Commands (基础指令)
//=============================================

#define SET_ID_HORI_TIME                           0x09              //":SAMPLEtime"

#define SET_ID_HORI_DEPTH                          0x0a              //":STORAGEdepth"

#define SET_ID_REPEAT_MODE_ENABLED                  6              //":REPEATModeEnable"

#define SET_ID_ROLL_MODE_ENABLED                    8              //":ROLLModeEnable"
                    
#define SET_ID_LOOP_MODE_ENABLED                   10              //":LOOPModeEnable"

#define SET_ID_TRANSFER_MODE_ENABLED               0x101          // Internal dispatch only; command not enabled

#define SET_ID_AUTORATE_ENABLED                    19              //":AUTORATEModeEnable" 

// Parameter dispatch IDs match UART command IDs and I2C register addresses.
#define SET_ID_INTERPOLATION                       0x0b            //":Interpolation"
#define SET_ID_COLLECT_MODE                        0x0c            //":COLLECTmode"

#define SET_ID_ZERO_FLAG                           36              //":ZEROflag"

#define SET_ID_ZERO_COMB_FGAIN_FLAG                37              //":ZEROcombFgainFlag"

#define SET_ID_ZERO_COMB_FLAG                      38              //":ZEROcombFlag"

#define SET_ID_ZERO_CTRL                           39              //":ZEROctrl"

#define SET_ID_ANALOG_SAMPLE_RATE                  41              //":ANALOG:SAMPLE:Rate" 

#define SET_ID_DIGITAL_SAMPLE_RATE                 42              //":DIGITAL:SAMPLE:Rate" 

#define SET_ID_ANALOG_SAMPLE_DEPTH                 43              //":ANALOG:SAMPLE:Depth" 

#define SET_ID_DIGITAL_SAMPLE_DEPTH                44              //":DIGITAL:SAMPLE:Depth"

//=============================================
//  Trigger Related (触发相关)
//=============================================

#define SET_ID_TRIGGER_MODE                        0x20              //":TRIGger:Mode"

#define SET_ID_TRIGGER_TYPE                        0x21              //":TRIGger:Type"

#define SET_ID_TRIGGER_CHANNEL                     0x22              //":TRIGger:Channel"

#define SET_ID_TRIGGER_MARGIN                      0x23              //":TRIGger:Margin"

#define SET_ID_TRIGGER_SAMPLE_INDEX                0x24              //":TRIGger:SAMPLEindex"

#define SET_ID_TRIGGER_HOLDTIME                    0x25              //":TRIGger:HOLDtime"

#define SET_ID_ANALOG_CHANNEL_TRIGGERLEVEL         0x45              //":ANALOG:CHANNEL:TRIGGERlevel"

#define SET_ID_TRIGGER_ENABLED                     14              //":TRIGger:Enable"

#define SET_ID_TRIG_PULSE_WIDTH                    45              //":TRIGger:PULSEtime"

//=============================================
//  Channel Related (通道相关)
//=============================================

#define SET_ID_ANALOG_CHANNEL_ENABLED              0x40              //":ANALOG:CHANNEL:Enable" 

#define SET_ID_ANALOG_CHANNEL_INVERT               0x41              //":ANALOG:CHANNEL:Invert" 

#define SET_ID_ANALOG_CHANNEL_COUPLING             0x42              //":ANALOG:CHANNEL:Coupling"

#define SET_ID_CHANNEL_BWLIMIT                     0x43              //":ANALOG:CHANNEL:BWlimit"

#define SET_ID_ANALOG_CHANNEL_OFFSET               0x44              //":ANALOG:CHANNEL:Offset"

#define SET_ID_ANALOG_CHANNEL_VDIV                 0x46              //":ANALOG:CHANNEL:Vdiv"

#define SET_ID_CHANNEL_UNIT                        0x47              //":DIGITAL:CHANNEL:Enable"

#define SET_ID_CHANNEL_RATIO                       0x48              //":DIGITAL:Threshold" 

#endif
