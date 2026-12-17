/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * ns_trace (tr_err / tr_warn / tr_info / tr_debug) on the Zephyr log.
 * Same API as mbednanostack2linux/platform/ns_trace.c.
 */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "ns_trace.h"
#include "ip6string.h"

LOG_MODULE_REGISTER(wisun_rcp_host_ns, CONFIG_WISUN_RCP_HOST_NS_LOG_LEVEL);

#ifdef CONFIG_WISUN_RCP_HOST_TRACE
#define LINE_LEN CONFIG_WISUN_RCP_HOST_TRACE_LINE_LEN
#else
#define LINE_LEN 64
#endif

static K_MUTEX_DEFINE(trace_lock);
static char line_buf[LINE_LEN];
/* Shared by the ns_trace_ipv6/array helpers, as on Linux (caller holds no lock) */
static char tmp_str[LINE_LEN];

void ns_trace_init(void)
{
}

void ns_trace_vprintf(uint8_t dlevel, const char *grp, const char *fmt, va_list ap)
{
	(void)k_mutex_lock(&trace_lock, K_FOREVER);
	vsnprintf(line_buf, sizeof(line_buf), fmt, ap);

	switch (dlevel) {
	case TRACE_LEVEL_ERROR:
		LOG_ERR("[%-4s] %s", grp, line_buf);
		break;
	case TRACE_LEVEL_WARN:
		LOG_WRN("[%-4s] %s", grp, line_buf);
		break;
	case TRACE_LEVEL_INFO:
	case TRACE_LEVEL_CMD:
		LOG_INF("[%-4s] %s", grp, line_buf);
		break;
	default:
		LOG_DBG("[%-4s] %s", grp, line_buf);
		break;
	}
	(void)k_mutex_unlock(&trace_lock);
}

void ns_trace_printf(uint8_t dlevel, const char *grp, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	ns_trace_vprintf(dlevel, grp, fmt, ap);
	va_end(ap);
}

void ns_put_char_blocking(const char ch)
{
	ARG_UNUSED(ch);
}

void ns_enable_exception_trace(void)
{
}

bool ns_enable_data_trace(const uint32_t *variable)
{
	ARG_UNUSED(variable);
	return true;
}

void ns_enable_cycle_counter(void)
{
}

void ns_flush_module(void)
{
}

void ns_enable_module(void)
{
}

void ns_disable_module(void)
{
}

char *ns_trace_ipv6(const void *addr_ptr)
{
	if (addr_ptr == NULL) {
		return "<null>";
	}
	if (sizeof(tmp_str) < 41) {
		return "<ipv6>";
	}
	tmp_str[0] = 0;
	ip6tos(addr_ptr, tmp_str);
	return tmp_str;
}

char *ns_trace_ipv6_prefix(const uint8_t *prefix, uint8_t prefix_len)
{
	if ((prefix_len != 0 && prefix == NULL) || prefix_len > 128) {
		return "<err>";
	}
	if (sizeof(tmp_str) < 45) {
		return "<prefix>";
	}
	ip6_prefix_tos(prefix, prefix_len, tmp_str);
	return tmp_str;
}

char *ns_trace_array(const uint8_t *buf, uint16_t len)
{
	size_t pos = 0;

	if (len == 0) {
		return "";
	}
	if (buf == NULL) {
		return "<null>";
	}
	tmp_str[0] = 0;
	for (uint16_t i = 0; i < len && pos + 4 < sizeof(tmp_str); i++) {
		pos += (size_t)snprintf(&tmp_str[pos], sizeof(tmp_str) - pos, "%02x:", buf[i]);
	}
	if (pos > 0) {
		tmp_str[pos - 1] = 0;
	}
	return tmp_str;
}

char *ns_trace_array16(const uint16_t *buf, uint16_t len)
{
	size_t pos = 0;

	if (len == 0) {
		return "";
	}
	if (buf == NULL) {
		return "<null>";
	}
	tmp_str[0] = 0;
	for (uint16_t i = 0; i < len && pos + 7 < sizeof(tmp_str); i++) {
		pos += (size_t)snprintf(&tmp_str[pos], sizeof(tmp_str) - pos, "%04x: ", buf[i]);
	}
	return tmp_str;
}
