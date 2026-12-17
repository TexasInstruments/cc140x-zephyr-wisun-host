/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * Wi-SUN FAN router node bring-up on Zephyr.
 *
 * Port of the TI Linux router node host (lprf-dallas-wisun-wfantund
 * apps/router_node_nanostack_tirf: main.cpp + application.c), restricted to
 * the role itself: cfg_props, the RCP tasklet, RCP_INIT handshake, then
 * configure -> bringup -> connect with nanostackNetworkHandler. The Linux
 * cfg-file parser, NCP / spinel, UDP / CoAP demo apps are not ported.
 */

#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "ti_wisunfan_features.h"
#include "nsconfig.h"
#include "ns_types.h"
#include "mesh_system.h"
#include "net_interface.h"
#include "wisun_tasklet.h"
#include "ws_management_api.h"
#include "randLIB.h"
#include "nsdynmemLIB.h"
#include "eventOS_event.h"
#include "eventOS_scheduler.h"
#include "platform/arm_hal_interrupt.h"
#include "6LoWPAN/ws/ws_common_defines.h"
#include "6LoWPAN/ws/ws_common.h"
#include "6LoWPAN/ws/ws_config.h"
#include "NWK_INTERFACE/Include/protocol.h"
#include "MAC/rf_driver_storage.h"
#include "application.h"
#ifdef WISUN_NCP_ENABLE
#include "openthread/error.h"
#endif

#include "mt_msg.h"
#include "nv_zephyr.h"
#include "trx_link_zephyr.h"
#include "wisun_stack.h"

LOG_MODULE_REGISTER(wisun_rcp_host, CONFIG_WISUN_RCP_HOST_LOG_LEVEL);

/* --------------------------------------------- TI stack configuration data */

/*
 * The network a node joins is the application's choice: every value below is
 * Kconfig (CONFIG_WISUN_*, "Network" and "PHY and channel plan" menus). The
 * TI SDK takes the same values from the SysConfig generated
 * ti_wisunfan_config.h.
 */
#if defined(CONFIG_WISUN_NETWORK_SIZE_LARGE)
#define WISUN_TI_NETWORK_PROFILE CONFIG_NETWORK_SIZE_LARGE
#define WISUN_NS_NETWORK_SIZE    NETWORK_SIZE_LARGE
#elif defined(CONFIG_WISUN_NETWORK_SIZE_MEDIUM)
#define WISUN_TI_NETWORK_PROFILE CONFIG_NETWORK_SIZE_MEDIUM
#define WISUN_NS_NETWORK_SIZE    NETWORK_SIZE_MEDIUM
#else
#define WISUN_TI_NETWORK_PROFILE CONFIG_NETWORK_SIZE_SMALL
#define WISUN_NS_NETWORK_SIZE    NETWORK_SIZE_SMALL
#endif

/* Wi-SUN channel function codes: 0 fixed channel, 2 DH1CF hopping */
#if defined(CONFIG_WISUN_CHANNEL_FUNCTION_FIXED)
#define WISUN_CHANNEL_FUNCTION 0
#define WISUN_FIXED_CHANNEL    CONFIG_WISUN_FIXED_CHANNEL
#else
#define WISUN_CHANNEL_FUNCTION 2
#define WISUN_FIXED_CHANNEL    0
#endif

/* TI proprietary channel page of the sub-1 GHz FSK PHYs */
#define WISUN_CHANNEL_PAGE 9

/*
 * Channel mask with channels 0 .. CONFIG_WISUN_CHANNEL_COUNT - 1 set, LSB of
 * byte 0 being channel 0.
 */
#define WISUN_MASK_BYTE(i)                                                                 \
	((CONFIG_WISUN_CHANNEL_COUNT >= 8 * ((i) + 1))                                     \
		 ? 0xFF                                                                    \
		 : ((CONFIG_WISUN_CHANNEL_COUNT > 8 * (i))                                 \
			    ? (uint8_t)BIT_MASK(CONFIG_WISUN_CHANNEL_COUNT - 8 * (i))      \
			    : 0x00))
#define WISUN_CHANNEL_MASK                                                                 \
	{                                                                                  \
		WISUN_MASK_BYTE(0),  WISUN_MASK_BYTE(1),  WISUN_MASK_BYTE(2),              \
		WISUN_MASK_BYTE(3),  WISUN_MASK_BYTE(4),  WISUN_MASK_BYTE(5),              \
		WISUN_MASK_BYTE(6),  WISUN_MASK_BYTE(7),  WISUN_MASK_BYTE(8),              \
		WISUN_MASK_BYTE(9),  WISUN_MASK_BYTE(10), WISUN_MASK_BYTE(11),             \
		WISUN_MASK_BYTE(12), WISUN_MASK_BYTE(13), WISUN_MASK_BYTE(14),             \
		WISUN_MASK_BYTE(15), WISUN_MASK_BYTE(16),                                  \
	}

BUILD_ASSERT(CHANNEL_BITMAP_SIZE == 17, "WISUN_CHANNEL_MASK lists 17 bytes");
BUILD_ASSERT(CONFIG_WISUN_CHANNEL_COUNT <= 8 * CHANNEL_BITMAP_SIZE);

/* FSK operating mode code of a FAN 1.1 PhyModeId (Kconfig.phy) */
#define WISUN_OPERATING_MODE_OF(phy_mode_id)                                               \
	((phy_mode_id) == 1   ? OPERATING_MODE_1a                                          \
	 : (phy_mode_id) == 2 ? OPERATING_MODE_1b                                          \
	 : (phy_mode_id) == 3 ? OPERATING_MODE_2a                                          \
	 : (phy_mode_id) == 4 ? OPERATING_MODE_2b                                          \
	 : (phy_mode_id) == 5 ? OPERATING_MODE_3                                           \
	 : (phy_mode_id) == 6 ? OPERATING_MODE_4a                                          \
	 : (phy_mode_id) == 7 ? OPERATING_MODE_4b                                          \
	 : (phy_mode_id) == 8 ? OPERATING_MODE_5                                           \
			      : 0)

/* SUN OFDM PhyModeIds rcp_host_helpers.c maps to an RCP PHY: option 1 MCS3..6
 * (0x23..0x26) and option 2 MCS5 and 6 (0x35, 0x36)
 */
#define WISUN_PHY_IS_OFDM_O1                                                               \
	(CONFIG_WISUN_PHY_MODE_ID >= 0x23 && CONFIG_WISUN_PHY_MODE_ID <= 0x26)
#define WISUN_PHY_IS_OFDM_O2                                                               \
	(CONFIG_WISUN_PHY_MODE_ID == 0x35 || CONFIG_WISUN_PHY_MODE_ID == 0x36)
#define WISUN_PHY_IS_OFDM (WISUN_PHY_IS_OFDM_O1 || WISUN_PHY_IS_OFDM_O2)

/*
 * The stack works from the operating mode, the RCP from the PhyModeId (PHY_INIT
 * rate and modulation index, rcp_host_helpers.c): a custom PHY must keep them
 * on the same FSK mode. With OFDM the stack works from the PhyModeId as well and
 * does not use the operating mode.
 */
BUILD_ASSERT(WISUN_PHY_IS_OFDM ||
	     WISUN_OPERATING_MODE_OF(CONFIG_WISUN_PHY_MODE_ID) == CONFIG_WISUN_OPERATING_MODE,
	     "CONFIG_WISUN_OPERATING_MODE and CONFIG_WISUN_PHY_MODE_ID name different PHYs");
BUILD_ASSERT(CONFIG_WISUN_PHY_MODE_ID <= 8 || WISUN_PHY_IS_OFDM,
	     "CONFIG_WISUN_PHY_MODE_ID: 1..8 (FSK), 35..38 (OFDM option 1 MCS3..6) or "
	     "53, 54 (OFDM option 2 MCS5, 6)");
/* NA OFDM plans, known to the stack by their plan ID only: option 1 on plan 5
 * (903.2 MHz, 1200 kHz, 21 channels), option 2 on plan 4 (902.8 MHz, 800 kHz, 32)
 */
BUILD_ASSERT(!WISUN_PHY_IS_OFDM ||
	     (IS_ENABLED(CONFIG_WISUN_CHANNEL_PLAN_BY_ID) && CONFIG_WISUN_REGULATORY_DOMAIN == 1 &&
	      CONFIG_WISUN_CHANNEL_PLAN_ID == (WISUN_PHY_IS_OFDM_O1 ? 5 : 4)),
	     "OFDM needs one of the CONFIG_WISUN_PHY_NA_OFDM_* choices");
BUILD_ASSERT(sizeof(CONFIG_WISUN_NETWORK_NAME) > 1 &&
	     sizeof(CONFIG_WISUN_NETWORK_NAME) <= MAX_NETWORK_NAME_SIZE,
	     "CONFIG_WISUN_NETWORK_NAME must have 1 to 32 characters");
BUILD_ASSERT(CONFIG_WISUN_BROADCAST_INTERVAL_MS > CONFIG_WISUN_BROADCAST_DWELL_MS,
	     "the broadcast interval must be larger than the broadcast dwell interval");

/* application.c (Linux router): ti_wisun_config, ti_br_config, cfg_props */
ti_wisun_config_t ti_wisun_config = {
	.rapid_join = FEATURE_RAPID_JOIN_ENABLE,
	.network_size_config = WISUN_TI_NETWORK_PROFILE,
	.mpl_low_latency = FEATURE_MPL_LOW_LATENCY_ENABLE,
	.rapid_disconnect_detect_br = FEATURE_RAPID_DISCONNECT_DETECT_BR_SEC,
	.rapid_disconnect_detect_rn = FEATURE_RAPID_DISCONNECT_DETECT_RN_SEC,
	.auth_type = NETWORK_AUTH_TYPE,
	/* Key exchange: keys come from the border router (EAP-TLS + 4-way handshake).
	 * Pre-shared key levels: fixed_gtk_keys is filled by preshared_keys_apply().
	 */
	.use_fixed_gtk_keys = false,
	.force_star_topology = FEATURE_FORCE_STAR_TOPOLOGY,
	.use_dhcp_solicit_for_renew = true,
};

/* Unused by non-border routers */
ti_br_config_t ti_br_config;

configurable_props_t cfg_props = {
	.ccaDefaultdBm = CONFIG_WISUN_CCA_THRESHOLD_DBM,
	.phyTxPower = CONFIG_WISUN_TX_POWER_DBM,
	.uc_channel_function = WISUN_CHANNEL_FUNCTION,
	.uc_channel_list = WISUN_CHANNEL_MASK,
	.uc_fixed_channel = WISUN_FIXED_CHANNEL,
	.uc_dwell_interval = CONFIG_WISUN_UNICAST_DWELL_MS,
	.bc_channel_function = WISUN_CHANNEL_FUNCTION,
	.bc_channel_list = WISUN_CHANNEL_MASK,
	.bc_fixed_channel = WISUN_FIXED_CHANNEL,
	.bc_interval = CONFIG_WISUN_BROADCAST_INTERVAL_MS,
	.bc_dwell_interval = CONFIG_WISUN_BROADCAST_DWELL_MS,
	.async_channel_list = WISUN_CHANNEL_MASK,
	.pan_id = CONFIG_WISUN_PAN_ID,
	.network_name = CONFIG_WISUN_NETWORK_NAME,
	.wisun_device_type = MESH_DEVICE_TYPE_WISUN_ROUTER,
	.ch0_center_frequency = CONFIG_WISUN_CH0_CENTER_FREQ_KHZ,
	.config_channel_spacing = CONFIG_WISUN_CHANNEL_SPACING_KHZ,
	.config_number_of_channels = CONFIG_WISUN_CHANNEL_COUNT,
	.config_phy_id = CONFIG_WISUN_PHY_MODE_ID,
	.config_reg_domain = CONFIG_WISUN_REGULATORY_DOMAIN,
	.operating_class = CONFIG_WISUN_OPERATING_CLASS,
	.operating_mode = CONFIG_WISUN_OPERATING_MODE,
	.fan_support_version = 1,
	/* 1: advertise channel 0 / spacing / count (custom and 863-876 MHz plans);
	 * 2: regulatory domain + channel plan ID (OFDM plans 4 and 5)
	 */
	.config_chan_plan = IS_ENABLED(CONFIG_WISUN_CHANNEL_PLAN_BY_ID)	 ? 2
			    : IS_ENABLED(CONFIG_WISUN_EXPLICIT_CHANNEL_PLAN) ? 1
									     : 0,
	/* Plan from domain + class (FAN 1.0), as in the TI applications, or the plan ID */
	.config_chan_plan_id =
		IS_ENABLED(CONFIG_WISUN_CHANNEL_PLAN_BY_ID) ? CONFIG_WISUN_CHANNEL_PLAN_ID : 255,
	.hwaddr = CONFIG_INVALID_HWADDR,
#ifdef WISUN_FAN_CORE_1_1
	.mdr_enable = 0,
	.num_phy_mode = 1,
	.Phy_Mode_Id = {CONFIG_WISUN_PHY_MODE_ID},
#endif
	.channel_page = WISUN_CHANNEL_PAGE,
	.rx_on_when_idle = true,
	.ffd = false,
	.regulatory_channel_list = WISUN_CHANNEL_MASK,
};

/* Globals the stack expects from the application (Linux main.cpp / application.c) */
bool ncp_enabled;
bool disable_ns_messages;

extern bool extAddrFlag;
extern uint8_t deviceExtAddr[8];
extern int8_t NanostackTiRfPhy_rf_register(void);
extern void rcp_init(void);
extern void processIncomingAresp(void);

/* -------------------------------------------------------- connection state */

static volatile enum wisun_router_state router_state = WISUN_ROUTER_STATE_INIT;
static int8_t interface_id = -1;
static K_SEM_DEFINE(connected_sem, 0, 1);
static atomic_t router_started;

static wisun_router_state_cb_t state_cb;
static void *state_cb_data;

void wisun_router_state_cb_set(wisun_router_state_cb_t cb, void *user_data)
{
	state_cb_data = user_data;
	state_cb = cb;
}

static void set_state(enum wisun_router_state state)
{
	wisun_router_state_cb_t cb = state_cb;

	router_state = state;
	if (cb != NULL) {
		cb(state, state_cb_data);
	}
}

enum wisun_router_state wisun_router_state_get(void)
{
	return router_state;
}

int wisun_router_join_state_get(void)
{
	ws_stack_info_t info;
	int ret;

	if (interface_id < 0) {
		return 0;
	}
	eventOS_scheduler_mutex_wait();
	ret = ws_stack_info_get(interface_id, &info);
	eventOS_scheduler_mutex_release();

	return ret == 0 ? info.join_state : 0;
}

int8_t wisun_router_interface_id(void)
{
	return interface_id;
}

static void log_addr(const char *what, int8_t if_id, net_address_t type)
{
	uint8_t a[16];

	if (arm_net_address_get(if_id, type, a) != 0) {
		return;
	}
	LOG_INF("%s %02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x", what,
		a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12],
		a[13], a[14], a[15]);
}

/* Join status callback (application.c nanostackNetworkHandler) */
void nanostackNetworkHandler(mesh_connection_status_t status)
{
	switch (status) {
	case MESH_CONNECTED:
	case MESH_CONNECTED_LOCAL:
	case MESH_CONNECTED_GLOBAL:
		LOG_INF("Wi-SUN router joined the PAN (status %d)", status);
		log_addr("link-local", interface_id, ADDR_IPV6_LL);
		log_addr("global", interface_id, ADDR_IPV6_GP);
		set_state(WISUN_ROUTER_STATE_CONNECTED);
		k_sem_give(&connected_sem);
		break;
	case MESH_BOOTSTRAP_STARTED:
	case MESH_BOOTSTRAP_FAILED:
		LOG_INF("Wi-SUN router joining (status %d)", status);
		set_state(WISUN_ROUTER_STATE_JOINING);
		break;
	default:
		LOG_WRN("Wi-SUN router disconnected (status %d)", status);
		set_state(WISUN_ROUTER_STATE_DISCONNECTED);
		break;
	}
}

/* --------------------------------------------------------------- RCP tasklet */

static int8_t rcp_tasklet_id = -1;

/* Called by mt_msg.c for every AREQ queued from the RCP (TRX link thread) */
void platformRcpAReqRxedSignal(uintptr_t arg)
{
	arm_event_s event = {
		.sender = 0,
		.receiver = rcp_tasklet_id,
		.priority = ARM_LIB_HIGH_PRIORITY_EVENT,
		.event_type = RCP_RX_ARESP_FROM_MAC_EVENT,
		.event_id = 0,
		.event_data = arg,
	};

	if (rcp_tasklet_id < 0) {
		LOG_WRN("AREQ before the RCP tasklet exists");
		return;
	}
	if (eventOS_event_send(&event) != 0) {
		LOG_ERR("event queue full, AREQ dropped");
	}
}

static void rcp_tasklet(arm_event_s *event)
{
	switch ((arm_library_event_type_e)event->event_type) {
	case ARM_LIB_TASKLET_INIT_EVENT:
		rcp_tasklet_id = event->receiver;
		break;
	case RCP_RX_ARESP_FROM_MAC_EVENT:
		processIncomingAresp();
		break;
	default:
		break;
	}
}

static void rcp_tasklet_start(void)
{
	eventOS_scheduler_mutex_wait();
	(void)eventOS_event_handler_create(&rcp_tasklet, ARM_LIB_TASKLET_INIT_EVENT);
	eventOS_scheduler_mutex_release();
}

/* ------------------------------------------- configure / bringup / connect */

static int configure(void)
{
	int ret;

	ret = ws_management_network_name_set(interface_id, cfg_props.network_name);
	if (ret < 0) {
		return ret;
	}
	ret = ws_management_regulatory_domain_set(interface_id, cfg_props.config_reg_domain,
						  cfg_props.operating_class,
						  cfg_props.operating_mode);
	if (ret < 0) {
		return ret;
	}
	ret = ws_management_fhss_unicast_channel_function_configure(
		interface_id, cfg_props.uc_channel_function, cfg_props.uc_fixed_channel,
		cfg_props.uc_dwell_interval);
	if (ret < 0) {
		return ret;
	}
	ret = ws_management_fhss_broadcast_channel_function_configure(
		interface_id, cfg_props.bc_channel_function, cfg_props.bc_fixed_channel,
		cfg_props.bc_dwell_interval, cfg_props.bc_interval);
	if (ret < 0) {
		return ret;
	}
	ret = ws_management_channel_mask_set(interface_id, cfg_props.uc_channel_list, NULL);
	if (ret < 0) {
		return ret;
	}
	return ws_management_network_size_set(interface_id, WISUN_NS_NETWORK_SIZE);
}

static int bringup(void)
{
	int8_t device_id = NanostackTiRfPhy_rf_register();

	if (device_id < 0) {
		LOG_ERR("PHY driver registration failed (%d)", device_id);
		return -EIO;
	}

	/*
	 * rcp_host_helpers.c announces RF_MTU = 2047 (Linux host value). The
	 * CC1407 RCP carries at most a 704 byte PSDU, so cap it before the MAC
	 * (ns_sw_mac_create) sizes its buffers from it.
	 */
	arm_device_driver_list_s *drv = arm_net_phy_driver_pointer(device_id);

	if (drv != NULL && drv->phy_driver != NULL &&
	    drv->phy_driver->phy_MTU > CONFIG_WISUN_RCP_HOST_PHY_MTU) {
		LOG_INF("PHY MTU %u -> %u (RCP limit)", drv->phy_driver->phy_MTU,
			CONFIG_WISUN_RCP_HOST_PHY_MTU);
		drv->phy_driver->phy_MTU = CONFIG_WISUN_RCP_HOST_PHY_MTU;
	}
	/* After the RF is up, seed from it (application.c) */
	randLIB_seed_random();
	wisun_tasklet_init();
	interface_id = wisun_tasklet_network_init(device_id);
	if (interface_id < 0) {
		LOG_ERR("wisun_tasklet_network_init failed (%d)", interface_id);
		return -EIO;
	}
	return 0;
}

/* ----------------------------------------------------------------- startup */

/*
 * Clears the channels listed in spec ("0-3,64,100-102") from mask. Returns
 * the number of channels cleared, or -EINVAL for a malformed list (mask is
 * then left unchanged).
 */
static int channels_exclude(uint8_t mask[CHANNEL_BITMAP_SIZE], const char *spec)
{
	uint8_t out[CHANNEL_BITMAP_SIZE];
	const char *p = spec;
	int cleared = 0;

	memcpy(out, mask, sizeof(out));
	while (*p != '\0') {
		char *end;
		unsigned long first = strtoul(p, &end, 10);
		unsigned long last = first;

		if (end == p) {
			return -EINVAL;
		}
		p = end;
		if (*p == '-') {
			p++;
			last = strtoul(p, &end, 10);
			if (end == p) {
				return -EINVAL;
			}
			p = end;
		}
		if (first > last || last >= CONFIG_WISUN_CHANNEL_COUNT) {
			return -EINVAL;
		}
		for (unsigned long ch = first; ch <= last; ch++) {
			if (out[ch / 8] & BIT(ch % 8)) {
				out[ch / 8] &= (uint8_t)~BIT(ch % 8);
				cleared++;
			}
		}
		while (*p == ' ') {
			p++;
		}
		if (*p == ',') {
			p++;
		} else if (*p != '\0') {
			return -EINVAL;
		}
		while (*p == ' ') {
			p++;
		}
	}
	memcpy(mask, out, sizeof(out));
	return cleared;
}

/* Channels the regulatory domain forbids (JP: the low end of each plan; BZ: the middle).
 * Nanostack applies this list to the schedule it advertises and to every neighbour's, but
 * the RCP hops on what cfg_props tells it. Unless both use the same list the RCP listens
 * on a longer hopping sequence than the one its neighbours aim at, and no unicast frame
 * gets through (seen as a JP join that hears adverts and never completes EAPOL).
 */
static int channel_masks_regulatory(void)
{
	uint8_t reg[CHANNEL_BITMAP_SIZE];
	int removed = 0;

	if (ws_generate_channel_list(reg, CONFIG_WISUN_CHANNEL_COUNT, cfg_props.config_reg_domain,
				     cfg_props.operating_class,
				     cfg_props.config_chan_plan_id) < 0) {
		return -EINVAL;
	}
	for (int ch = 0; ch < CONFIG_WISUN_CHANNEL_COUNT; ch++) {
		if ((reg[ch / 8] & BIT(ch % 8)) == 0) {
			removed++;
		}
	}
	for (int i = 0; i < CHANNEL_BITMAP_SIZE; i++) {
		cfg_props.uc_channel_list[i] &= reg[i];
		cfg_props.bc_channel_list[i] &= reg[i];
		cfg_props.async_channel_list[i] &= reg[i];
	}
	return removed;
}

/* Host MAC source filter (rcp_host/rcp/rcp_host_helpers.c) */
extern uint8_t mac_filter_list_mode;
extern bool mac_filter_list_add_addr(uint8_t addr[8]);
#define WISUN_MAC_FILTER_ALLOW 1
#define WISUN_MAC_FILTER_DENY  2

/* CONFIG_WISUN_MAC_ALLOW_LIST / CONFIG_WISUN_MAC_DENY_LIST: the host MAC drops frames by
 * source address. Each address is entered in both byte orders, so the list does not depend
 * on the order the MAC keeps a source address in.
 */
static int mac_filter_list_parse(const char *p, const char *what)
{
	int count = 0;

	while (*p != '\0') {
		uint8_t eui[8], rev[8];

		if (*p == ',' || *p == ' ') {
			p++;
			continue;
		}
		if (strlen(p) < 16 || hex2bin(p, 16, eui, sizeof(eui)) != sizeof(eui)) {
			return -EINVAL;
		}
		p += 16;
		if (*p != '\0' && *p != ',' && *p != ' ') {
			return -EINVAL;
		}
		for (int i = 0; i < 8; i++) {
			rev[i] = eui[7 - i];
		}
		if (!mac_filter_list_add_addr(eui) || !mac_filter_list_add_addr(rev)) {
			return -ENOMEM;
		}
		LOG_INF("MAC %s list: %02x%02x%02x%02x%02x%02x%02x%02x", what, eui[0], eui[1],
			eui[2], eui[3], eui[4], eui[5], eui[6], eui[7]);
		count++;
	}
	return count;
}

BUILD_ASSERT(sizeof(CONFIG_WISUN_MAC_ALLOW_LIST) == 1 || sizeof(CONFIG_WISUN_MAC_DENY_LIST) == 1,
	     "set CONFIG_WISUN_MAC_ALLOW_LIST or CONFIG_WISUN_MAC_DENY_LIST, not both");

static int mac_filter_list_apply(void)
{
	int count;

	count = mac_filter_list_parse(CONFIG_WISUN_MAC_ALLOW_LIST, "allow");
	if (count > 0) {
		mac_filter_list_mode = WISUN_MAC_FILTER_ALLOW;
		LOG_WRN("MAC allow list on: frames from %d neighbour(s) only", count);
	}
	if (count != 0) {
		return count;
	}
	count = mac_filter_list_parse(CONFIG_WISUN_MAC_DENY_LIST, "deny");
	if (count > 0) {
		mac_filter_list_mode = WISUN_MAC_FILTER_DENY;
		LOG_WRN("MAC deny list on: frames from %d neighbour(s) dropped", count);
	}
	return count;
}

static int channel_masks_apply(void)
{
	int n;

	n = channel_masks_regulatory();
	if (n < 0) {
		LOG_ERR("no regulatory channel list for this domain/class/plan");
		return n;
	}
	if (n > 0) {
		LOG_INF("regulatory domain: %d of %d channels not used", n,
			CONFIG_WISUN_CHANNEL_COUNT);
	}

	n = mac_filter_list_apply();
	if (n < 0) {
		LOG_ERR("CONFIG_WISUN_MAC_ALLOW_LIST / _DENY_LIST: bad or too long address list");
		return n;
	}

	n = channels_exclude(cfg_props.uc_channel_list, CONFIG_WISUN_UNICAST_EXCLUDED_CHANNELS);
	if (n < 0) {
		LOG_ERR("CONFIG_WISUN_UNICAST_EXCLUDED_CHANNELS \"%s\": bad channel list",
			CONFIG_WISUN_UNICAST_EXCLUDED_CHANNELS);
		return n;
	}
	if (n > 0) {
		LOG_INF("unicast hopping: %d channel(s) excluded", n);
	}
	n = channels_exclude(cfg_props.async_channel_list, CONFIG_WISUN_ASYNC_EXCLUDED_CHANNELS);
	if (n < 0) {
		LOG_ERR("CONFIG_WISUN_ASYNC_EXCLUDED_CHANNELS \"%s\": bad channel list",
			CONFIG_WISUN_ASYNC_EXCLUDED_CHANNELS);
		return n;
	}
	if (n > 0) {
		LOG_INF("asynchronous frames: %d channel(s) excluded", n);
	}
	return 0;
}

#ifdef CONFIG_WISUN_SECURITY_PRESHARED_KEY
BUILD_ASSERT(sizeof(CONFIG_WISUN_PRESHARED_KEY_1) == 33 &&
	     sizeof(CONFIG_WISUN_PRESHARED_KEY_2) == 33 &&
	     sizeof(CONFIG_WISUN_PRESHARED_KEY_3) == 33 &&
	     sizeof(CONFIG_WISUN_PRESHARED_KEY_4) == 33,
	     "each CONFIG_WISUN_PRESHARED_KEY_n must have 32 hexadecimal digits");

/* CONFIG_WISUN_PRESHARED_KEY_1..4 (hex strings) into the stack configuration */
static int preshared_keys_apply(void)
{
	static const char *const keys[4] = {
		CONFIG_WISUN_PRESHARED_KEY_1, CONFIG_WISUN_PRESHARED_KEY_2,
		CONFIG_WISUN_PRESHARED_KEY_3, CONFIG_WISUN_PRESHARED_KEY_4,
	};

	for (int i = 0; i < 4; i++) {
		if (hex2bin(keys[i], 32, ti_wisun_config.fixed_gtk_keys[i], 16) != 16) {
			LOG_ERR("pre-shared key %d is not 32 hexadecimal digits", i + 1);
			return -EINVAL;
		}
	}
	return 0;
}
#endif

int wisun_router_start(void)
{
	int ret;

	if (!atomic_cas(&router_started, 0, 1)) {
		return -EALREADY;
	}

#ifdef WISUN_NCP_ENABLE
	/* Datagrams that are not for the stack's own services go to the host */
	ncp_enabled = true;
#endif

	LOG_INF("Wi-SUN router node: PAN 0x%04x, network \"%s\"", cfg_props.pan_id,
		cfg_props.network_name);
	LOG_INF("PHY: domain %u, class %u, mode 0x%02x, PhyModeId %u, plan %u%s: "
		"%u kHz + n x %u kHz, %u channels",
		cfg_props.config_reg_domain, cfg_props.operating_class, cfg_props.operating_mode,
		cfg_props.config_phy_id, CONFIG_WISUN_CHANNEL_PLAN_ID,
		cfg_props.config_chan_plan == 1 ? " (explicit)" : "", cfg_props.ch0_center_frequency,
		cfg_props.config_channel_spacing, cfg_props.config_number_of_channels);

	ret = channel_masks_apply();
	if (ret < 0) {
		atomic_set(&router_started, 0);
		return ret;
	}
#ifdef CONFIG_WISUN_SECURITY_PRESHARED_KEY
	ret = preshared_keys_apply();
	if (ret < 0) {
		atomic_set(&router_started, 0);
		return ret;
	}
#endif

	/* The stack reads its saved state while it comes up: bind NV first */
	wisun_nv_init();
	if (!wisun_nv_is_persistent()) {
		LOG_WRN("no persistent storage: full join after every reset");
	}

	/* main.cpp: mesh_system_init() starts the HAL and the event loop thread */
	mesh_system_init();

	MT_MSG_init();
	rcp_tasklet_start();

	ret = trx_link_zephyr_init(MT_MSG_rx_bytes);
	if (ret < 0) {
		LOG_ERR("TRX link init failed (%d)", ret);
		set_state(WISUN_ROUTER_STATE_ERROR);
		return ret;
	}

	/* main.cpp: repeat RCP_INIT until RCP_INIT_CNF delivers the EUI-64 */
	set_state(WISUN_ROUTER_STATE_RCP_INIT);
	for (;;) {
		bool ready;

		eventOS_scheduler_mutex_wait();
		rcp_init();
		eventOS_scheduler_mutex_release();

		k_sleep(K_MSEC(CONFIG_WISUN_RCP_HOST_RCP_INIT_RETRY_MS));

		platform_enter_critical();
		ready = extAddrFlag;
		platform_exit_critical();
		if (ready) {
			break;
		}
		LOG_INF("waiting for RCP_INIT_CNF");
	}
	LOG_INF("RCP EUI-64 %02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x", deviceExtAddr[0],
		deviceExtAddr[1], deviceExtAddr[2], deviceExtAddr[3], deviceExtAddr[4],
		deviceExtAddr[5], deviceExtAddr[6], deviceExtAddr[7]);

	/*
	 * application.c mainThread: configure (interface_id still -1, so the
	 * settings go to the global ws_cfg defaults the interface picks up at
	 * init), then bringup and connect under the stack lock.
	 */
	eventOS_scheduler_mutex_wait();
	ret = configure();
	if (ret < 0) {
		LOG_ERR("Wi-SUN configuration rejected (%d)", ret);
	} else {
		ret = bringup();
	}
	if (ret == 0) {
		set_state(WISUN_ROUTER_STATE_JOINING);
		if (wisun_tasklet_connect(nanostackNetworkHandler, interface_id) < 0) {
			LOG_ERR("wisun_tasklet_connect failed");
			ret = -EIO;
		}
	}
	eventOS_scheduler_mutex_release();

	if (ret < 0) {
		set_state(WISUN_ROUTER_STATE_ERROR);
		return ret;
	}
	LOG_INF("join started, waiting for the border router");
	return 0;
}

int wisun_router_wait_connected(k_timeout_t timeout)
{
	return k_sem_take(&connected_sem, timeout);
}

void wisun_router_log_stats(void)
{
	char mt[224];

	/* The link modules log at warning level by default: report from here */
	MT_MSG_stats_snprint(mt, sizeof(mt));
	LOG_INF("MT stats: %s", mt);
	trx_link_zephyr_log_stats();
#ifdef CONFIG_WISUN_RCP_HOST_HEAP_STATS
	const mem_stat_t *m = ns_dyn_mem_get_mem_stat();

	if (m != NULL) {
		LOG_INF("heap stats: size=%u used=%u max=%u blocks=%u alloc_fail=%u",
			(unsigned int)m->heap_sector_size,
			(unsigned int)m->heap_sector_allocated_bytes,
			(unsigned int)m->heap_sector_allocated_bytes_max,
			(unsigned int)m->heap_sector_alloc_cnt,
			(unsigned int)m->heap_alloc_fail_cnt);
	}
#endif
}

/* ------------------------------------------------- addresses and raw IPv6 */

int wisun_router_ip6_addr_get(enum wisun_router_addr_type type, uint8_t addr[16])
{
	int8_t ret;

	if (interface_id < 0) {
		return -ENOENT;
	}
	eventOS_scheduler_mutex_wait();
	ret = arm_net_address_get(interface_id,
				  type == WISUN_ROUTER_ADDR_GLOBAL ? ADDR_IPV6_GP : ADDR_IPV6_LL,
				  addr);
	eventOS_scheduler_mutex_release();

	return ret == 0 ? 0 : -ENOENT;
}

#ifdef WISUN_NCP_ENABLE

/*
 * Host IPv6 hooks of the stack (TI's NCP path, Common_Protocols/ipv6.c, udp.c,
 * icmpv6.c): the stack hands over every datagram addressed to this node that
 * its own services do not consume, and takes complete datagrams to route.
 */
extern otError nanostack_process_stream_net_from_host(uint8_t *framePtr, uint16_t payload_length);

static wisun_router_ip6_receive_cb_t ip6_rx_cb;
static void *ip6_rx_cb_data;

void wisun_router_ip6_receive_cb_set(wisun_router_ip6_receive_cb_t cb, void *user_data)
{
	ip6_rx_cb_data = user_data;
	ip6_rx_cb = cb;
}

/* Nanostack event loop, stack lock held. The caller frees buf. */
void nanostack_process_stream_net_from_stack(buffer_t *buf)
{
	wisun_router_ip6_receive_cb_t cb = ip6_rx_cb;

	/* 0xFFFF: the buffer never went through ipv6_forwarding_up() */
	if (cb == NULL || buf == NULL || buf->ipv6_buf_ptr == 0xFFFF) {
		return;
	}
	if (buffer_ipv6_length(buf) <= 0) {
		return;
	}
	cb(buffer_ipv6_pointer(buf), (uint16_t)buffer_ipv6_length(buf), ip6_rx_cb_data);
}

/* Source-route table updates are only of interest to a border router host */
void nanostack_process_routing_table_update_from_stack(uint8_t changed_info, uint8_t *prefix,
						       uint8_t len_prefix, uint8_t *addr_nexthop,
						       uint32_t lifetime)
{
	ARG_UNUSED(changed_info);
	ARG_UNUSED(prefix);
	ARG_UNUSED(len_prefix);
	ARG_UNUSED(addr_nexthop);
	ARG_UNUSED(lifetime);
}

#if CONFIG_WISUN_RCP_HOST_IP6_SEND_WAIT_MS > 0
/* Datagrams refused because the heap stayed full for the whole wait */
static uint32_t ip6_send_refused;

/*
 * A queued datagram costs about twice its length on the heap (the IPv6 buffer
 * and the MAC frame built from it). Take it only while that leaves the reserve
 * below the limit at which nsdynmemLIB refuses temporary allocations.
 */
static bool ip6_send_has_room(uint16_t len)
{
	const mem_stat_t *m = ns_dyn_mem_get_mem_stat();
	uint32_t limit;
	uint32_t needed;

	if (m == NULL) {
		return true;
	}
	limit = m->heap_sector_size / 100U * 95U;

	needed = m->heap_sector_allocated_bytes + 2U * len +
		 CONFIG_WISUN_RCP_HOST_IP6_SEND_HEAP_RESERVE;

	return needed <= limit;
}
#endif

int wisun_router_ip6_send(const uint8_t *data, uint16_t len)
{
	otError err;

#if CONFIG_WISUN_RCP_HOST_IP6_SEND_WAIT_MS > 0
	int64_t end = k_uptime_get() + CONFIG_WISUN_RCP_HOST_IP6_SEND_WAIT_MS;

	while (!ip6_send_has_room(len)) {
		if (k_uptime_get() >= end) {
			ip6_send_refused++;
			return -ENOMEM;
		}
		k_sleep(K_MSEC(2));
	}
#endif

	eventOS_scheduler_mutex_wait();
	err = nanostack_process_stream_net_from_host((uint8_t *)data, len);
	eventOS_scheduler_mutex_release();

	switch (err) {
	case OT_ERROR_NONE:
		return 0;
	case OT_ERROR_NO_BUFS:
		return -ENOMEM;
	default:
		return -ENETDOWN;
	}
}

#else /* WISUN_NCP_ENABLE */

void wisun_router_ip6_receive_cb_set(wisun_router_ip6_receive_cb_t cb, void *user_data)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(user_data);
}

int wisun_router_ip6_send(const uint8_t *data, uint16_t len)
{
	ARG_UNUSED(data);
	ARG_UNUSED(len);

	return -ENOTSUP;
}

#endif /* WISUN_NCP_ENABLE */
