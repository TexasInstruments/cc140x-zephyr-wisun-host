# Copyright (c) 2026 Texas Instruments Incorporated
# SPDX-License-Identifier: Apache-2.0
#
# Zephyr glue for the TI Wi-SUN Nanostack (same layout as modules/openthread):
# the stack sources are used unchanged from the west project ti-wisun-nanostack
# (modules/lib/ti-wisun-nanostack in the workspace); this directory is added
# by the top level CMakeLists.txt and adds the Zephyr platform layer
# (platform/), the TRX SPI link and MT transport to the CC14xx RCP
# (platform/link, platform/mt) and the stack build configuration headers
# (platform/config). Network settings are Kconfig (CONFIG_WISUN_*) and the
# device credentials are the application's PEM files.
# The TI RCP host files, also unchanged, are in rcp_host/. The application API
# is include/zephyr/net/wisun.h; include/wisun_stack.h is for the Wi-SUN L2.

# Settings backed NV store: independent of the stack so that it can be unit
# tested on its own (tests/modules/ti-wisun-nanostack/nv).
if(CONFIG_WISUN_NV_SETTINGS)
  zephyr_library_named(wisun_nv)
  zephyr_library_sources(platform/nv_settings.c)
  zephyr_library_include_directories(platform/include)
endif()

# RCP link: TRX SPI transport and MT framing to the CC14xx RCP. Independent of
# the stack. WISUN_RCP_HOST selects it.
if(CONFIG_WISUN_RCP_LINK)
  zephyr_library_named(wisun_rcp_link)
  zephyr_library_sources(
    platform/link/trx_spi_core.c
    platform/link/trx_spi_link.c
    platform/link/trx_link_zephyr.c
    platform/mt/mt_msg.c
  )
  zephyr_library_include_directories(
    platform/mt
    platform/link
  )
endif()

if(CONFIG_WISUN_RCP_HOST)

set(WISUN_HOST_DIR ${CMAKE_CURRENT_LIST_DIR})

# The stack sources are the west project ti-wisun-nanostack of west.yml, at
# modules/lib/ti-wisun-nanostack in the workspace. A copy at the same path
# inside the Zephyr tree is used too. -DWISUN_NANOSTACK_DIR=<dir> overrides.
set(wisun_ns_candidates)
if(DEFINED WISUN_NANOSTACK_DIR)
  list(APPEND wisun_ns_candidates ${WISUN_NANOSTACK_DIR})
else()
  if(WEST_TOPDIR)
    list(APPEND wisun_ns_candidates ${WEST_TOPDIR}/modules/lib/ti-wisun-nanostack)
  endif()
  list(APPEND wisun_ns_candidates
    ${ZEPHYR_BASE}/../modules/lib/ti-wisun-nanostack
    ${ZEPHYR_BASE}/modules/lib/ti-wisun-nanostack)
endif()
set(WISUN_NS_ROOT)
foreach(dir ${wisun_ns_candidates})
  if(EXISTS ${dir}/nanostack/sal-stack-nanostack)
    get_filename_component(WISUN_NS_ROOT ${dir} ABSOLUTE)
    break()
  endif()
endforeach()

# Security level: the stack compiles the code of one level in (same build flag
# as the TI SDK's SysConfig option)
if(CONFIG_WISUN_SECURITY_NONE)
  set(WISUN_AUTH_ENABLE_FLAG NO_AUTH_ENABLE)
elseif(CONFIG_WISUN_SECURITY_EUI_JOIN)
  set(WISUN_AUTH_ENABLE_FLAG CUSTOM_EUI_AUTH_ENABLE)
elseif(CONFIG_WISUN_SECURITY_PRESHARED_KEY)
  set(WISUN_AUTH_ENABLE_FLAG PRESHARED_KEY_AUTH_ENABLE)
else()
  set(WISUN_AUTH_ENABLE_FLAG DEFAULT_MBEDTLS_AUTH_ENABLE)
endif()
set(WISUN_RCP_ROOT ${CMAKE_CURRENT_LIST_DIR}/rcp_host)
if(NOT WISUN_NS_ROOT)
  message(FATAL_ERROR
    "Wi-SUN stack sources not found. Searched: ${wisun_ns_candidates}\n"
    "The stack is the west project ti-wisun-nanostack. Fetch it with:\n"
    "  west update ti-wisun-nanostack\n"
    "or pass -DWISUN_NANOSTACK_DIR=<directory of the stack>.")
endif()
message(STATUS "Wi-SUN stack sources: ${WISUN_NS_ROOT}")

# The stack brings its own mbed TLS 2.22 (EAP-TLS) with the standard mbedtls_*
# symbol names. Linking it together with Zephyr's copy fails with hundreds of
# duplicate symbols, so say why here. (Not a Kconfig dependency: MBEDTLS is
# selected from too many places and that creates dependency loops.)
if(CONFIG_MBEDTLS)
  message(FATAL_ERROR
    "CONFIG_WISUN_RCP_HOST cannot be combined with CONFIG_MBEDTLS: the Wi-SUN stack "
    "links its own mbed TLS 2.22. Disable CONFIG_MBEDTLS (and what selects it).")
endif()

include(${WISUN_HOST_DIR}/sources.cmake)

# A stack update that moves files shows up here, not as a compiler error
set(WISUN_NS_MISSING_SOURCES "")
foreach(src ${WISUN_NS_SOURCES} ${WISUN_MBEDTLS_SOURCES})
  if(NOT EXISTS ${WISUN_NS_ROOT}/${src})
    string(APPEND WISUN_NS_MISSING_SOURCES "  ${src}\n")
  endif()
endforeach()
if(NOT WISUN_NS_MISSING_SOURCES STREQUAL "")
  message(FATAL_ERROR
    "Files listed in ${WISUN_HOST_DIR}/sources.cmake are not in the stack checkout:\n"
    "${WISUN_NS_MISSING_SOURCES}")
endif()

set(NS ${WISUN_NS_ROOT}/nanostack)
set(FW ${WISUN_NS_ROOT}/frameworks)
set(TLS ${WISUN_NS_ROOT}/mbedtls)

zephyr_library_named(wisun_rcp_host)

list(TRANSFORM WISUN_NS_SOURCES PREPEND ${WISUN_NS_ROOT}/)
list(TRANSFORM WISUN_MBEDTLS_SOURCES PREPEND ${WISUN_NS_ROOT}/)

# Global symbols of the stack that collide with Zephyr's are renamed for the
# stack sources only (the stack is used unmodified). The Zephyr glue in this
# library keeps the Zephyr meaning of these names.
#   crc16_ccitt: Service_Libs/utils/ns_crc.c vs lib/crc/crc16_sw.c
set(WISUN_NS_SYMBOL_RENAMES
  crc16_ccitt=ns_crc16_ccitt
)
set_property(SOURCE ${WISUN_NS_SOURCES} ${WISUN_MBEDTLS_SOURCES}
  APPEND PROPERTY COMPILE_DEFINITIONS ${WISUN_NS_SYMBOL_RENAMES})

# ns_timer.cpp is plain C; compile it as C so the module needs no C++ runtime
set_source_files_properties(${NS}/sal-stack-nanostack-eventloop/source/ns_timer.cpp
  PROPERTIES LANGUAGE C)

zephyr_library_sources(
  ${WISUN_NS_SOURCES}
  ${WISUN_MBEDTLS_SOURCES}

  # TI RCP host (upper MAC side of the split MAC), unchanged
  ${WISUN_RCP_ROOT}/rcp/rcp_host.c
  ${WISUN_RCP_ROOT}/rcp/rcp_host_helpers.c
  ${WISUN_RCP_ROOT}/rcp/rcp_mcps_sap.c
  ${WISUN_RCP_ROOT}/rcp/rcp_mlme.c
  ${WISUN_RCP_ROOT}/rcp/rcp_queue.c
  ${WISUN_RCP_ROOT}/rcp/rcp_security_mib.c
  ${WISUN_RCP_ROOT}/saddr/saddr.c
  ${WISUN_RCP_ROOT}/osal_port/timac_fhss_config.c

  # Zephyr glue
  wisun_router.c
  wisun_credentials.c
  platform/ns_event_loop_zephyr.c
  platform/arm_hal_zephyr.c
  platform/ns_trace_zephyr.c
  platform/nv_zephyr.c
)

# Order matters: platform/include first so the Zephyr ns_trace.h / mac_assert.h /
# nvintf.h win over any same-named header in the stack tree.
zephyr_library_include_directories(
  include
  platform/include
  platform/include/compat
  platform/config
  platform/mt
  platform/link
  ${WISUN_RCP_ROOT}/rcp
  ${WISUN_RCP_ROOT}/saddr
  ${WISUN_RCP_ROOT}/hal
  ${WISUN_RCP_ROOT}/include

  ${NS}/nanostack-hal-mbed-cmsis-rtos
  ${NS}/sal-stack-nanostack/source/NWK_INTERFACE/Include
  ${NS}/sal-stack-nanostack/source/6LoWPAN/ws
  ${NS}/sal-stack-nanostack/source
  ${NS}/sal-stack-nanostack/source/Service_Libs/CCM_lib/mbedOS
  ${NS}/sal-stack-nanostack/source/6LoWPAN/MAC
  ${NS}/sal-stack-nanostack/source/Common_Protocols
  ${NS}/sal-stack-nanostack/source/Core/include
  ${NS}/sal-stack-nanostack/source/DHCPv6_client
  ${NS}/sal-stack-nanostack/source/libDHCPv6
  ${NS}/sal-stack-nanostack/source/libNET/src
  ${NS}/sal-stack-nanostack/source/Security/PANA
  ${NS}/sal-stack-nanostack/source/Service_Libs/fnv_hash
  ${NS}/sal-stack-nanostack/source/Service_Libs/hmac
  ${NS}/sal-stack-nanostack/source/Service_Libs/load_balance
  ${NS}/sal-stack-nanostack/source/Service_Libs/mdns
  ${NS}/sal-stack-nanostack/source/Service_Libs/mdns/fnet
  ${NS}/sal-stack-nanostack/source/Service_Libs/mdns/fnet/fnet_stack
  ${NS}/sal-stack-nanostack/source/Service_Libs/mdns/fnet/fnet_stack/services/mdns
  ${NS}/sal-stack-nanostack/source/Service_Libs/mdns/fnet/fnet_stack/services/serial
  ${NS}/sal-stack-nanostack/source/Service_Libs/mdns/fnet/fnet_stack/stack
  ${NS}/sal-stack-nanostack/source/Service_Libs/pan_blacklist
  ${NS}/sal-stack-nanostack/source/Service_Libs/utils
  ${NS}/sal-stack-nanostack/source/Service_Libs/whiteboard
  ${NS}/sal-stack-nanostack
  ${NS}/sal-stack-nanostack/nanostack
  ${NS}/sal-stack-nanostack-eventloop
  ${NS}/sal-stack-nanostack-eventloop/nanostack-event-loop
  ${NS}/sal-stack-nanostack-eventloop/nanostack-event-loop/platform
  ${NS}/sal-stack-nanostack-eventloop/source
  ${NS}/coap-service/coap-service
  ${NS}/coap-service/source/include
  ${NS}/mbed-mesh-api
  ${NS}/mbed-mesh-api/mbed-mesh-api
  ${NS}/mbed-mesh-api/source
  ${NS}/mbed-mesh-api/source/include

  ${FW}/mbed-client-randlib
  ${FW}/mbed-client-randlib/mbed-client-randlib
  ${FW}/mbed-client-randlib/mbed-client-randlib/platform
  ${FW}/mbed-coap
  ${FW}/mbed-coap/source/include
  ${FW}/mbed-trace
  ${FW}/nanostack-libservice
  ${FW}/nanostack-libservice/mbed-client-libservice
  ${FW}/nanostack-libservice/mbed-client-libservice/platform

  ${TLS}
  ${TLS}/inc
  ${TLS}/platform/COMPONENT_PSA_SRV_IMPL
  ${TLS}/platform/COMPONENT_PSA_SRV_IMPL/COMPONENT_NSPE
  ${TLS}/platform/inc
)

# Same defines as the TI Linux router node host (apps/router_node_nanostack_tirf:
# defines/router.opts + the top level WISUN_RCP_HOST / LINUX_NANOSTACK /
# WISUN_RCP_ENABLE), without the NCP / Linux NV pieces.
zephyr_library_compile_definitions(
  # Top level (Linux host CMakeLists): RCP host, Nanostack outside TI-RTOS
  WISUN_RCP_HOST
  LINUX_NANOSTACK
  WISUN_RCP_ENABLE
  TI_WISUN_FAN_DEBUG

  # router.opts
  TI154STACK
  STACK_LIBRARY
  FEATURE_ENHANCED_ACK
  FHIEPATCH
  FEATURE_WISUN_SUPPORT
  FEATURE_WISUN_MIN_EDFE
  FEATURE_MPL_SKIP_DUPLICATE_TX
  NANOSTACK_DEVICE_TABLE_ENTRIES_BR=50
  NANOSTACK_DEVICE_TABLE_ENTRIES_RN=32
  NANOSTACK_HEAP_SIZE=${CONFIG_WISUN_RCP_HOST_HEAP_SIZE}
  MAC_MAX_FRAME_SIZE=2047
  MAC_MAX_TX_MTU_SIZE=1576
  NV_RESTORE
  FEATURE_TIMAC_SUPPORT
  ${WISUN_AUTH_ENABLE_FLAG}
  DBG_WISUN
  FAN1_1_INTEROP
  WISUN_FAN_CORE_1_1
  PHY_SPEC_2V03

  # Hardware entropy through Zephyr (platform/arm_hal_zephyr.c: mbedtls_hardware_poll);
  # LINUX_NANOSTACK would otherwise enable the /dev/urandom source
  MBEDTLS_ENTROPY_HARDWARE_ALT
  MBEDTLS_NO_PLATFORM_ENTROPY

  # sw_mac.c (LINUX_NANOSTACK) asks for CLOCK_MONOTONIC_RAW; picolibc only has
  # it under _GNU_SOURCE. Any id works: platform/arm_hal_zephyr.c clock_gettime()
  # returns the kernel uptime.
  CLOCK_MONOTONIC_RAW=5
)

# Device credentials: the application names three PEM files; they become the
# byte arrays of wisun_credentials.c. No credential lives in this module.
foreach(cred ROOT_CERTIFICATE OWN_CERTIFICATE OWN_KEY)
  set(cred_file "${CONFIG_WISUN_${cred}_FILE}")
  if(cred_file STREQUAL "")
    message(FATAL_ERROR
      "CONFIG_WISUN_${cred}_FILE is not set. A Wi-SUN node needs its root CA "
      "certificate, device certificate and device key as PEM files supplied "
      "by the application (see samples/net/wisun/router_node).")
  endif()
  if(NOT IS_ABSOLUTE "${cred_file}")
    set(cred_file "${APPLICATION_SOURCE_DIR}/${cred_file}")
  endif()
  if(NOT EXISTS "${cred_file}")
    message(FATAL_ERROR
      "CONFIG_WISUN_${cred}_FILE: ${cred_file} does not exist.")
  endif()
  string(TOLOWER "wisun_${cred}.pem.inc" cred_inc)
  generate_inc_file_for_target(wisun_rcp_host ${cred_file}
    ${ZEPHYR_BINARY_DIR}/include/generated/${cred_inc})
endforeach()
zephyr_library_include_directories(${ZEPHYR_BINARY_DIR}/include/generated)

if(CONFIG_NET_L2_WISUN)
  # Host IPv6 hooks (TI NCP path): datagrams for this node that the stack's own
  # services do not consume go to wisun_router.c and on to the Wi-SUN L2
  # (subsys/net/l2/wisun); the L2 sends complete datagrams the other way.
  zephyr_library_compile_definitions(WISUN_NCP_ENABLE)
endif()

if(CONFIG_WISUN_RCP_HOST_HEAP_IN_SRAM1)
  # app_stack_heap is a static array in mesh_system.c: move that file's .bss
  zephyr_code_relocate(FILES ${NS}/mbed-mesh-api/source/mesh_system.c
    LOCATION SRAM1_BSS NOKEEP)
endif()

if(NOT CONFIG_WISUN_RCP_HOST_TRACE)
  zephyr_library_compile_definitions(EXCLUDE_TRACE)
endif()

zephyr_library_compile_options(
  -include ${WISUN_HOST_DIR}/platform/include/compat/wisun_posix_compat.h)

# Vendor code: keep its warnings out of the build log
zephyr_library_compile_options(
  -Wno-unused-variable
  -Wno-unused-function
  -Wno-unused-but-set-variable
  -Wno-missing-braces
  -Wno-implicit-fallthrough
  -Wno-address-of-packed-member
  -Wno-pointer-sign
  -Wno-sign-compare
  -Wno-format
  -Wno-format-security
  -Wno-address
  -Wno-nonnull-compare
  -Wno-array-parameter
  -Wno-unused-value
  -Wno-int-conversion
  -Wno-discarded-qualifiers
  -Wno-array-bounds
  -Wno-stringop-overflow
  -Wno-stringop-overread
  -Wno-maybe-uninitialized
  -Wno-unused-label
  -Wno-enum-conversion
  -Wno-char-subscripts
  -Wno-type-limits
  -Wno-shadow
  -Wno-cast-function-type
  -Wno-missing-field-initializers
  -Wno-deprecated-declarations
  -Wno-int-to-pointer-cast
  -Wno-pointer-to-int-cast
  -Wno-switch
  -Wno-parentheses
)

endif()
