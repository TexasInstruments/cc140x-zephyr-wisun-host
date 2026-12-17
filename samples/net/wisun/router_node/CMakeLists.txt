# Copyright (c) 2026 Texas Instruments Incorporated
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

# The CC1407 BoosterPack on the host board: boards/shields/ti_bp_em_cc1407
if(NOT "ti_bp_em_cc1407" IN_LIST SHIELD)
  list(APPEND SHIELD ti_bp_em_cc1407)
endif()

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(wisun_router_node)

target_sources(app PRIVATE src/main.c)

if(CONFIG_ROUTER_NODE_COAP_LED)
  target_sources(app PRIVATE src/coap_led.c)
  # The resources of the CoAP service
  zephyr_linker_sources(DATA_SECTIONS sections-ram.ld)
  zephyr_iterable_section(NAME coap_resource_router_node_coap
    GROUP DATA_REGION ${XIP_ALIGN_WITH_INPUT})
endif()

# Main RAM keeps room for the libc heap that mbed TLS allocates from during the EAP-TLS join:
# the X.509 signature check fails (TLS error -9984) with 17 KB free and passes with 21 KB.
# With the IP stack, TCP and zperf in the image, move their static pools (.bss and .noinit)
# and the MT message pools to the second RAM bank, next to the stack heap.
if(CONFIG_NETWORKING AND CONFIG_WISUN_RCP_HOST_HEAP_IN_SRAM1)
  foreach(f
      modules/ti-wisun-nanostack/platform/mt/mt_msg.c
      subsys/logging/log_core.c
      subsys/net/ip/ipv6_nbr.c
      subsys/net/ip/route.c
      subsys/net/lib/zperf/zperf_session.c)
    zephyr_code_relocate(FILES ${ZEPHYR_BASE}/${f} LOCATION SRAM1_BSS NOKEEP)
  endforeach()
  foreach(f subsys/net/ip/net_pkt.c subsys/net/ip/tcp.c)
    zephyr_code_relocate(FILES ${ZEPHYR_BASE}/${f} LOCATION SRAM1_BSS_NOINIT NOKEEP)
  endforeach()
endif()
