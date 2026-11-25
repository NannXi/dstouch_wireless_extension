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

#ifndef APP_VERSION_H
#define APP_VERSION_H

/* Keep this value in sync with the suffix of the packaged firmware file. */
#define DSTOUCH_FIRMWARE_VERSION "1.0.0"

/*
 * Older packaged firmware versions whose DSWave protocol is supported by this
 * firmware. Separate multiple versions with ';', for example "1.0.0;1.0.1".
 * The current DSTOUCH_FIRMWARE_VERSION does not need to be listed here.
 */
#define DSTOUCH_COMPATIBLE_FIRMWARE_VERSIONS ""

#endif
