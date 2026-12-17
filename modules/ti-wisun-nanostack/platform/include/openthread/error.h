/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * Nanostack's host IPv6 hooks (WISUN_NCP_ENABLE, Common_Protocols/ipv6.c)
 * return an otError because TI's NCP is built on the OpenThread NCP code.
 * Only the error codes those hooks use are provided here, with the
 * OpenThread values, so the Wi-SUN host does not need the OpenThread module.
 */

#ifndef WISUN_RCP_HOST_OPENTHREAD_ERROR_H_
#define WISUN_RCP_HOST_OPENTHREAD_ERROR_H_

typedef enum otError {
	OT_ERROR_NONE = 0,
	OT_ERROR_NO_BUFS = 3,
	OT_ERROR_INVALID_STATE = 13,
} otError;

#endif /* WISUN_RCP_HOST_OPENTHREAD_ERROR_H_ */
