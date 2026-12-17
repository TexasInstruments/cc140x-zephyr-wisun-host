/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * Nanostack event loop, scheduler lock and ns_hal_init() on Zephyr.
 *
 * Same model as the TI Linux host (mbednanostack2linux ns_event_loop.c,
 * ns_event_loop_mutex.c, ns_hal_init.cpp): one thread runs
 * eventOS_scheduler_run(), eventOS_scheduler_idle() releases the scheduler
 * lock and sleeps on a semaphore that eventOS_scheduler_signal() gives.
 * The scheduler lock is recursive and records its owner thread.
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "ns_types.h"
#include "nsdynmemLIB.h"
#include "eventOS_scheduler.h"
#include "platform/arm_hal_timer.h"
#include "ns_event_loop.h"
#include "ns_event_loop_mutex.h"
#include "ns_hal_init.h"

LOG_MODULE_DECLARE(wisun_rcp_host, CONFIG_WISUN_RCP_HOST_LOG_LEVEL);

static K_MUTEX_DEFINE(ns_sched_mutex);
static K_SEM_DEFINE(ns_event_sem, 0, 1);

K_THREAD_STACK_DEFINE(ns_event_stack, CONFIG_WISUN_RCP_HOST_EVENT_LOOP_STACK_SIZE);
static struct k_thread ns_event_thread;

/* ---------------------------------------------------------- scheduler lock */

void eventOS_scheduler_mutex_wait(void)
{
	(void)k_mutex_lock(&ns_sched_mutex, K_FOREVER);
}

void eventOS_scheduler_mutex_release(void)
{
	(void)k_mutex_unlock(&ns_sched_mutex);
}

uint8_t eventOS_scheduler_mutex_is_owner(void)
{
	return (ns_sched_mutex.owner == k_current_get()) ? 1U : 0U;
}

bool eventOS_scheduler_mutex_am_owner(void)
{
	return eventOS_scheduler_mutex_is_owner() != 0U;
}

void ns_event_loop_mutex_init(void)
{
	/* Statically initialised */
}

/* -------------------------------------------------------------- event loop */

void eventOS_scheduler_signal(void)
{
	k_sem_give(&ns_event_sem);
}

void eventOS_scheduler_idle(void)
{
	eventOS_scheduler_mutex_release();
	(void)k_sem_take(&ns_event_sem, K_FOREVER);
	eventOS_scheduler_mutex_wait();
}

static void ns_event_loop_fn(void *a, void *b, void *c)
{
	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);

	eventOS_scheduler_mutex_wait();
	eventOS_scheduler_run(); /* does not return */
}

void ns_event_loop_init(void)
{
	ns_event_loop_mutex_init();
}

void ns_event_loop_thread_create(void)
{
	k_thread_create(&ns_event_thread, ns_event_stack, K_THREAD_STACK_SIZEOF(ns_event_stack),
			ns_event_loop_fn, NULL, NULL, NULL, CONFIG_WISUN_RCP_HOST_EVENT_LOOP_PRIO, 0,
			K_FOREVER);
	k_thread_name_set(&ns_event_thread, "ns_event_loop");
}

void ns_event_loop_thread_start(void)
{
	k_thread_start(&ns_event_thread);
}

/* ------------------------------------------------------------- ns_hal_init */

void ns_hal_init(void *heap, size_t h_size, void (*passed_fptr)(heap_fail_t), mem_stat_t *info_ptr)
{
	static bool initted;

	if (initted) {
		return;
	}
	if (heap == NULL) {
		LOG_ERR("ns_hal_init: no heap");
		return;
	}

	ns_dyn_mem_init(heap, h_size, passed_fptr, info_ptr);
	platform_timer_enable();
	eventOS_scheduler_init();
	ns_event_loop_init();
	ns_event_loop_thread_create();
	ns_event_loop_thread_start();

	LOG_INF("Nanostack HAL up, heap %u bytes", (unsigned int)h_size);
	initted = true;
}
