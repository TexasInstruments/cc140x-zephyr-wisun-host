/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * Interface between the Wi-SUN stack core (wisun_router.c) and the Zephyr
 * subsystems built on it (the Wi-SUN L2, subsys/net/l2/wisun). Not an
 * application API: applications use <zephyr/net/wisun.h>.
 */

#ifndef WISUN_RCP_HOST_WISUN_STACK_H_
#define WISUN_RCP_HOST_WISUN_STACK_H_

#include <stdint.h>
#include <zephyr/net/wisun.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Nanostack interface id of the Wi-SUN interface, negative before bring-up. */
int8_t wisun_router_interface_id(void);

/**
 * State change notification. Called from the thread that changes the state
 * (the Nanostack event loop, with the stack lock held, or the caller of
 * wisun_router_start()): do not block and do not call back into the stack.
 */
typedef void (*wisun_router_state_cb_t)(enum wisun_router_state state, void *user_data);

void wisun_router_state_cb_set(wisun_router_state_cb_t cb, void *user_data);

enum wisun_router_addr_type {
	WISUN_ROUTER_ADDR_LINK_LOCAL,
	WISUN_ROUTER_ADDR_GLOBAL,
};

/** Copy one of the node's IPv6 addresses (16 bytes). 0, or -ENOENT if not assigned. */
int wisun_router_ip6_addr_get(enum wisun_router_addr_type type, uint8_t addr[16]);

/*
 * Raw IPv6 datagram interface to the stack, used by the Wi-SUN L2
 * (subsys/net/l2/wisun, CONFIG_NET_L2_WISUN). Same role as otIp6Send() and
 * otIp6SetReceiveCallback() for the OpenThread L2.
 */

/**
 * Datagram for the host. Called from the Nanostack event loop with the stack
 * lock held; @p data is only valid during the call.
 */
typedef void (*wisun_router_ip6_receive_cb_t)(const uint8_t *data, uint16_t len,
					      void *user_data);

void wisun_router_ip6_receive_cb_set(wisun_router_ip6_receive_cb_t cb, void *user_data);

/**
 * Hand one complete IPv6 datagram to the stack for routing and transmission.
 * 0, -ENETDOWN before the Wi-SUN interface exists, -ENOMEM without buffers,
 * -ENOTSUP when the stack is built without the host IPv6 hooks.
 */
int wisun_router_ip6_send(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* WISUN_RCP_HOST_WISUN_STACK_H_ */
