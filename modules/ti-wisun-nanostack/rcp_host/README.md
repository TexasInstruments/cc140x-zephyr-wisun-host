# TI Wi-SUN RCP host files (vendor code)

Host side of TI's split-MAC RCP protocol for the Wi-SUN FAN stack. These files
are copies from `lprf-dallas-wisunfan`, unmodified except for the local patches
listed below; Zephyr-specific code lives in `modules/ti-wisun-nanostack/`.

| Directory | Origin in `lprf-dallas-wisunfan/source/ti/ti_wisunfan/` |
|---|---|
| `rcp/` | `rcp/` |
| `saddr/` | `wisunfan_mac/services/saddr/` |
| `hal/` | `wisunfan_mac/hal/platform/` |
| `osal_port/` | `wisunfan_mac/common/osal_port/` |
| `include/` | `apps/common/include/` |

## Local patches

To report upstream; reapply when these files are refreshed.

| File | Change |
|---|---|
| `rcp/rcp_queue.c`, `rcp/rcp_queue.h` | TX request timeout measured on `eventOS_event_timer_ticks()` from when it is armed, instead of summing the seconds passed to `rcp_queue_slow_timer()`. Those seconds arrive in one batch after the event loop was blocked (EAP-TLS crypto takes about 6 s on a Cortex-M0+), so a request sent just before the batch timed out at once with `MLME_RCP_QUEUE_TIMEOUT` ("EAPOL TX err") while the RCP was still transmitting it. |
| `rcp/rcp_types.h`, `rcp/rcp_host_helpers.c` | SUN OFDM for the layered RCP image: `rcp_mac_config_phy_init` gains `ofdm_option` and `ofdm_mcs` in its two padding bytes (the value stays 16 bytes). Wi-SUN PhyModeIds 0x23..0x26 (option 1 MCS3..6) are sent as RCP PHY id 160 and 0x35, 0x36 (option 2 MCS5, 6) as 161, with `mod_scheme` 2 and the option and MCS, in `RCP_CONFIG_PHY_INIT` and `RCP_CONFIG_PHY_DESCRIPTOR_ID`. Other OFDM modes are not mapped. |
| `rcp/rcp_host_helpers.c` | `macPhyIdStdTable` in Wi-SUN PhyModeId order (1..8 = FSK modes 1a, 1b, 2a, 2b, 3, 4a, 4b, 5), the numbering of the RCP's `APIMAC_*` PHY IDs. The TIMAC order had a 150 kbps h=1 row at 6, so PHY 6..8 sent the rate and modulation index of the next lower row in `RCP_CONFIG_PHY_INIT`: with PHY 8 the RCP radio ran 300 kbps while its MAC and FH timing ran 200 kbps, and the node never joined. |
| `rcp/rcp_host_helpers.c` | `mlme_confirm_handler()` copies `macFrameCounter` from the `MLME_GET` confirm into `mac_parameters->security_frame_counter`, as the stack's own handler in `mac_response_handler.c` does. This file takes the place of that handler and ignored `MLME_GET`, so `mac_helper_key_link_frame_counter_read()` always returned the same counter: the stack never stored the real one, and after a restart the node sent with frame counters its neighbours had already seen (frames dropped as replays, node not reachable until the border router restarted). |
