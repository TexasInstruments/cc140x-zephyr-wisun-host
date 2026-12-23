# Release Notes: Wi-SUN on Zephyr, LP-MSPM0G3519 host (Engineering Release)

| | |
| --- | --- |
| Release | Engineering release, release candidate 1, 2026-12-18. First release. |
| Tag | `wisun_g2_00_01_00.ea1` |
| Branch | `release/wisun_g2_00_01_xx` |
| Based on | TI Zephyr release `v4.4.0-ti-01.01.00.02` (Zephyr 4.4.0) |

Companion release: the Linux host for the same CC1407 RCP, described in the Linux host release notes. Both notes use the same section order, so each section has its counterpart there.

## Introduction

This release runs the TI Wi-SUN FAN stack (TI Nanostack) as a router node on a Zephyr host MCU. A TI CC1407 with the Wi-SUN radio co-processor (RCP) firmware does the radio work. Host and RCP use a split MAC and talk over SPI:

- the host (Zephyr) runs the IPv6 network stack, the Wi-SUN bootstrap, security and the upper MAC;
- the RCP runs the lower MAC (frequency hopping, CSMA-CA, acknowledgements, frame security) and the Sub-1 GHz radio.

The Linux host release uses the same split and the same RCP, with Linux boards in place of the MCU.

## Highlights

| What | Why it matters |
| --- | --- |
| **Wi-SUN FAN router node on Zephyr** | The TI Wi-SUN stack runs on a Zephyr host MCU with the CC1407 as RCP. |
| **Zephyr network interface** | Standard Zephyr UDP and TCP sockets and the Zephyr CoAP server work over the Wi-SUN link. |
| **FSK data rates from 50 to 300 kbit/s** | 24 region and mode profiles for North America, Brazil, Japan and Europe, and a custom PHY. |
| **Kconfig configuration** | Every stack setting is a Kconfig option, the counterpart of TI SysConfig. |
| **Saved network state** | The node connects again after a reset without a new authentication. |
| **SUN OFDM as a build option** | Six OFDM modes, 800 to 2400 kbit/s, for evaluation. Under development. |
| **Standard Zephyr workflow** | The release is a branch of the TI Zephyr tree. `west` fetches the modules and the Wi-SUN stack, and the sample builds with `west build`. |

## The two hosts side by side

The same CC1407 RCP serves two hosts. This table is identical in both release notes.

| Topic | Zephyr host | Linux host |
| --- | --- | --- |
| Release state | Engineering release, first release | Early access |
| Host hardware | LP-MSPM0G3519 LaunchPad (MSPM0G3519, Arm Cortex-M0+) | BeagleBone Black (32-bit Arm), PocketBeagle 2 (64-bit Arm) |
| Host software | Zephyr 4.4.0, TI tree: branch `release/wisun_g2_00_01_xx`, tag `wisun_g2_00_01_00.ea1`, on TI release `v4.4.0-ti-01.01.00.02` | Linux, kernel 4.x and 6.x, with `wfantund` and `wfanctl` |
| Radio | CC1407 with the Wi-SUN RCP firmware | CC1407 with the Wi-SUN RCP firmware |
| Host to RCP link | SPI, one interrupt line, one reset line (BP-EM-CC1407 BoosterPack) | SPI, interrupt and reset lines (wired) |
| Wi-SUN stack | TI Wi-SUN Nanostack | TI Wi-SUN Nanostack |
| Role | Router node | Host with `wfantund`; starts the network and acts as the border router for Zephyr nodes |
| Configuration | Kconfig, fixed at build time | `wfanctl` properties at run time |
| FSK | Default, 50 to 300 kbit/s | Default, 50 kbit/s |
| SUN OFDM | Six modes, up to 2400 kbit/s, selected at build time | Six modes, up to 2400 kbit/s, selected at run time |
| SUN OFDM state | Under development, for evaluation | Early access |
| RCP image for OFDM | Layered image `rcp_trx` | Layered image `rcp_trx` |
| RCP reset at host start | Yes, through the reset line | Yes, through the reset line and an SPI reset request |
| Delivery | Git repository: a tagged branch of the TI Zephyr tree, modules and stack fetched with `west` | Git repository, one build script per board |
| Build record | The release tag and the revisions in `west.yml` | `BUILD_INFO.json` and `SHA256SUMS` |

A node and a border router join only when both use the same PHY mode and channel plan.

## Device and validation information

| Host SoC | CPU | Boards | Radio | Host PC |
| --- | --- | --- | --- | --- |
| MSPM0G3519 | Arm Cortex-M0+ | LP-MSPM0G3519 LaunchPad with the BP-EM-CC1407 BoosterPack (shield `ti_bp_em_cc1407`) | CC1407 with the Wi-SUN RCP firmware | Ubuntu 22.04 |

The LP-MSPM0G3519 is the only host board of this release.

## What is in this release

### 1. Stack layers

| Layer | Content |
| --- | --- |
| Application API | Start the node, wait for the join, read the join state and the addresses |
| Wi-SUN L2 | Zephyr network interface: passes IPv6 datagrams between Zephyr and the stack, mirrors join state and addresses into the interface |
| Router glue | Applies the Kconfig settings to the stack, runs the join, reports state |
| TI Nanostack | IPv6, ICMPv6, neighbour discovery, UDP, 6LoWPAN, RPL routing, MPL multicast, Wi-SUN bootstrap, EAP-TLS with mbed TLS 2.22, key management, upper MAC |
| RCP host | Host side of TI's split-MAC RCP protocol |
| MT framing and SPI link | Message framing and the SPI transport to the RCP: chunking, sequence numbers, flow control, reset |
| Platform port | Stack event loop on a Zephyr thread, timers, entropy, saved state through Zephyr settings, stack trace through Zephyr logging |
| Shield | Devicetree node of the CC1407 on the BoosterPack connector: SPI, interrupt and reset lines |

### 2. Features

| Feature | Module |
| --- | --- |
| Wi-SUN FAN router node role | Stack |
| Join with Wi-SUN key exchange (EAP-TLS with certificates); pre-shared keys and no security as build options | Security |
| EUI-64 allow and deny lists of radio neighbours; controlled joining based on EUI | Security |
| Network state (keys, frame counters, routing state) saved through Zephyr settings; reconnect after a reset without a new authentication | Storage |
| SUN FSK PHY: the 24 region, mode and channel plan profiles of TI SysConfig for North America, Brazil, Japan and Europe, 50 to 300 kbit/s, and a custom FSK PHY | PHY |
| Frequency hopping (DH1CF) or fixed channel; unicast and broadcast dwell and broadcast interval settings | PHY |
| Network name, PAN ID, network size profile, rapid join, low latency multicast, forced star topology, disconnect detection times | Network configuration |
| Transmit power and CCA threshold settings | Radio configuration |
| Zephyr network interface (Wi-SUN L2): standard Zephyr UDP and TCP sockets over the Wi-SUN link | Networking |
| CoAP with the Zephyr CoAP server | Networking |
| Every stack setting is a Kconfig option fixed at build time, the counterpart of TI SysConfig | Configuration |
| Router node sample: TCP client with reconnect, CoAP server with an LED resource, zperf UDP and TCP servers | Samples |
| Saved-state test on `native_sim`, 32 and 64 bit | Tests |

### 3. RCP reset

- The host resets the RCP through the reset line of the shield when the stack starts, so the RCP keeps no state from the previous run.
- The reset line is part of the shield. No extra wiring or option is needed.

### 4. SUN OFDM (under development)

SUN OFDM support is under development. It is included for evaluation and is not release quality.

- OFDM is a static build option. One of six North America modes is selected with Kconfig when the image is built. The options are `CONFIG_WISUN_PHY_NA_OFDM_*`; the sample has the overlay `overlay-ofdm-o1-mcs6.conf`. FSK is unchanged and remains the default.
- The modes and their data rates are listed in "PHY modes and data rates".
- The PHY cannot be changed at run time. An image supports the one PHY it was built for, see "Known limitations".
- Both the border router and the router node must use the same mode and channel plan to join.
- OFDM needs the layered RCP image on the CC1407, see "RCP firmware".
- Checked so far: each mode builds, joins a Linux border router on the same mode and exchanges UDP datagrams in both directions. TCP, CoAP and multi-hop operation were not validated over OFDM.
- The options, defaults and behaviour of OFDM can change in a later release.

### 5. Build system and delivery

- The release is based on the TI Zephyr release `v4.4.0-ti-01.01.00.02`, on the branch `release/wisun_g2_00_01_xx`, tagged `wisun_g2_00_01_00.ea1`.
- The Wi-SUN stack is the west project `ti-wisun-nanostack` of `west.yml`. It is not a part of the Zephyr tree.
- Four west projects are needed: `west update hal_ti cmsis cmsis_6 ti-wisun-nanostack`.
- The sample builds with `west build` and the Zephyr SDK 1.0.1 Arm toolchain, and flashes with `west flash`.
- The release tag and the revisions in `west.yml` identify every component. They are the counterpart of `BUILD_INFO.json` of the Linux host.

## PHY modes and data rates

The data rates are the nominal rates of the PHY modes. One mode is selected with Kconfig when the image is built.

### SUN FSK

| Region | Mode | Data rate | Channel spacing | Channels |
| --- | --- | --- | --- | --- |
| North America, Brazil | 1b | 50 kbit/s | 200 kHz | 129 |
| North America, Brazil | 2a | 100 kbit/s | 200 kHz | 129 |
| North America, Brazil | 3 | 150 kbit/s | 400 kHz | 64 |
| North America, Brazil | 4a | 200 kbit/s | 400 kHz | 64 |
| North America, Brazil | 5 | 300 kbit/s | 600 kHz | 42 |
| Japan | 1b | 50 kbit/s | 200 kHz | 38 |
| Japan | 2b | 100 kbit/s | 400 kHz | 18 |
| Japan | 3 | 150 kbit/s | 400 kHz | 18 |
| Japan | 4b | 200 kbit/s | 600 kHz | 12 |
| Japan | 5 | 300 kbit/s | 600 kHz | 12 |
| Europe | 1a | 50 kbit/s | 100 kHz | 69, 55 or 125 |
| Europe | 2a | 100 kbit/s | 200 kHz | 35, 27 or 62 |
| Europe | 3 | 150 kbit/s | 200 kHz | 35, 27 or 62 |

The default is North America, mode 1b, 50 kbit/s. Europe has three channel plans per mode. A custom FSK PHY sets regulatory domain, operating class, mode and channel plan by hand.

### SUN OFDM (under development)

| Mode | Data rate | Channel spacing | Channels |
| --- | --- | --- | --- |
| Option 1, MCS3 | 800 kbit/s | 1200 kHz | 21 |
| Option 1, MCS4 | 1200 kbit/s | 1200 kHz | 21 |
| Option 1, MCS5 | 1600 kbit/s | 1200 kHz | 21 |
| Option 1, MCS6 | 2400 kbit/s | 1200 kHz | 21 |
| Option 2, MCS5 | 800 kbit/s | 800 kHz | 32 |
| Option 2, MCS6 | 1200 kbit/s | 800 kHz | 32 |

All OFDM modes are North America modes.

## RCP firmware

Both hosts use the same Wi-SUN RCP firmware on the CC1407. This section is identical in both release notes.

| RCP image | Supports | Flash |
| --- | --- | --- |
| FSK (`1407_rcp`) | FSK | about 120 KB |
| Layered (`rcp_trx`) | FSK and SUN OFDM | about 100 KB |

- SUN OFDM needs the layered image on both ends of a link.
- Linux host: the layered image is part of the Linux host repository.
- Zephyr host: the image is not in the Zephyr repository. It is attached to the release as `CC1407_wisun_rcp_795d04.bin`.

## Components and tools

| Component | Version | Delivery |
| --- | --- | --- |
| Zephyr | 4.4.0, TI tree, tag `wisun_g2_00_01_00.ea1` on TI release `v4.4.0-ti-01.01.00.02` | This repository |
| TI Wi-SUN Nanostack | Branch `next` | West project `ti-wisun-nanostack` |
| mbed TLS (inside the stack) | 2.22 | With the stack |
| HAL_TI | Revision of the Zephyr manifest | West project `hal_ti` |
| Arm CMSIS | Revisions of the Zephyr manifest | West projects `cmsis` and `cmsis_6` |
| GCC (`arm-zephyr-eabi`) | Zephyr SDK 1.0.1 | Not included, from the Zephyr SDK release |
| Python | 3.12 | Not included |
| west | 1.5 | Not included, `pip install west` |
| OpenOCD | TI OpenOCD with MSPM0 and XDS110 support | Not included |
| Wi-SUN RCP firmware for the CC1407 | See "RCP firmware" | `CC1407_wisun_rcp_795d04.bin`, attached to the release |

## Upgrade notes

None. This is the first release.

## Fixed issues

None. This is the first release.

## Known limitations

- Router node role only. There is no border router role on the Zephyr host. Use the Linux host or a TI border router for that role.
- One host board: LP-MSPM0G3519. Another board needs devicetree and Kconfig work, described in the stack port guide.
- All settings are fixed at build time. There is no NCP mode: no pySpinel or `wfantund` host on the node, and no shell.
- The regulatory duty-cycle limits are not passed to the RCP.
- Frequency hopping, CSMA-CA and acknowledgement timing are properties of the RCP firmware.
- The stack links its own mbed TLS 2.22. The build stops if Zephyr's mbed TLS (`CONFIG_MBEDTLS`) is enabled.
- No secure boot with MCUboot and no firmware update over the air: the image uses both flash banks of the MSPM0G3519.
- The sample has no TCP server of its own, no UDP send on a button, no LED status and no CoAP resources other than the LED.
- Hardware validation covers the default North America FSK profile at 50 kbit/s. The other FSK profiles are build-tested only.
- SUN OFDM is under development, see "SUN OFDM".
- PHY operating mode switch is not implemented. A node sends and receives every frame in the one PHY mode of its build. The procedures concerned are the FSK base and OFDM base PHY operating mode switch of the Wi-SUN FAN 1.1 Technical Profile Specification, sections 6.3.4.7.3 and 6.3.4.7.4, which use the mode switch mechanism of IEEE Std 802.15.4 (Mode Switch PHR, clauses 20.2.4 and 20.5 of the 2024 edition). All nodes of a network must therefore use the same PHY mode.
- Host PC: built and checked on Ubuntu 22.04.
- The saved-state test runs on `native_sim`, which needs a Linux host PC.

## Validation

- Build: all FSK and OFDM profiles, the custom PHY, the overlays and the option variants of the sample build without warnings for `lp_mspm0g3519`.
- Join: the default image joins a TI border router after a mass erase, and connects again after a reset with the saved state kept.
- UDP and TCP through the Zephyr network interface, over one to five hops.
- CoAP: GET, PUT and POST on the LED resource from the border router console.
- TCP client: nodes at one and two hops exchanged messages with a server on the border router host.
- SUN OFDM: join and UDP against a Linux border router, see "SUN OFDM".
- Saved-state test: passes on `native_sim`, 32 and 64 bit.

The hardware tests ran on the development tree. The release branch was checked from a fresh clone: every scenario of the sample builds and the saved-state test passes.

## Where to read next

| I want to... | Read |
| --- | --- |
| Get the code, build, flash and set up the router node: hardware, flashing both chips, configuration, PHY tables, certificates, troubleshooting | The README of the router node sample (`samples/net/wisun/router_node`) |
| Understand the stack port: layers, Kconfig options, porting to another board | The README of the stack port (module `ti-wisun-nanostack`) |
| Look up the shield and its pins | The documentation of the shield `ti_bp_em_cc1407` |
| Set up the Linux host as border router | The Linux host release notes and the board guides named there |

## Quick path

1. Install the Zephyr SDK 1.0.1 Arm toolchain and `west`.
2. Clone the branch `release/wisun_g2_00_01_xx` of this repository into a workspace and run `west init -l zephyr`.
3. Fetch the modules and the stack: `west update hal_ti cmsis cmsis_6 ti-wisun-nanostack`.
4. Build the router node sample: `west build -b lp_mspm0g3519 zephyr/samples/net/wisun/router_node`. For OFDM add the overlay of the mode.
5. Flash the RCP firmware to the CC1407 and the image to the LP-MSPM0G3519 (`west flash`), then start a border router on the same PHY mode.

The README of the router node sample gives the exact commands for each step.

## Versioning

The tag name is the release version: `wisun_g2_00_01_00.ea1`. The revisions of the modules and of the stack are in `west.yml` at that tag.
