/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * Device credentials for EAP-TLS, as the stack consumes them: PEM text with
 * its terminating NUL counted in the length (mbed TLS requirement).
 * Defined in wisun_credentials.c from the application's PEM files.
 */
#ifndef WISUN_CREDENTIALS_H_
#define WISUN_CREDENTIALS_H_

#include <stdint.h>

/* Trust anchor the border router's certificate chain is verified against */
extern const uint8_t wisun_root_certificate[];
extern const uint16_t wisun_root_certificate_len;

/* This device's certificate and its private key */
extern const uint8_t wisun_own_certificate[];
extern const uint16_t wisun_own_certificate_len;
extern const uint8_t wisun_own_key[];
extern const uint16_t wisun_own_key_len;

#endif /* WISUN_CREDENTIALS_H_ */
