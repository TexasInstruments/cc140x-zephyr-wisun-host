# Copyright (c) 2026 Texas Instruments Incorporated
# SPDX-License-Identifier: Apache-2.0

zephyr_library_named(subsys__net__ip__l2__wisun)
zephyr_library_include_directories(
  ${ZEPHYR_BASE}/subsys/net/ip
  # Stack core interface (wisun_stack.h)
  ${ZEPHYR_BASE}/modules/ti-wisun-nanostack/include)

zephyr_library_sources(wisun_l2.c)
