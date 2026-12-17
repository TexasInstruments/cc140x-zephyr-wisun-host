/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * Application configuration header of mbed-mesh-api (wisun_tasklet.c).
 *
 * Names the device credentials for the stack. The data is not in this
 * module: it is built from the PEM files the application names with
 * CONFIG_WISUN_ROOT_CERTIFICATE_FILE, CONFIG_WISUN_OWN_CERTIFICATE_FILE and
 * CONFIG_WISUN_OWN_KEY_FILE (see wisun_credentials.c).
 */
#ifndef __MBED_CONFIG_APP_DATA__
#define __MBED_CONFIG_APP_DATA__

#define MBED_CONF_MBED_MESH_API_CERTIFICATE_HEADER      "wisun_credentials.h"

#define MBED_CONF_MBED_MESH_API_ROOT_CERTIFICATE        wisun_root_certificate
#define MBED_CONF_MBED_MESH_API_ROOT_CERTIFICATE_LEN    wisun_root_certificate_len
#define MBED_CONF_MBED_MESH_API_OWN_CERTIFICATE         wisun_own_certificate
#define MBED_CONF_MBED_MESH_API_OWN_CERTIFICATE_LEN     wisun_own_certificate_len
#define MBED_CONF_MBED_MESH_API_OWN_CERTIFICATE_KEY     wisun_own_key
#define MBED_CONF_MBED_MESH_API_OWN_CERTIFICATE_KEY_LEN wisun_own_key_len

#endif /* __MBED_CONFIG_APP_DATA__ */
