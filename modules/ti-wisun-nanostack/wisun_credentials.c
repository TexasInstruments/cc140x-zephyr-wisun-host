/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * Device credentials of the Wi-SUN node. The bytes are the application's PEM
 * files (CONFIG_WISUN_ROOT_CERTIFICATE_FILE, CONFIG_WISUN_OWN_CERTIFICATE_FILE,
 * CONFIG_WISUN_OWN_KEY_FILE), converted at build time; nothing is stored in
 * this module. A NUL is appended because mbed TLS parses PEM as a string.
 */

#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>

#include "wisun_credentials.h"

const uint8_t wisun_root_certificate[] = {
#include "wisun_root_certificate.pem.inc"
	0x00
};
const uint16_t wisun_root_certificate_len = sizeof(wisun_root_certificate);

const uint8_t wisun_own_certificate[] = {
#include "wisun_own_certificate.pem.inc"
	0x00
};
const uint16_t wisun_own_certificate_len = sizeof(wisun_own_certificate);

const uint8_t wisun_own_key[] = {
#include "wisun_own_key.pem.inc"
	0x00
};
const uint16_t wisun_own_key_len = sizeof(wisun_own_key);

/* arm_certificate_entry_s carries the lengths as uint16_t */
BUILD_ASSERT(sizeof(wisun_root_certificate) <= UINT16_MAX);
BUILD_ASSERT(sizeof(wisun_own_certificate) <= UINT16_MAX);
BUILD_ASSERT(sizeof(wisun_own_key) <= UINT16_MAX);
