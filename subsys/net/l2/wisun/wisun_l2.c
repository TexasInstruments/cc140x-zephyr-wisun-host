/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * Wi-SUN FAN L2: a thin adapter between Zephyr's IPv6 stack and the TI Wi-SUN
 * stack core (modules/ti-wisun-nanostack), like the OpenThread L2.
 *
 *  - TX: complete IPv6 datagrams go to the stack (wisun_router_ip6_send()),
 *    which routes, compresses, secures and sends them.
 *  - RX: the stack delivers the datagrams addressed to this node that its own
 *    services do not consume (it keeps DHCPv6, EAPOL relay, the UDP echo port
 *    and ICMPv6 echo requests).
 *  - The join state drives the dormant state of the interface, and the node's
 *    link-local and global addresses are mirrored into it.
 *
 * Neighbor discovery and MLD stay in the stack: the interface has
 * NET_IF_IPV6_NO_ND and NET_IF_IPV6_NO_MLD, and ND / MLD messages from Zephyr
 * are not passed on.
 */

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(net_l2_wisun, CONFIG_NET_L2_WISUN_LOG_LEVEL);

#include <errno.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/net/net_core.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/net_l2.h>
#include <zephyr/net/net_pkt.h>
#include <zephyr/sys/atomic.h>

#include <zephyr/net/wisun.h>

#include "wisun_stack.h"

#define IPV6_HDR_LEN        40
#define IPV6_NEXTHDR_OFFSET 6

/* ICMPv6 types owned by the stack */
#define ICMPV6_MLD_QUERY 130
#define ICMPV6_REDIRECT  137
#define ICMPV6_MLDV2     143

/* Poll interval while joined but still waiting for the global address */
#define ADDR_POLL_INTERVAL K_SECONDS(2)

/** IPv6 minimum link MTU; the stack fragments at the 6LoWPAN layer */
#define WISUN_L2_MTU 1280

struct wisun_l2_context {
	struct net_if *iface;
	/** EUI-64 of the RCP, network byte order (link address storage) */
	uint8_t eui64[8];
	/** Global address mirrored from the stack into the interface */
	struct in6_addr global_addr;
	bool has_global_addr;
	/** Linear copy of the datagram being handed to the stack */
	struct k_mutex tx_lock;
	uint8_t tx_buf[WISUN_L2_MTU];
};

#define WISUN_L2_CTX_TYPE struct wisun_l2_context

enum {
	WISUN_L2_EVT_START,
	WISUN_L2_EVT_STATE,
};

/* L2 context of the (single) Wi-SUN interface, set when it is initialized */
static struct wisun_l2_context *wisun_l2_ctx;
static atomic_t events;
static K_SEM_DEFINE(event_sem, 0, 1);

/* --------------------------------------------------------------------- RX */

/* Nanostack event loop thread, stack lock held: copy and queue only */
static void wisun_l2_ip6_receive(const uint8_t *data, uint16_t len, void *user_data)
{
	struct wisun_l2_context *ctx = user_data;
	struct net_pkt *pkt;

	if (!net_if_is_up(ctx->iface)) {
		return;
	}

	pkt = net_pkt_rx_alloc_with_buffer(ctx->iface, len, AF_UNSPEC, 0, K_NO_WAIT);
	if (pkt == NULL) {
		LOG_WRN("no net_pkt for a %u byte datagram", len);
		return;
	}

	if (net_pkt_write(pkt, data, len) < 0 || net_recv_data(ctx->iface, pkt) < 0) {
		LOG_ERR("datagram not delivered to the IP stack");
		net_pkt_unref(pkt);
	}
}

/* Only datagrams from wisun_l2_ip6_receive() get here: nothing to strip */
static enum net_verdict wisun_l2_recv(struct net_if *iface, struct net_pkt *pkt)
{
	ARG_UNUSED(iface);
	ARG_UNUSED(pkt);

	return NET_CONTINUE;
}

/* --------------------------------------------------------------------- TX */

static bool is_stack_owned(const uint8_t *ip6, size_t len)
{
	uint8_t type;

	if (len <= IPV6_HDR_LEN || ip6[IPV6_NEXTHDR_OFFSET] != IPPROTO_ICMPV6) {
		return false;
	}
	type = ip6[IPV6_HDR_LEN];

	/* MLD (130-132, 143) and neighbor discovery (133-137) */
	return (type >= ICMPV6_MLD_QUERY && type <= ICMPV6_REDIRECT) || type == ICMPV6_MLDV2;
}

static int wisun_l2_send(struct net_if *iface, struct net_pkt *pkt)
{
	struct wisun_l2_context *ctx = net_if_l2_data(iface);
	size_t len = net_pkt_get_len(pkt);
	int ret;

	if (len < IPV6_HDR_LEN || len > sizeof(ctx->tx_buf)) {
		return -EMSGSIZE;
	}

	k_mutex_lock(&ctx->tx_lock, K_FOREVER);

	net_pkt_cursor_init(pkt);
	ret = net_pkt_read(pkt, ctx->tx_buf, len);
	if (ret == 0 && !is_stack_owned(ctx->tx_buf, len)) {
		ret = wisun_router_ip6_send(ctx->tx_buf, (uint16_t)len);
	}

	k_mutex_unlock(&ctx->tx_lock);

	if (ret < 0) {
		LOG_DBG("datagram not sent (%d)", ret);
		return ret;
	}

	net_pkt_unref(pkt);

	return (int)len;
}

/* ------------------------------------------------- state and address sync */

static void wisun_l2_state_changed(enum wisun_router_state state, void *user_data)
{
	ARG_UNUSED(state);
	ARG_UNUSED(user_data);

	/* May run with the stack lock held: the L2 thread does the work */
	atomic_set_bit(&events, WISUN_L2_EVT_STATE);
	k_sem_give(&event_sem);
}

static void global_addr_remove(struct wisun_l2_context *ctx)
{
	if (ctx->has_global_addr) {
		(void)net_if_ipv6_addr_rm(ctx->iface, &ctx->global_addr);
		ctx->has_global_addr = false;
	}
}

/* Returns true when the interface has everything the stack can give it */
static bool wisun_l2_sync(struct wisun_l2_context *ctx)
{
	struct in6_addr addr;
	struct net_if_addr *ifaddr;

	if (wisun_router_state_get() != WISUN_ROUTER_STATE_CONNECTED) {
		if (!net_if_is_dormant(ctx->iface)) {
			LOG_INF("Wi-SUN link down");
		}
		net_if_dormant_on(ctx->iface);
		global_addr_remove(ctx);
		return true;
	}

	if (net_if_is_dormant(ctx->iface)) {
		/*
		 * The stack's link-local address is fe80::/64 plus the EUI-64
		 * with the universal/local bit inverted. Set the link address
		 * from it before the interface goes operational, so that
		 * Zephyr derives the same link-local address.
		 */
		if (wisun_router_ip6_addr_get(WISUN_ROUTER_ADDR_LINK_LOCAL, addr.s6_addr) == 0) {
			memcpy(ctx->eui64, &addr.s6_addr[8], sizeof(ctx->eui64));
			ctx->eui64[0] ^= 0x02;
		}
		LOG_INF("Wi-SUN link up");
		net_if_dormant_off(ctx->iface);
	}

	if (wisun_router_ip6_addr_get(WISUN_ROUTER_ADDR_GLOBAL, addr.s6_addr) != 0) {
		global_addr_remove(ctx);
		return false;
	}

	if (ctx->has_global_addr && net_ipv6_addr_cmp(&addr, &ctx->global_addr)) {
		return true;
	}

	global_addr_remove(ctx);
	ifaddr = net_if_ipv6_addr_add(ctx->iface, &addr, NET_ADDR_DHCP, 0);
	if (ifaddr == NULL) {
		LOG_ERR("cannot add the global address to the interface");
		return false;
	}
	/* The stack already did duplicate address detection */
	ifaddr->addr_state = NET_ADDR_PREFERRED;
	net_ipaddr_copy(&ctx->global_addr, &addr);
	ctx->has_global_addr = true;

	return true;
}

static void wisun_l2_thread(void *p1, void *p2, void *p3)
{
	k_timeout_t timeout = K_FOREVER;

	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	for (;;) {
		struct wisun_l2_context *ctx;

		(void)k_sem_take(&event_sem, timeout);

		/* Events are only raised once the interface exists */
		ctx = wisun_l2_ctx;
		if (ctx == NULL) {
			continue;
		}

		if (atomic_test_and_clear_bit(&events, WISUN_L2_EVT_START)) {
			int ret = wisun_router_start();

			if (ret < 0 && ret != -EALREADY) {
				LOG_ERR("Wi-SUN stack start failed (%d)", ret);
			}
		}

		(void)atomic_test_and_clear_bit(&events, WISUN_L2_EVT_STATE);
		timeout = wisun_l2_sync(ctx) ? K_FOREVER : ADDR_POLL_INTERVAL;
	}
}

K_THREAD_DEFINE(wisun_l2_tid, CONFIG_NET_L2_WISUN_THREAD_STACK_SIZE, wisun_l2_thread,
		NULL, NULL, NULL, CONFIG_NET_L2_WISUN_THREAD_PRIO, 0, 0);

/* ------------------------------------------------------- L2 and interface */

static int wisun_l2_enable(struct net_if *iface, bool state)
{
	ARG_UNUSED(iface);

	LOG_DBG("iface %s", state ? "up" : "down");

	if (state && !IS_ENABLED(CONFIG_NET_L2_WISUN_MANUAL_START)) {
		atomic_set_bit(&events, WISUN_L2_EVT_START);
		k_sem_give(&event_sem);
	}

	/* Taking the interface down does not leave the PAN: the stack keeps routing */
	return 0;
}

static enum net_l2_flags wisun_l2_flags(struct net_if *iface)
{
	ARG_UNUSED(iface);

	return NET_L2_MULTICAST | NET_L2_MULTICAST_SKIP_JOIN_SOLICIT_NODE;
}

static void wisun_l2_iface_init(struct net_if *iface)
{
	struct wisun_l2_context *ctx = net_if_l2_data(iface);

	ctx->iface = iface;
	k_mutex_init(&ctx->tx_lock);
	wisun_l2_ctx = ctx;

	/* Placeholder until the RCP reports its EUI-64 (see wisun_l2_sync()) */
	(void)net_if_set_link_addr(iface, ctx->eui64, sizeof(ctx->eui64), NET_LINK_IEEE802154);

	net_if_flag_set(iface, NET_IF_IPV6_NO_ND);
	net_if_flag_set(iface, NET_IF_IPV6_NO_MLD);
	net_if_dormant_on(iface);

	wisun_router_ip6_receive_cb_set(wisun_l2_ip6_receive, ctx);
	wisun_router_state_cb_set(wisun_l2_state_changed, ctx);
}

NET_L2_INIT(WISUN_L2, wisun_l2_recv, wisun_l2_send, wisun_l2_enable, wisun_l2_flags);

/*
 * The stack reaches the CC14xx RCP through its own TRX SPI link, so there is
 * no radio driver device to attach the interface to: the L2 provides it.
 */
static const struct net_if_api wisun_l2_if_api = {
	.init = wisun_l2_iface_init,
};

NET_DEVICE_INIT(wisun_l2, "wisun", NULL, NULL, NULL, NULL, CONFIG_NET_L2_WISUN_INIT_PRIO,
		&wisun_l2_if_api, WISUN_L2, NET_L2_GET_CTX_TYPE(WISUN_L2), WISUN_L2_MTU);
