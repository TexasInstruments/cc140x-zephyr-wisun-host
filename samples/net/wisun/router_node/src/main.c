/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * Wi-SUN FAN router node: joins the PAN of an existing border router
 * through the CC14xx RCP on the TRX SPI link, then reports its state.
 * With the Wi-SUN L2 the node is a Zephyr network interface: it opens a
 * TCP connection to a server behind the border router, and zperf
 * (iperf 2) servers on UDP and TCP port 5001 take throughput tests.
 */

#include <errno.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <zephyr/net/wisun.h>
#if defined(CONFIG_NET_ZPERF_SERVER) || defined(CONFIG_ROUTER_NODE_TCP_CLIENT)
#include <zephyr/net/socket.h>
#endif
#if defined(CONFIG_NET_ZPERF_SERVER)
#include <zephyr/net/zperf.h>
#endif

LOG_MODULE_REGISTER(router_node, LOG_LEVEL_INF);

#define ZPERF_PORT 5001

#if defined(CONFIG_NET_ZPERF_SERVER)
static void zperf_cb(enum zperf_status status, struct zperf_results *r, void *user_data)
{
	const char *proto = user_data;

	if (status == ZPERF_SESSION_FINISHED) {
		LOG_INF("zperf %s rx: %u pkts, %u lost, %u out of order, %llu B in %llu ms", proto,
			r->nb_packets_rcvd, r->nb_packets_lost, r->nb_packets_outorder,
			r->total_len, r->time_in_us / 1000U);
	} else if (status == ZPERF_SESSION_ERROR) {
		LOG_ERR("zperf %s session error", proto);
	}
}

static void zperf_servers_start(void)
{
	struct zperf_download_params dl = { .port = ZPERF_PORT };
	int ret;

	dl.addr.sa_family = NET_AF_INET6;
	ret = zperf_udp_download(&dl, zperf_cb, "udp");
	LOG_INF("zperf UDP server on port %d: %d", ZPERF_PORT, ret);
#if defined(CONFIG_NET_TCP)
	ret = zperf_tcp_download(&dl, zperf_cb, "tcp");
	LOG_INF("zperf TCP server on port %d: %d", ZPERF_PORT, ret);
#endif
}
#endif /* CONFIG_NET_ZPERF_SERVER */

#if defined(CONFIG_ROUTER_NODE_TCP_CLIENT)
/* Returns the connected socket, or a negative errno */
static int tcp_client_connect(void)
{
	struct net_sockaddr_in6 peer = {
		.sin6_family = NET_AF_INET6,
		.sin6_port = net_htons(CONFIG_ROUTER_NODE_TCP_PEER_PORT),
	};
	int sock;

	if (zsock_inet_pton(NET_AF_INET6, CONFIG_ROUTER_NODE_TCP_PEER_ADDR, &peer.sin6_addr) != 1) {
		LOG_ERR("TCP: \"%s\" is not an IPv6 address, set "
			"CONFIG_ROUTER_NODE_TCP_PEER_ADDR", CONFIG_ROUTER_NODE_TCP_PEER_ADDR);
		return -EINVAL;
	}

	sock = zsock_socket(NET_AF_INET6, NET_SOCK_STREAM, NET_IPPROTO_TCP);
	if (sock < 0) {
		LOG_ERR("TCP: no socket (%d)", errno);
		return -errno;
	}

	LOG_INF("TCP: connecting to [%s]:%d", CONFIG_ROUTER_NODE_TCP_PEER_ADDR,
		CONFIG_ROUTER_NODE_TCP_PEER_PORT);
	if (zsock_connect(sock, (struct net_sockaddr *)&peer, sizeof(peer)) < 0) {
		int err = errno;

		LOG_WRN("TCP: connect failed (%d)", err);
		zsock_close(sock);
		return -err;
	}
	LOG_INF("TCP: connected");
	return sock;
}

/* One message, then wait for the next one and log what the server sends meanwhile */
static int tcp_client_exchange(int sock, uint32_t count)
{
	char buf[64];
	int64_t end = k_uptime_get() + CONFIG_ROUTER_NODE_TCP_SEND_INTERVAL * MSEC_PER_SEC;
	int len = snprintk(buf, sizeof(buf), "router node message %u\n", count);

	if (zsock_send(sock, buf, len, 0) != len) {
		LOG_WRN("TCP: send failed (%d)", errno);
		return -errno;
	}
	LOG_INF("TCP: sent message %u (%d B)", count, len);

	for (;;) {
		struct zsock_pollfd fd = { .fd = sock, .events = ZSOCK_POLLIN };
		int64_t left = end - k_uptime_get();

		if (left <= 0 || zsock_poll(&fd, 1, (int)left) == 0) {
			return 0;
		}

		len = zsock_recv(sock, buf, sizeof(buf), ZSOCK_MSG_DONTWAIT);
		if (len == 0) {
			LOG_INF("TCP: closed by the server");
			return -ECONNRESET;
		}
		if (len < 0) {
			if (errno == EAGAIN) {
				continue;
			}
			LOG_WRN("TCP: receive failed (%d)", errno);
			return -errno;
		}
		LOG_HEXDUMP_INF(buf, len, "TCP: received");
	}
}

static void tcp_client_run(void)
{
	uint32_t count = 0;

	for (;;) {
		int sock = tcp_client_connect();

		if (sock == -EINVAL) {
			return;
		}
		if (sock >= 0) {
			while (tcp_client_exchange(sock, count++) == 0) {
			}
			zsock_close(sock);
		}
		k_sleep(K_SECONDS(CONFIG_ROUTER_NODE_TCP_RECONNECT_DELAY));
	}
}
#endif /* CONFIG_ROUTER_NODE_TCP_CLIENT */

int main(void)
{
	/* With the Wi-SUN L2 the stack starts when the interface comes up */
	if (!IS_ENABLED(CONFIG_NET_L2_WISUN) || IS_ENABLED(CONFIG_NET_L2_WISUN_MANUAL_START)) {
		int ret = wisun_router_start();

		if (ret < 0) {
			LOG_ERR("router start failed (%d)", ret);
			return ret;
		}
	}

#if defined(CONFIG_NET_ZPERF_SERVER)
	zperf_servers_start();
#endif

	while (wisun_router_wait_connected(K_SECONDS(30)) != 0) {
		LOG_INF("still joining (Wi-SUN join state %d)", wisun_router_join_state_get());
		wisun_router_log_stats();
	}
	LOG_INF("router node connected");

#if defined(CONFIG_ROUTER_NODE_TCP_CLIENT)
	tcp_client_run();
#endif

	for (;;) {
		k_sleep(K_SECONDS(60));
		LOG_INF("Wi-SUN join state %d", wisun_router_join_state_get());
	}
	return 0;
}
