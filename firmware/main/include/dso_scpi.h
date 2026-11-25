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

/*
Each command must be followed by a line break as an end marker, for example:
:TRIGger:POSITION 1\n
Similarly, the query return value should also use a line break as the end marker.
XXX_GET not with any param, XXX_QUERY used a param.
*/

#ifndef HAL_ANALOG_SCPI_H
#define HAL_ANALOG_SCPI_H

#include "generic_scpi.h"

//set param: <position>
//the parameter is a sample index.
#define SCPI_TRIGGER_SAMPLE_INDEX       ":TRIGger:SAMPLEindex"

//0: AUTO; 1:NORMAL
//set param: <code>
#define SCPI_TRIGGER_MODE           ":TRIGger:Mode"

//channelType: 0:digital; 1:analog
//set param: <channel>,<channelType>
//param is a channel index.
#define SCPI_TRIGGER_CHANNEL        ":TRIGger:Channel"

//0: Rising Edge; 1:Falling Edge
//set param: <code>
#define SCPI_TRIGGER_TYPE           ":TRIGger:Type"

//set param: <time value>
//the time value is in picoseconds.
#define SCPI_TRIGGER_HOLDTIME       ":TRIGger:HOLDtime"

//set param: <value>
//the parameter is a percentage.
#define SCPI_TRIGGER_MARGIN         ":TRIGger:Margin"

//set param: <value>
#define SCPI_HORI_DEPTH             ":STORAGEdepth"

//set param: timebase * hdiv
#define SCPI_HORI_TIME              ":SAMPLEtime"

//0: linear; 1: sine. The first parameter is ignored (global setting).
//set param: <placeholder>,<code>
#define SCPI_INTERPOLATION          ":Interpolation"

//0: realtime; 1: single. The first parameter is ignored (global setting).
//set param: <placeholder>,<code>
#define SCPI_COLLECT_MODE           ":COLLECTmode"

//0:Full Bandwidth; 1:20MHz
//set param: <channel>,<code>
#define SCPI_CHANNEL_BWLIMIT        ":ANALOG:CHANNEL:BWlimit"


#define SCPI_CHANNEL_UNIT        ":PROBEunit"


#define SCPI_CHANNEL_RATIO        ":PROBEfactor"

//0: DC; 1: AC
//set param: <channel>,<code>
//param is a channel index
#define SCPI_ANALOG_CHANNEL_COUPLING       ":ANALOG:CHANNEL:Coupling"

//set param: <channel>,<voltage>
//the voltage value is in microvolt unit. 
#define SCPI_ANALOG_CHANNEL_VDIV           ":ANALOG:CHANNEL:Vdiv"

//set param: <channel>,<offset> 
#define SCPI_ANALOG_CHANNEL_OFFSET         ":ANALOG:CHANNEL:Offset"

//set param: <channel>,<level> 
#define SCPI_ANALOG_CHANNEL_TRIGGERLEVEL   ":ANALOG:CHANNEL:TRIGGERlevel"

//set param: <channel>,<enabled> 
#define SCPI_ANALOG_CHANNEL_INVERT         ":ANALOG:CHANNEL:Invert"

//set param: <channel>,<threshold> 
#define SCPI_DIGITAL_THRESHOLD          ":DIGITAL:Threshold" 

//0: DISABLE; 1: ENABLE
//set param: <code> 
#define SCPI_ZERO_FLAG                  ":ZEROflag"

//0: DISABLE; 1: ENABLE
//set param: <code> 
#define SCPI_ZERO_COMB_FGAIN_FLAG       ":ZEROcombFgainFlag"

//0: DISABLE; 1: ENABLE
//set param: <code> 
#define SCPI_ZERO_COMB_FLAG             ":ZEROcombFlag"

//0:SET; 1:LOAD; 2:DEFAULT
#define SCPI_ZERO_CTRL                  ":ZEROctrl"

//0: DISABLE; 1: ENABLE
//set param: <code> <channel type> <channel index>
#define SCPI_AUTOSET                    ":AUTOset"

//set param: <value>
#define SCPI_ID_ANALOG_SAMPLE_RATE      ":ANALOG:SAMPLE:Rate" 

//set param: <value>
#define SCPI_ID_DIGITAL_SAMPLE_RATE     ":DIGITAL:SAMPLE:Rate" 

//set param: <value>
#define SCPI_ID_ANALOG_SAMPLE_DEPTH     ":ANALOG:SAMPLE:Depth" 

//set param: <value>
#define SCPI_ID_DIGITAL_SAMPLE_DEPTH    ":DIGITAL:SAMPLE:Depth"

//set param: <value>
#define SCPI_TRIG_PULSE_WIDTH            ":TRIGger:PULSEtime"

#endif