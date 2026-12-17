.. _ti_wisun_nanostack:

TI Wi-SUN FAN host stack (Nanostack) for Zephyr
###############################################

Overview
********

Wi-SUN FAN (Field Area Network) is an IPv6 mesh standard for Sub-1 GHz utility, smart city and
industrial networks. It builds on IEEE 802.15.4g/e (SUN FSK and OFDM PHYs, frequency hopping),
6LoWPAN, RPL routing, MPL multicast and IEEE 802.1X EAP-TLS security.

This module runs the TI Wi-SUN FAN stack, TI Nanostack, as a router node on a Zephyr host MCU. The
radio work is done by a TI CC14xx (for example CC1407) running TI's Wi-SUN radio co-processor
(RCP) firmware. Host and RCP use a split MAC and talk over SPI:

* The **host** (Zephyr) runs the IPv6 network stack, Wi-SUN bootstrap, security and the upper MAC.
* The **RCP** runs the lower MAC (frequency hopping, CSMA-CA, acknowledgements, frame security)
  and the radio.

An application uses the node through a small C API (:zephyr_file:`include/zephyr/net/wisun.h`), or
through a Zephyr network interface (Wi-SUN L2) with standard Zephyr UDP and TCP sockets.

Current scope:

* Role: router node. The border router role is not supported on the host.
* Host board: LP-MSPM0G3519 with the ``ti_bp_em_cc1407`` shield (BP-EM-CC1407). Other boards need
  only devicetree and Kconfig, see `Porting to another host board`_.
* PHY: all 24 SUN FSK profiles of TI SysConfig for North America, Brazil, Japan and Europe, a
  custom FSK PHY, and six SUN OFDM profiles for North America (option 1 MCS3 to MCS6, 800 to
  2400 kbps, and option 2 MCS5 and MCS6, 800 and 1200 kbps). OFDM needs the layered RCP image.
* Application protocols: Zephyr's own UDP, TCP and CoAP over the Wi-SUN L2. The router node sample
  shows a TCP client, a CoAP server and zperf servers; its README compares it with the TI SDK
  examples feature by feature.

Stack layers
************

.. code-block:: none

   Zephyr host MCU                                                      CC14xx RCP
   +-----------------------------------------------------------+      +---------------------+
   | Application                                               |      |                     |
   |   Zephyr sockets (UDP, TCP)       <zephyr/net/wisun.h>    |      |                     |
   +-----------------------------------------------------------+      |                     |
   | Zephyr IPv6 stack + Wi-SUN L2      (subsys/net/l2/wisun)  |      |                     |
   +-----------------------------------------------------------+      |                     |
   | Router glue: start, join state, addresses (wisun_router.c)|      |                     |
   +-----------------------------------------------------------+      |                     |
   | TI Nanostack (modules/lib/ti-wisun-nanostack)             |      |                     |
   |   IPv6, ICMPv6, ND, UDP | 6LoWPAN | RPL | MPL             |      |                     |
   |   Wi-SUN bootstrap, EAP-TLS + mbed TLS 2.22, key mgmt     |      | Lower MAC           |
   |   Upper MAC                                               |      |   frequency hopping |
   +-----------------------------------------------------------+      |   CSMA-CA, ACK      |
   | TI RCP host: split-MAC protocol (rcp_host/)               |      |   AES-CCM           |
   +-----------------------------------------------------------+      |                     |
   | MT framing + TRX SPI link (platform/mt, platform/link)    | SPI  | Sub-1 GHz radio     |
   |                                                           |<---->| (SUN FSK / OFDM)    |
   +-----------------------------------------------------------+ INT  +---------------------+
   | Platform port: event loop, timers, entropy, NV (settings),|RESET
   | trace -> Zephyr logging (platform/)                       |
   +-----------------------------------------------------------+

.. list-table::
   :header-rows: 1
   :widths: 25 35 40

   * - Layer
     - Location
     - Role
   * - Application API
     - :zephyr_file:`include/zephyr/net/wisun.h`
     - Start the node, wait for the join, read the join state and the addresses.
   * - Wi-SUN L2
     - :zephyr_file:`subsys/net/l2/wisun`
     - Zephyr network interface. Passes complete IPv6 datagrams between Zephyr and the stack, and
       mirrors the join state and the node's addresses into the interface. Same split as the
       OpenThread L2.
   * - Router glue
     - :zephyr_file:`modules/ti-wisun-nanostack/wisun_router.c`
     - Applies Kconfig to the stack, runs the join, reports state.
   * - TI Nanostack
     - ``modules/lib/ti-wisun-nanostack`` (west project)
     - The Wi-SUN FAN stack and mbed TLS.
   * - RCP host
     - :zephyr_file:`modules/ti-wisun-nanostack/rcp_host`
     - Host side of TI's split-MAC RCP protocol (TI code, local patches listed in its
       ``README.md``).
   * - MT and TRX link
     - :zephyr_file:`modules/ti-wisun-nanostack/platform`
     - Message framing and the SPI transport (chunking, sequence numbers, flow control, reset) to
       the ``ti,cc14xx-trx`` devicetree node.
   * - Platform port
     - :zephyr_file:`modules/ti-wisun-nanostack/platform`
     - Nanostack event loop on a Zephyr thread, timers, entropy, saved state through Zephyr
       settings, stack trace through Zephyr logging.

Threads: all stack code runs on one thread (``ns_event_loop``), timers on ``ns_hal_timer``, and
the SPI receive path on the TRX link thread. Their priorities and stack sizes are Kconfig options.

Getting the stack sources
*************************

The TI Nanostack sources are not part of this tree. They are the west project
``ti-wisun-nanostack`` of ``west.yml``. ``west update`` puts it at
``modules/lib/ti-wisun-nanostack`` in the workspace, next to the ``zephyr`` directory:

.. code-block:: bash

   west update ti-wisun-nanostack

``west.yml`` fetches the stack from ``https://github.com/TexasInstruments/ti-wisun-nanostack``, branch
``next``. The revision will be pinned to a commit when the repository is published.

The build looks for the stack at that workspace path and, as a second choice, at
``modules/lib/ti-wisun-nanostack`` inside the Zephyr tree. To use a copy in another place, pass
``-DWISUN_NANOSTACK_DIR=<directory>`` to ``west build``.

The RCP firmware for the CC14xx is not built from this tree. It comes from the TI Wi-SUN RCP
firmware repository and is programmed separately (see the router node sample).

Requirements
************

* A Zephyr workspace with the ``hal_ti``, ``cmsis`` and ``cmsis_6`` modules (for LP-MSPM0G3519).
* Zephyr SDK with the ``arm-zephyr-eabi`` toolchain.
* A host board with SPI, three GPIOs (chip select, INT, RESET) and an entropy source, about 450 KB
  of flash and about 105 KB of RAM (see `Porting to another host board`_).
* A CC14xx board with the Wi-SUN RCP firmware.
* A Wi-SUN FAN border router with the same network name, PAN ID, PHY and certificate authority.

Enabling the module in an application
*************************************

The module is enabled with Kconfig. A minimal router node:

.. code-block:: cfg

   CONFIG_SPI=y
   CONFIG_GPIO=y
   CONFIG_ENTROPY_GENERATOR=y
   CONFIG_WISUN_RCP_HOST=y

   CONFIG_WISUN_NETWORK_NAME="Wi-SUN Network"
   CONFIG_WISUN_PAN_ID=0xABCD
   CONFIG_WISUN_PHY_NA_1B_PLAN1=y

   CONFIG_WISUN_ROOT_CERTIFICATE_FILE="certs/root_ca.pem"
   CONFIG_WISUN_OWN_CERTIFICATE_FILE="certs/router_cert.pem"
   CONFIG_WISUN_OWN_KEY_FILE="certs/router_key.pem"

   # Saved network state (keys, frame counters) across resets
   CONFIG_FLASH=y
   CONFIG_FLASH_MAP=y
   CONFIG_NVS=y
   CONFIG_SETTINGS=y
   CONFIG_SETTINGS_NVS=y

   # Optional: Zephyr network interface and sockets over the mesh
   CONFIG_NETWORKING=y
   CONFIG_NET_IPV6=y
   CONFIG_NET_L2_WISUN=y
   CONFIG_NET_UDP=y
   CONFIG_NET_SOCKETS=y

:kconfig:option:`CONFIG_WISUN_RCP_HOST` selects :kconfig:option:`CONFIG_WISUN_RCP_LINK` (the SPI
link to the RCP), which is the only user of the ``ti,cc14xx-trx`` devicetree node. Zephyr's own
mbed TLS (``CONFIG_MBEDTLS``) must stay disabled: the stack links its own mbed TLS 2.22.

The devicetree needs a ``ti,cc14xx-trx`` node on an SPI bus, with ``int-gpios`` and
``reset-gpios``. The ``ti_bp_em_cc1407`` shield provides it for boards with a BoosterPack
connector:

.. code-block:: bash

   west build -b <board> <app> -- -DSHIELD=ti_bp_em_cc1407

The application API:

.. code-block:: c

   #include <zephyr/net/wisun.h>

   int ret = wisun_router_start();           /* RCP link, stack and join */
   if (ret == 0) {
           wisun_router_wait_connected(K_FOREVER);
   }

With :kconfig:option:`CONFIG_NET_L2_WISUN` the stack starts when the interface comes up, so the
application does not call :c:func:`wisun_router_start`. The interface stays dormant until the node
has joined; then Zephyr sockets work over the mesh.

UDP and TCP are Zephyr's (:zephyr_file:`subsys/net/ip`), not Nanostack's. The Wi-SUN L2
(:zephyr_file:`subsys/net/l2/wisun/wisun_l2.c`) passes whole IPv6 packets between Zephyr and the
stack: packets from Zephyr sockets enter the stack through ``wisun_router_ip6_send()``, and the
stack hands UDP and TCP addressed to the node to Zephyr in
``nanostack_process_stream_net_from_stack()`` (both in
:zephyr_file:`modules/ti-wisun-nanostack/wisun_router.c`). Nanostack keeps the UDP ports it uses
itself, such as DHCPv6.

Configuration options
*********************

All options are in :zephyr_file:`modules/ti-wisun-nanostack/Kconfig` and
:zephyr_file:`modules/ti-wisun-nanostack/Kconfig.phy`, under *Modules > TI Wi-SUN FAN host* in
``west build -t menuconfig``. The main ones:

.. list-table::
   :header-rows: 1
   :widths: 45 55

   * - Option
     - Purpose
   * - :kconfig:option:`CONFIG_WISUN_NETWORK_NAME`, :kconfig:option:`CONFIG_WISUN_PAN_ID`
     - Network to join. Must match the border router.
   * - ``CONFIG_WISUN_PHY_<region>_<mode>_PLAN<n>``
     - Region, FSK operating mode and channel plan, one choice (for example
       :kconfig:option:`CONFIG_WISUN_PHY_NA_1B_PLAN1`, the default). The full table is in the
       router node sample.
   * - :kconfig:option:`CONFIG_WISUN_PHY_CUSTOM`
     - Enter regulatory domain, operating class and mode, PhyModeId, channel 0, spacing and
       channel count by hand. The build stops when mode and PhyModeId disagree.
   * - :kconfig:option:`CONFIG_WISUN_TX_POWER_DBM`, :kconfig:option:`CONFIG_WISUN_CCA_THRESHOLD_DBM`
     - Radio.
   * - :kconfig:option:`CONFIG_WISUN_CHANNEL_FUNCTION_FIXED`, :kconfig:option:`CONFIG_WISUN_FIXED_CHANNEL`
     - One fixed channel instead of frequency hopping, for bench work.
   * - :kconfig:option:`CONFIG_WISUN_NETWORK_SIZE_SMALL` / ``_MEDIUM`` / ``_LARGE``
     - Timing preset of the stack.
   * - :kconfig:option:`CONFIG_WISUN_MAC_ALLOW_LIST`, :kconfig:option:`CONFIG_WISUN_MAC_DENY_LIST`
     - Neighbour filters, for building multi-hop test topologies on a bench.
   * - :kconfig:option:`CONFIG_WISUN_SECURITY_KEY_EXCHANGE` (default)
     - EAP-TLS join. Other choices: pre-shared keys or no security, for development.
   * - :kconfig:option:`CONFIG_WISUN_ROOT_CERTIFICATE_FILE`,
       :kconfig:option:`CONFIG_WISUN_OWN_CERTIFICATE_FILE`,
       :kconfig:option:`CONFIG_WISUN_OWN_KEY_FILE`
     - PEM files of the trust anchor, the node certificate and its key. Paths are relative to the
       application directory.
   * - :kconfig:option:`CONFIG_WISUN_NV_SETTINGS`
     - Keep keys, frame counters and routing state in Zephyr settings, so a reset does not need a
       new authentication.
   * - :kconfig:option:`CONFIG_WISUN_RCP_HOST_HEAP_SIZE`,
       :kconfig:option:`CONFIG_WISUN_RCP_HOST_HEAP_IN_SRAM1`
     - Heap of the stack, and whether it goes to a second RAM bank (``zephyr,memory-region``
       named ``SRAM1``).
   * - :kconfig:option:`CONFIG_WISUN_RCP_HOST_TRACE`
     - Stack trace on the Zephyr log. Disabling it makes the image smaller.
   * - :kconfig:option:`CONFIG_WISUN_RCP_HOST_MT_MSG_SIZE`
     - Largest message from the RCP. Must hold a full 2047-byte radio frame.
   * - :kconfig:option:`CONFIG_WISUN_RCP_HOST_ENTROPY_DRBG`
     - Seed a DRBG once at boot, for entropy drivers that cannot be read at any time.

Samples and tests
*****************

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Path
     - Purpose
   * - :zephyr_file:`samples/net/wisun/router_node`
     - Router node: joins a border router, exposes the Zephyr network interface, connects as a
       TCP client to a server behind the border router (address in
       ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR``, set it for your border router), serves a CoAP LED
       resource for the pySpinel ``coap`` command and runs zperf servers on UDP and TCP port
       5001.
   * - :zephyr_file:`tests/modules/ti-wisun-nanostack/nv`
     - On-target test of the saved-state layer.

Building and Running
********************

The steps below use the router node sample on LP-MSPM0G3519 + BP-EM-CC1407. The sample's
``README.rst`` has the full procedure, including flashing the RCP and troubleshooting.

#. Set up the workspace and fetch the modules and the stack:

   .. code-block:: bash

      west init -l zephyr
      west update hal_ti cmsis cmsis_6 ti-wisun-nanostack

#. Build and flash the router node (default PHY: North America, FSK 1b, 50 kbps):

   .. zephyr-app-commands::
      :zephyr-app: samples/net/wisun/router_node
      :board: lp_mspm0g3519
      :goals: build flash
      :compact:

   Another PHY is one Kconfig option on the command line:

   .. code-block:: bash

      west build -p -b lp_mspm0g3519 zephyr/samples/net/wisun/router_node \
          -- -DCONFIG_WISUN_PHY_EU_1A_PLAN32=y

   All build variants of the sample can be built with Twister:

   .. code-block:: bash

      ./zephyr/scripts/twister -p lp_mspm0g3519 -T zephyr/samples/net/wisun/router_node

#. Open the console (115200 8N1) and reset the board. The node reports the RCP, then joins:

   .. code-block:: console

      <inf> wisun_rcp_host: RCP EUI-64 00:12:4b:00:15:05:cb:4b
      <inf> wisun_rcp_host: Wi-SUN router joining (status 6)
      <inf> router_node: still joining (Wi-SUN join state 2)
      ...
      <inf> wisun_rcp_host: Wi-SUN router joined the PAN (status 0)
      <inf> wisun_rcp_host: global 2020:abcd:0000:0000:0212:4b00:1505:cb4b
      <inf> router_node: router node connected

#. The sample then connects as a TCP client to the server at
   ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR``, port 5678, and sends a short message every 10 seconds.
   The default address belongs to one particular border router board. Read the global address
   of your border router (``ip -6 addr show wfan0`` on a ``wfantund`` host), set the option, and
   start a server, for example ``nc -6 -k -l 5678``:

   .. code-block:: console

      <inf> router_node: TCP: connecting to [2020:abcd::212:4b00:339a:6bde]:5678
      <inf> router_node: TCP: connected
      <inf> router_node: TCP: sent message 0 (22 B)

#. The sample also runs a CoAP server with the resource ``led``. From the pySpinel console of a
   TI border router:

   .. code-block:: none

      spinel-cli > coap <node global address> post con led --led_state r 1
      LED state successfully set
      spinel-cli > coap <node global address> get con led
      RLED state: On, GLED state: Off

   ``wfantund`` and pySpinel share the UART of the border router, so only one of them runs at a
   time: ``wfantund`` for the TCP server, ``ping`` and ``iperf``, pySpinel for ``coap``.

#. From the border router host, check the node:

   .. code-block:: bash

      ping -6 <node global address>
      iperf -V -u -c <node global address> -p 5001 -l 1232 -t 10 -b 40k   # UDP
      iperf -V -c <node global address> -p 5001 -t 30                     # TCP

Porting to another host board
*****************************

The module sources name no board, SoC or pin. A new host board needs:

* a ``ti,cc14xx-trx`` devicetree node (SPI bus, chip select, ``int-gpios``, ``reset-gpios``), for
  example from the ``ti_bp_em_cc1407`` shield and the board's ``boosterpack_connector.dtsi``,
* ``chosen { zephyr,entropy = ... }``,
* a ``storage_partition`` for the saved state,
* enough RAM for :kconfig:option:`CONFIG_WISUN_RCP_HOST_HEAP_SIZE`, plus about 21 KB of free libc
  heap that mbed TLS uses during the EAP-TLS join.

Bring-up: build the router node sample. The line ``RCP EUI-64 ...`` in its log shows that the SPI
bus, the interrupt and the reset line to the RCP work.

Limitations
***********

* Router node only. No border router role on the host.
* Regulatory duty-cycle limits are not passed to the RCP.
* Frequency hopping, CSMA-CA and acknowledgement timing are properties of the RCP firmware.
* The EAP-TLS key exchange blocks the stack thread for several seconds on a Cortex-M0+.
* TCP over the Wi-SUN L2: Nanostack hands TCP addressed to the node to Zephyr, as it does for UDP
  outside its own ports. A TCP peer on the host of a TI NCP border router needs border router
  firmware that hands TCP to its host in the same way; the stock NCP firmware answers such
  connections with a reset.

References
**********

* Wi-SUN Alliance: https://wi-sun.org
* Zephyr networking: :ref:`networking`
* Router node sample: :zephyr_file:`samples/net/wisun/router_node/README.rst`
* BP-EM-CC1407 shield: :zephyr_file:`boards/shields/ti_bp_em_cc1407/doc/index.rst`
* TI Nanostack repository: *GitHub link to be added*
