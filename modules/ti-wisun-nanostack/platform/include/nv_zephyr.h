/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef WISUN_RCP_HOST_NV_ZEPHYR_H_
#define WISUN_RCP_HOST_NV_ZEPHYR_H_

#include <stdbool.h>

/** Bind the stack's NV interface (pNV). Call before the stack is started. */
void wisun_nv_init(void);

/** True when the stack state survives a reset. */
bool wisun_nv_is_persistent(void);

#endif /* WISUN_RCP_HOST_NV_ZEPHYR_H_ */
