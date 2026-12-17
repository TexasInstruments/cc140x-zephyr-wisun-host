/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * Nanostack HAL on Zephyr: critical section, high-resolution timer, random
 * seed, FHSS timer (unused with an RCP), mbedtls hardware entropy and the
 * two POSIX calls the TI host code uses (usleep, clock_gettime).
 *
 * Replaces mbednanostack2linux arm_hal_interrupt.cpp, arm_hal_timer_polling.cpp
 * + linux_polling_timer.cpp, arm_hal_random.c and arm_hal_fhss_timer.c.
 */

#include <errno.h>
#include <time.h>
#include <sys/time.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/entropy.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "ns_types.h"
#include "platform/arm_hal_interrupt.h"
#include "platform/arm_hal_timer.h"
#include "platform/arm_hal_random.h"
#include "fhss_api.h"
#include "fhss_config.h"

#if defined(CONFIG_WISUN_RCP_HOST_ENTROPY_DRBG)
#include <limits.h>
#include "mbedtls/ctr_drbg.h"
#endif

LOG_MODULE_DECLARE(wisun_rcp_host, CONFIG_WISUN_RCP_HOST_LOG_LEVEL);

/* ------------------------------------------------------- critical section */

/*
 * The Linux host uses a recursive mutex, not an IRQ lock: nothing calls into
 * Nanostack from interrupt context (the TRX INT ISR only gives a semaphore),
 * and the RCP host code sends MT frames over SPI while holding it
 * (rf_lock() around arm_net_phy_register()), which must be allowed to sleep.
 */
static K_MUTEX_DEFINE(ns_critical_mutex);

void platform_critical_init(void)
{
}

void platform_enter_critical(void)
{
	__ASSERT(!k_is_in_isr(), "platform_enter_critical from ISR");
	(void)k_mutex_lock(&ns_critical_mutex, K_FOREVER);
}

void platform_exit_critical(void)
{
	(void)k_mutex_unlock(&ns_critical_mutex);
}

/* ------------------------------------------------- high resolution timer */

/* Nanostack slot = 50 us */
#define US_PER_SLOT 50U

static void (*hal_timer_cb)(void);
static struct k_timer hal_timer;
static K_SEM_DEFINE(hal_timer_sem, 0, 1);
static int64_t hal_timer_deadline_us;
static bool hal_timer_running;

K_THREAD_STACK_DEFINE(hal_timer_stack, CONFIG_WISUN_RCP_HOST_TIMER_STACK_SIZE);
static struct k_thread hal_timer_thread;

static int64_t now_us(void)
{
	return (int64_t)k_ticks_to_us_floor64(k_uptime_ticks());
}

static void hal_timer_expiry(struct k_timer *t)
{
	ARG_UNUSED(t);
	k_sem_give(&hal_timer_sem);
}

/* ns_timer's handler takes platform_enter_critical() (a mutex): run it in a thread */
static void hal_timer_thread_fn(void *a, void *b, void *c)
{
	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);

	for (;;) {
		bool fire = false;

		(void)k_sem_take(&hal_timer_sem, K_FOREVER);

		platform_enter_critical();
		if (hal_timer_running && now_us() >= hal_timer_deadline_us) {
			hal_timer_running = false;
			fire = true;
		}
		platform_exit_critical();

		if (fire && hal_timer_cb != NULL) {
			hal_timer_cb();
		}
	}
}

void platform_timer_enable(void)
{
	static bool started;

	if (started) {
		return;
	}
	k_timer_init(&hal_timer, hal_timer_expiry, NULL);
	k_thread_create(&hal_timer_thread, hal_timer_stack, K_THREAD_STACK_SIZEOF(hal_timer_stack),
			hal_timer_thread_fn, NULL, NULL, NULL, CONFIG_WISUN_RCP_HOST_TIMER_PRIO, 0,
			K_NO_WAIT);
	k_thread_name_set(&hal_timer_thread, "ns_hal_timer");
	started = true;
}

void platform_timer_set_cb(platform_timer_cb new_fp)
{
	hal_timer_cb = new_fp;
}

/* Called with platform_enter_critical() held */
void platform_timer_start(uint16_t slots)
{
	const uint32_t us = (uint32_t)slots * US_PER_SLOT;

	hal_timer_deadline_us = now_us() + us;
	hal_timer_running = true;
	k_timer_start(&hal_timer, K_USEC(us), K_NO_WAIT);
}

/* Cancels the running timeout (not the opposite of enable) */
void platform_timer_disable(void)
{
	hal_timer_running = false;
	k_timer_stop(&hal_timer);
}

/* Called with platform_enter_critical() held */
uint16_t platform_timer_get_remaining_slots(void)
{
	int64_t left;

	if (!hal_timer_running) {
		return 0;
	}
	left = hal_timer_deadline_us - now_us();
	if (left <= 0) {
		return 0;
	}
	left /= US_PER_SLOT;
	return (uint16_t)MIN(left, (int64_t)UINT16_MAX);
}

/* ------------------------------------------------------------------ random */

/*
 * Two consumers: randLIB's seed (arm_random_seed_get) and the stack's mbedtls
 * entropy pool (mbedtls_hardware_poll, MBEDTLS_ENTROPY_HARDWARE_ALT), which
 * feeds the CTR_DRBG behind the EAP-TLS keys. Both take raw entropy from the
 * hardware entropy device and fail closed: no fallback to a weaker source.
 */
/* mbedtls/entropy.h value; that header is not pulled in here */
#define HAL_MBEDTLS_ERR_ENTROPY_SOURCE_FAILED (-0x003C)

BUILD_ASSERT(IS_ENABLED(CONFIG_ENTROPY_HAS_DRIVER) && DT_HAS_CHOSEN(zephyr_entropy),
	     "The Wi-SUN stack needs a hardware entropy device (CONFIG_ENTROPY_GENERATOR and "
	     "chosen zephyr,entropy)");

static const struct device *const entropy_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_entropy));

static int hal_entropy_dev_get(uint8_t *buf, size_t len)
{
	if (!device_is_ready(entropy_dev)) {
		return -ENODEV;
	}

	while (len > 0U) {
		uint16_t chunk = (uint16_t)MIN(len, (size_t)UINT16_MAX);
		int ret = entropy_get_entropy(entropy_dev, buf, chunk);

		if (ret < 0) {
			return ret;
		}
		buf += chunk;
		len -= chunk;
	}

	return 0;
}

#if defined(CONFIG_WISUN_RCP_HOST_ENTROPY_DRBG)

/*
 * The entropy device gives a fixed amount once, at boot, and the stack asks
 * for 128 bytes for every TLS session. One CTR_DRBG (AES-256, the stack's
 * mbedtls) is seeded from the device and serves every request. It is never
 * reseeded: the device has nothing more to give.
 */
static mbedtls_ctr_drbg_context hal_drbg;
static bool hal_drbg_seeded;
static K_MUTEX_DEFINE(hal_drbg_mutex);

static int hal_drbg_entropy(void *ctx, unsigned char *buf, size_t len)
{
	ARG_UNUSED(ctx);

	return hal_entropy_dev_get(buf, len) < 0 ? HAL_MBEDTLS_ERR_ENTROPY_SOURCE_FAILED : 0;
}

static int hal_entropy_get(uint8_t *buf, size_t len)
{
	int ret = 0;

	(void)k_mutex_lock(&hal_drbg_mutex, K_FOREVER);

	if (!hal_drbg_seeded) {
		mbedtls_ctr_drbg_init(&hal_drbg);
		if (mbedtls_ctr_drbg_seed(&hal_drbg, hal_drbg_entropy, NULL, NULL, 0) != 0) {
			mbedtls_ctr_drbg_free(&hal_drbg);
			ret = -EIO;
		} else {
			mbedtls_ctr_drbg_set_reseed_interval(&hal_drbg, INT_MAX);
			hal_drbg_seeded = true;
		}
	}

	while (ret == 0 && len > 0U) {
		size_t chunk = MIN(len, (size_t)MBEDTLS_CTR_DRBG_MAX_REQUEST);

		if (mbedtls_ctr_drbg_random(&hal_drbg, buf, chunk) != 0) {
			ret = -EIO;
		}
		buf += chunk;
		len -= chunk;
	}

	(void)k_mutex_unlock(&hal_drbg_mutex);

	return ret;
}

#else /* CONFIG_WISUN_RCP_HOST_ENTROPY_DRBG */

static int hal_entropy_get(uint8_t *buf, size_t len)
{
	return hal_entropy_dev_get(buf, len);
}

#endif /* CONFIG_WISUN_RCP_HOST_ENTROPY_DRBG */

void arm_random_module_init(void)
{
}

uint32_t arm_random_seed_get(void)
{
	uint32_t seed;
	int ret = hal_entropy_get((uint8_t *)&seed, sizeof(seed));

	if (ret < 0) {
		/* The interface cannot report an error and a guessable seed is worse */
		LOG_ERR("entropy source failed (%d)", ret);
		k_panic();
	}

	return seed;
}

/* mbedtls entropy source (MBEDTLS_ENTROPY_HARDWARE_ALT) */
int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
	ARG_UNUSED(data);

	if (hal_entropy_get(output, len) < 0) {
		*olen = 0;
		return HAL_MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
	}
	*olen = len;

	return 0;
}

/* -------------------------------------------------------------- FHSS timer */

/*
 * Frequency hopping runs on the RCP (TIMAC). Nanostack only needs the
 * structure for ws_management_node_init(); the Linux host stubs it the same way.
 */
static int fhss_timer_start_stub(uint32_t slots, void (*cb)(const fhss_api_t *api, uint16_t),
				 const fhss_api_t *api)
{
	ARG_UNUSED(slots);
	ARG_UNUSED(cb);
	ARG_UNUSED(api);
	return -1;
}

static int fhss_timer_stop_stub(void (*cb)(const fhss_api_t *api, uint16_t), const fhss_api_t *api)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(api);
	return 0;
}

static uint32_t fhss_remaining_stub(void (*cb)(const fhss_api_t *api, uint16_t),
				    const fhss_api_t *api)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(api);
	return 0;
}

static uint32_t fhss_timestamp(const fhss_api_t *api)
{
	ARG_UNUSED(api);
	return (uint32_t)now_us();
}

fhss_timer_t fhss_functions = {
	.fhss_timer_start = fhss_timer_start_stub,
	.fhss_timer_stop = fhss_timer_stop_stub,
	.fhss_get_remaining_slots = fhss_remaining_stub,
	.fhss_get_timestamp = fhss_timestamp,
	.fhss_resolution_divider = 1,
};

/* ------------------------------------------------------------ POSIX shims */

/* rcp_host_helpers.c: usleep(10000) after PHY_INIT */
int usleep(useconds_t us)
{
	k_usleep((int32_t)us);
	return 0;
}

/* sw_mac.c (LINUX_NANOSTACK): CLOCK_MONOTONIC_RAW timestamp for UTT-IE ageing */
int clock_gettime(clockid_t clock_id, struct timespec *ts)
{
	const uint64_t us = k_ticks_to_us_floor64(k_uptime_ticks());

	ARG_UNUSED(clock_id);
	ts->tv_sec = (time_t)(us / USEC_PER_SEC);
	ts->tv_nsec = (long)((us % USEC_PER_SEC) * NSEC_PER_USEC);
	return 0;
}

/* mbedtls (MBEDTLS_HAVE_TIME) calls time(), which picolibc builds on gettimeofday() */
int gettimeofday(struct timeval *tv, void *tz)
{
	const uint64_t us = k_ticks_to_us_floor64(k_uptime_ticks());

	ARG_UNUSED(tz);
	if (tv != NULL) {
		tv->tv_sec = (time_t)(us / USEC_PER_SEC);
		tv->tv_usec = (suseconds_t)(us % USEC_PER_SEC);
	}
	return 0;
}
