/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * Force-included into the stack sources. The TI host code (LINUX_NANOSTACK)
 * calls usleep() and clock_gettime(); picolibc only declares them under
 * POSIX / BSD visibility. Implemented in port/arm_hal_zephyr.c.
 */
#ifndef WISUN_RCP_HOST_POSIX_COMPAT_H_
#define WISUN_RCP_HOST_POSIX_COMPAT_H_

#include <sys/types.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

int usleep(useconds_t us);
int clock_gettime(clockid_t clock_id, struct timespec *ts);

#ifdef __cplusplus
}
#endif

#endif /* WISUN_RCP_HOST_POSIX_COMPAT_H_ */
