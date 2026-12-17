/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Wi-SUN FAN public API (TI Wi-SUN stack on the host, CC14xx RCP)
 *
 * Router node role. With CONFIG_NET_L2_WISUN the node is also a Zephyr network
 * interface (L2 WISUN), started when the interface is brought up, and the
 * regular socket and net_if APIs apply.
 */

#ifndef ZEPHYR_INCLUDE_NET_WISUN_H_
#define ZEPHYR_INCLUDE_NET_WISUN_H_

#include <stdint.h>
#include <zephyr/kernel.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Wi-SUN router node state */
enum wisun_router_state {
	/** Stack not started */
	WISUN_ROUTER_STATE_INIT,
	/** Waiting for the RCP to answer the init handshake */
	WISUN_ROUTER_STATE_RCP_INIT,
	/** Discovery, authentication and routing setup in progress */
	WISUN_ROUTER_STATE_JOINING,
	/** Joined the PAN */
	WISUN_ROUTER_STATE_CONNECTED,
	/** Lost the PAN */
	WISUN_ROUTER_STATE_DISCONNECTED,
	/** Start failed */
	WISUN_ROUTER_STATE_ERROR,
};

/**
 * @brief Start the router role.
 *
 * Starts the stack and its event loop, the link to the RCP and the RCP
 * handshake, then configures the Wi-SUN interface and starts the join. Returns
 * once the join has started (the border router does the rest).
 *
 * Not needed with CONFIG_NET_L2_WISUN unless CONFIG_NET_L2_WISUN_MANUAL_START
 * is set.
 *
 * @retval 0 Join started.
 * @retval -EALREADY Already started.
 * @retval -errno Start failed.
 */
int wisun_router_start(void);

/**
 * @brief Wait until the node has joined the PAN.
 *
 * @param timeout How long to wait.
 *
 * @retval 0 Joined.
 * @retval -EAGAIN Timeout.
 */
int wisun_router_wait_connected(k_timeout_t timeout);

/** @brief Get the current state of the node. */
enum wisun_router_state wisun_router_state_get(void);

/**
 * @brief Get the Wi-SUN FAN join state of the node.
 *
 * @retval 1 Discovery (select PAN).
 * @retval 2 Authentication.
 * @retval 3 Acquire PAN configuration.
 * @retval 4 Configure routing (RPL parent, DHCP, address registration).
 * @retval 5 Operational.
 * @retval 0 Stack not started.
 */
int wisun_router_join_state_get(void);

/** @brief Log the counters of the link to the RCP. */
void wisun_router_log_stats(void);

#ifdef __cplusplus
}
#endif

#endif /* ZEPHYR_INCLUDE_NET_WISUN_H_ */
