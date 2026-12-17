/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * NV binding of the Wi-SUN stack (NV_RESTORE): the stack stores its security
 * material and RPL state through the NVINTF function table pNV points to.
 *
 * With CONFIG_WISUN_NV_SETTINGS the table is the settings backed store
 * (nv_settings.c). Without it pNV stays NULL, which every NVINTF user in the
 * stack treats as "NV_RESTORE disabled in app": reads miss, writes are
 * skipped, removes succeed, and the node does a full join after each reset.
 */

#include <stddef.h>

#include <zephyr/kernel.h>

#include "nvintf.h"
#include "nv_settings.h"
#include "nv_zephyr.h"

NVINTF_nvFuncts_t *pNV;

void wisun_nv_init(void)
{
#if defined(CONFIG_WISUN_NV_SETTINGS)
	pNV = wisun_nv_settings_init();
#endif
}

bool wisun_nv_is_persistent(void)
{
	return pNV != NULL;
}
