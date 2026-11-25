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

#ifndef PARAM_VALUE_TABLE_H
#define PARAM_VALUE_TABLE_H

#include <stdint.h>
#include "../include/app_types.h" 

static const uint64_t TIMEBASE_TABLE_252[] = {
    DST_n2pS(5),    
    DST_n2pS(10),     
    DST_n2pS(20),    
    DST_n2pS(50),    
    DST_n2pS(100),   
    DST_n2pS(200),    
    DST_n2pS(500),    

    DST_u2pS(1),     
    DST_u2pS(2),      
    DST_u2pS(5),      
    DST_u2pS(10),     
    DST_u2pS(20),     
    DST_u2pS(50),     
    DST_u2pS(100),    
    DST_u2pS(200),    
    DST_u2pS(500),    

    DST_m2pS(1),     
    DST_m2pS(2),     
    DST_m2pS(5),     
    DST_m2pS(10),    
    DST_m2pS(20),    
    DST_m2pS(50),     
    DST_m2pS(100),   
    DST_m2pS(200),    
    DST_m2pS(500),    

    DST_SEC2pS(1),    
    DST_SEC2pS(2),    
    DST_SEC2pS(5),    
    DST_SEC2pS(10),
    0,
}; 

static const uint64_t TIMEBASE_TABLE_1012[] = {
    DST_n2pS(1),    
    DST_n2pS(2), 
    DST_n2pS(5),    
    DST_n2pS(10),     
    DST_n2pS(20),    
    DST_n2pS(50),    
    DST_n2pS(100),   
    DST_n2pS(200),    
    DST_n2pS(500),    

    DST_u2pS(1),     
    DST_u2pS(2),      
    DST_u2pS(5),      
    DST_u2pS(10),     
    DST_u2pS(20),     
    DST_u2pS(50),     
    DST_u2pS(100),    
    DST_u2pS(200),    
    DST_u2pS(500),    

    DST_m2pS(1),     
    DST_m2pS(2),     
    DST_m2pS(5),     
    DST_m2pS(10),    
    DST_m2pS(20),    
    DST_m2pS(50),     
    DST_m2pS(100),   
    DST_m2pS(200),    
    DST_m2pS(500),    

    DST_SEC2pS(1),    
    DST_SEC2pS(2),    
    DST_SEC2pS(5),    
    DST_SEC2pS(10),
    0,
}; 

static const uint64_t DEPTH_TABLE_252[] = {
    DST_K2Sa(20),   
    DST_K2Sa(200),  
    DST_M2Sa(2),
    0, 
};

static const uint64_t DEPTH_TABLE_1012[] = {
    DST_K2Sa(20),   
    DST_K2Sa(200),  
    DST_M2Sa(2),
    DST_M2Sa(8),
    DST_M2Sa(16),
    0, 
};

static const uint64_t VDIV_TABLE_252[] = {
    DST_m2uV(1),    
    DST_m2uV(2),  
    DST_m2uV(5),    
    DST_m2uV(10),   
    DST_m2uV(20),   
    DST_m2uV(50),   
    DST_m2uV(100),  
    DST_m2uV(200),  
    DST_m2uV(500), 
    DST_V2uV(1),
    DST_V2uV(2),    
    DST_V2uV(5),
    0,
};

static const uint64_t VDIV_TABLE_1012[] = {
    DST_m2uV(10),   
    DST_m2uV(20),   
    DST_m2uV(50),   
    DST_m2uV(100),  
    DST_m2uV(200),  
    DST_m2uV(500),  
    DST_V2uV(1),    
    DST_V2uV(2),    
    DST_V2uV(5),
    0,
};

// dstouch原始比率列表: 0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000
static const uint64_t RATIO_TABLE[] = {
    100,        
    200,        
    500,        
    1000,       
    2000,       
    5000,       
    10000,      
    20000,     
    50000,      
    100000,     
    200000,   
    500000,    
    1000000,    
    0,
};

#endif