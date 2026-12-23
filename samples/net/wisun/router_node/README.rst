.. zephyr:code-sample:: wisun-router-node
   :name: Wi-SUN FAN router node on LP-MSPM0G3519 + CC1407

   Join a Wi-SUN FAN network as a router node with the TI Wi-SUN stack and a CC1407 radio
   co-processor.

Overview
********

A Wi-SUN FAN router node on Zephyr. The host MCU (MSPM0G3519) runs the TI Wi-SUN stack (TI
Nanostack: 6LoWPAN, RPL, MPL, EAP-TLS security, upper MAC). A CC1407 runs the radio co-processor
(RCP) firmware: lower MAC, frequency hopping and the Sub-1 GHz radio. The two talk over SPI.

Once joined, the sample opens a TCP connection to a server behind the border router and sends a
short message every 10 seconds (`TCP client`_). It runs a CoAP server with an LED resource that
the pySpinel console of a TI border router can read and set (`CoAP LED`_), and zperf servers for
UDP and TCP throughput tests.

This file covers the whole flow: hardware, tools, getting the code, building, flashing both chips,
running, configuration and troubleshooting.

.. code-block:: none

    LP-MSPM0G3519 (Zephyr host)                         CC1407 (RCP firmware)
   +-------------------------------------+            +----------------------+
   | application (this sample)           |            | lower MAC            |
   | <zephyr/net/wisun.h>                |    SPI     | frequency hopping    |
   | TI Nanostack + TI RCP host          | <--------> | CSMA, ACK, AES       |  ~~ Sub-1 GHz ~~  border router
   | MT framing, TRX SPI link            | INT, RESET | radio (PHY)          |
   +-------------------------------------+            +----------------------+

The source code for this sample application can be found at:
:zephyr_file:`samples/net/wisun/router_node`.

The module itself (stack layers, Kconfig options, porting) is described in
:zephyr_file:`modules/ti-wisun-nanostack/README.rst`.

Requirements
************

Hardware
========

.. list-table::
   :header-rows: 1
   :widths: 22 78

   * - Item
     - Notes
   * - LP-MSPM0G3519 LaunchPad
     - Host. Its on-board XDS110 probe gives SWD and the console UART.
   * - CC1407 board (BP_EM_CC1407P_SE)
     - Radio. Plugs into BoosterPack Module 1 (headers J1-J4) of the LaunchPad.
   * - XDS110 debug probe for the CC1407
     - Only needed to program the CC1407.
   * - Wi-SUN FAN border router
     - Any TI Wi-SUN FAN border router with the same network name, PAN ID, PHY and certificates
       (`Configuration`_).

Wiring between the two boards (already made by the BoosterPack connector):

.. list-table::
   :header-rows: 1
   :widths: 12 16 12 60

   * - Signal
     - BoosterPack pin
     - MSPM0 pin
     - Function on the host
   * - SCLK
     - 7
     - PB31
     - SPI1 SCLK
   * - PICO
     - 15
     - PB8
     - SPI1 PICO
   * - POCI
     - 14
     - PB7
     - SPI1 POCI
   * - CS_N
     - 18
     - PB6
     - GPIO chip select, active low
   * - INT
     - 23
     - PA27
     - GPIO input, active low: the CC1407 has data for the host
   * - RESET_N
     - 36
     - PB4
     - GPIO output: low holds the CC1407 in reset

SPI runs at 4 MHz, mode 0, MSB first. The CC1407 board is a Zephyr shield,
``boards/shields/ti_bp_em_cc1407``, written against BoosterPack pin numbers. The MCU pins come from
the host board's ``boosterpack_connector.dtsi``.

`Porting to another host board`_ describes what another host board needs.

Software
========

.. list-table::
   :header-rows: 1
   :widths: 30 35 35

   * - Tool
     - Version used
     - For
   * - Zephyr
     - 4.4.0, TI tree (this branch)
     - Host firmware
   * - Zephyr SDK
     - 1.0.1, ``arm-zephyr-eabi`` toolchain
     - Building
   * - Python
     - 3.12 or newer
     - Zephyr build scripts (4.4 refuses older)
   * - west
     - 1.5
     - Workspace and build
   * - CMake, Ninja, dtc
     - CMake 3.20+, dtc 1.4.6+
     - Building
   * - OpenOCD with MSPM0 support
     - TI OpenOCD 1.3.1.50
     - Flashing the MSPM0
   * - SmartRF Studio, with CC1407 support
     - \-
     - Flashing the CC1407
   * - Serial terminal
     - picocom, 115200 8N1
     - Console

Host OS used: Ubuntu 22.04.

Building and Running
********************

Get the code
============

.. code-block:: bash

   # Zephyr SDK 1.0.1, ARM toolchain only
   wget https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v1.0.1/zephyr-sdk-1.0.1_linux-x86_64_minimal.tar.xz
   tar -xf zephyr-sdk-1.0.1_linux-x86_64_minimal.tar.xz -C ~
   ~/zephyr-sdk-1.0.1/setup.sh -t arm-zephyr-eabi
   export ZEPHYR_SDK_INSTALL_DIR=~/zephyr-sdk-1.0.1

   # Workspace
   mkdir wisun-ws && cd wisun-ws
   python3.12 -m venv .venv && . .venv/bin/activate
   pip install west
   git clone -b release/wisun_g2_00_01_xx https://github.com/TexasInstruments/cc140x-zephyr-wisun-host zephyr
   pip install -r zephyr/scripts/requirements-base.txt
   west init -l zephyr
   west update hal_ti cmsis cmsis_6 ti-wisun-nanostack

The Wi-SUN stack is the west project ``ti-wisun-nanostack``. ``west.yml`` fetches it from
``https://github.com/TexasInstruments/ti-wisun-nanostack`` and puts it at
``modules/lib/ti-wisun-nanostack`` in the workspace.

Only four west projects are needed: ``hal_ti`` (MSPM0 driverlib), ``cmsis``, ``cmsis_6`` and
``ti-wisun-nanostack``. Do not enable Zephyr's own mbed TLS module in this application: the
Wi-SUN stack links its own mbed TLS 2.22 and the build stops if ``CONFIG_MBEDTLS`` is set.

Build
=====

The router node with the default PHY (North America, 50 kbps) builds like any Zephyr sample:

.. zephyr-app-commands::
   :zephyr-app: samples/net/wisun/router_node
   :board: lp_mspm0g3519
   :goals: build
   :compact:

The commands below build each variant into its own build directory. They all run from the
workspace directory (``wisun-ws``).

.. code-block:: bash

   # Router node, default PHY (North America, 50 kbps)
   west build -p -b lp_mspm0g3519 zephyr/samples/net/wisun/router_node -d build/router

   # 300 kbps (FSK mode 5, North America channel plan 3)
   west build -p -b lp_mspm0g3519 zephyr/samples/net/wisun/router_node -d build/router_300k \
       -- -DEXTRA_CONF_FILE=overlay-300kbps.conf

   # SUN OFDM option 1, MCS6, 2400 kbps (needs the layered RCP image, see below)
   west build -p -b lp_mspm0g3519 zephyr/samples/net/wisun/router_node -d build/router_ofdm \
       -- -DEXTRA_CONF_FILE=overlay-ofdm-o1-mcs6.conf

   # Any other PHY: pick one profile from the PHY and channel plan tables
   west build -p -b lp_mspm0g3519 zephyr/samples/net/wisun/router_node -d build/router_eu \
       -- -DCONFIG_WISUN_PHY_EU_1A_PLAN32=y

The network name, the PAN ID and the PHY must match the border router, or the node never joins.
Set them on the build line, or in ``prj.conf``:

.. code-block:: bash

   west build -p -b lp_mspm0g3519 zephyr/samples/net/wisun/router_node -d build/router -- \
       -DCONFIG_WISUN_NETWORK_NAME=\"MyNetwork\" -DCONFIG_WISUN_PAN_ID=0x1234 \
       -DCONFIG_WISUN_PHY_NA_OFDM_O1_MCS5_PLAN5=y

The PHY profiles are listed in `PHY and channel plan`_; the other options in `Configuration`_.

The image uses both RAM banks of the LP-MSPM0G3519. The second bank holds the heap of the stack,
the network packet pools, the TCP connection pool, the MT message pools and the log buffer
(``CMakeLists.txt``). Keep about 21 KB of main RAM free: it is the libc heap mbed TLS allocates
from during the EAP-TLS join, and with less the certificate check of the border router fails
(``TLS error: -9984``).

Flash the CC1407 (RCP firmware)
===============================

The CC1407 needs the Wi-SUN RCP firmware. It is not part of this tree. The image of this release is
``CC1407_wisun_rcp_795d04.bin``, a layered image. It is attached to the release and can be downloaded
from https://github.com/TexasInstruments/ti-wisunfantund/raw/release/artifacts/CC1407_wisun_rcp_795d04.bin.

There are two kinds of image:

- ``rcp_trx.out``, the layered image: FSK and SUN OFDM profiles, frames of up to 2047 bytes. The
  defaults of this sample fit this image.
- ``1407_rcp.out``, the older image: FSK profiles only, frames of up to 704 bytes. With it, build
  the host with ``-DCONFIG_WISUN_RCP_HOST_PHY_MTU=704``. A larger value makes the host build
  frames this image cannot carry.

Program the image into the CC1407 with SmartRF Studio, through the CC1407's debug probe.
Nothing has to run on the host for this. The router node resets the CC1407 at start, which then
runs the RCP firmware.

Flash the MSPM0
===============

.. code-block:: bash

   west flash -d build/router \
       --openocd <openocd>/bin/openocd --openocd-search <openocd>/share/openocd/scripts

With more than one XDS110 connected, select the LaunchPad by its serial number:

.. code-block:: bash

   west flash -d build/router --openocd ... --openocd-search ... \
       --cmd-pre-init "adapter serial <serial>"

``west flash`` keeps the saved network state (see `Saved network state`_). To start from a clean
device, or to recover a board whose image faults at boot, mass-erase first:

.. code-block:: bash

   <openocd>/bin/openocd -s <openocd>/share/openocd/scripts \
       -c "adapter driver xds110; adapter serial <serial>; adapter speed 1000" \
       -f target/ti_mspm0.cfg -c init -c mspm0_mass_erase -c "flash probe 0" \
       -c "program build/router/zephyr/zephyr.elf verify" -c shutdown

OpenOCD prints ``clearing lockup after double fault`` many times while it connects to an erased or
faulted device. That is harmless.

Run
===

Open the console of the LaunchPad (first serial port of its XDS110):

.. code-block:: bash

   picocom -b 115200 /dev/serial/by-id/usb-Texas_Instruments_XDS110_*_<serial>-if00

Reset the board. A first join looks like this (abridged):

.. code-block:: none

   <inf> wisun_rcp_host: Wi-SUN router node: PAN 0xabcd, network "Wi-SUN Network"
   <inf> wisun_rcp_host: PHY: domain 1, class 1, mode 0x1b, PhyModeId 2, plan 1: 902200 kHz + n x 200 kHz, 129 channels
   <inf> wisun_rcp_host: Nanostack HAL up, heap 35000 bytes
   <inf> wisun_rcp_host: RCP EUI-64 00:12:4b:00:15:05:cb:4b
   <inf> wisun_rcp_host: Wi-SUN router joining (status 6)
   <inf> router_node: still joining (Wi-SUN join state 2)
   ...
   <inf> wisun_rcp_host_ns: [core] RPL Ready
   <inf> wisun_rcp_host_ns: [WSND] Wi-SUN bootstrap ready
   <inf> wisun_rcp_host: Wi-SUN router joined the PAN (status 0)
   <inf> wisun_rcp_host: link-local fe80:0000:0000:0000:0212:4b00:1505:cb4b
   <inf> wisun_rcp_host: global 2020:abcd:0000:0000:0212:4b00:1505:cb4b
   <inf> router_node: router node connected
   <inf> router_node: state 3

What the lines mean:

- ``RCP EUI-64 ...``: the CC1407 answered. If this line never comes, the host prints
  ``waiting for RCP_INIT_CNF``: see `Troubleshooting`_.
- ``still joining (state 2)``: discovery, authentication and routing setup are running. A first
  join takes minutes; most of it is the border router's advertisement timing and the EAP-TLS
  handshake.
- ``state 3``: joined. The node has its global IPv6 address and routes for other nodes.

States printed by the sample (``enum wisun_router_state``):

.. list-table::
   :header-rows: 1
   :widths: 15 85

   * - Value
     - State
   * - 0
     - Not started
   * - 1
     - Waiting for the RCP
   * - 2
     - Joining
   * - 3
     - Connected
   * - 4
     - Lost the PAN
   * - 5
     - Start failed

UDP, TCP and CoAP
*****************

This part follows the transport guide of the TI SDK router node example
(``udp_nanostack_mesh_tirf``): what the node does with UDP, TCP and CoAP after it has joined, how
to test each of them, and what to tune. All three use Zephyr APIs: sockets, the CoAP service and
zperf.

Quick reference
===============

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Item
     - In this sample
   * - TCP
     - Client. Connects to ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR``, port 5678, once the node has
       joined; sends a short message every 10 seconds; logs what the server sends; connects again
       5 seconds after a failure.
   * - CoAP
     - Server on UDP port 5683 with the resource ``led`` (GET, PUT, POST), used by the ``coap``
       command of the TI pySpinel CLI.
   * - UDP
     - Zephyr UDP sockets work over the mesh. The sample itself opens one UDP socket, the zperf
       server on port 5001. It does not send application UDP by itself.
   * - Throughput test
     - zperf (iperf 2) servers on UDP and TCP port 5001
   * - LEDs
     - Red and green LaunchPad LEDs, switched only through the CoAP ``led`` resource
   * - Buttons
     - Not used
   * - Start
     - Automatic at power-up: join, then TCP client and servers. No host and no command needed.
   * - Switch a feature off
     - ``CONFIG_ROUTER_NODE_TCP_CLIENT=n``, ``CONFIG_ROUTER_NODE_COAP_LED=n``,
       ``CONFIG_NET_ZPERF=n``, ``CONFIG_NET_TCP=n``

Border router side
==================

The node talks to a TI Wi-SUN border router that runs as a network co-processor (NCP). Its host
runs one of two tools, and the two cannot use the border router at the same time because they
share its UART:

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Host tool
     - Use it for
   * - ``wfantund`` (Linux)
     - TCP and UDP to the node from normal Linux programs through the ``wfan0`` interface: a TCP
       server for the `TCP client`_, ``ping``, ``iperf``
   * - pySpinel CLI
     - The ``coap`` command for `CoAP LED`_, and the network status commands
       (``connecteddevices``, ``ipv6addresstable``)

With pySpinel, bring the network up before the node is powered:

.. code-block:: none

   spinel-cli > networkname <name>
   spinel-cli > panid <PAN ID>
   spinel-cli > ifconfig up
   spinel-cli > wisunstack start
   spinel-cli > ipv6addresstable

``ipv6addresstable`` prints the global address of the border router, which is the default kind of
value for ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR``. ``connecteddevices`` lists the global addresses of
the joined nodes.

TCP client
==========

The node is the TCP client and the server runs behind the border router, for example on the
border router host. The options are in the ``Kconfig`` file of this sample:

.. list-table::
   :header-rows: 1
   :widths: 45 25 30

   * - Option
     - Default
     - Meaning
   * - ``CONFIG_ROUTER_NODE_TCP_CLIENT``
     - y
     - Connect to the server once the node has joined
   * - ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR``
     - ``"2020:abcd::212:4b00:339a:6bde"``
     - IPv6 address of the server
   * - ``CONFIG_ROUTER_NODE_TCP_PEER_PORT``
     - 5678
     - Port of the server
   * - ``CONFIG_ROUTER_NODE_TCP_SEND_INTERVAL``
     - 10
     - Seconds between two messages
   * - ``CONFIG_ROUTER_NODE_TCP_RECONNECT_DELAY``
     - 5
     - Seconds before a new connection attempt

**Set the server address first.** The default of ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR`` is the
address of one particular border router board. The address of yours differs, because it contains
the hardware address (EUI-64) of the border router. With the default left in place the node joins
and then logs ``TCP: connect failed`` every few seconds.

#. Read the global address of the border router. On the host of a TI NCP border router with
   ``wfantund`` it is the ``scope global`` address of the ``wfan0`` interface:

   .. code-block:: console

      $ ip -6 addr show wfan0
          inet6 2020:abcd::212:4b00:339a:6bde/64 scope global
          inet6 fe80::212:4b00:339a:6bde/64 scope link

   With the pySpinel CLI of the TI SDK, ``ipv6addresstable`` prints the same address.

   The address is the network prefix followed by the EUI-64 of the border router with the
   seventh bit of its first byte inverted: hardware address ``00:12:4b:00:33:9a:6b:de`` and
   prefix ``2020:abcd::/64`` give ``2020:abcd::212:4b00:339a:6bde``.

#. Set it in ``prj.conf`` or on the build command line. The value is the plain IPv6 address in
   text form: no brackets, no ``/64`` and no port. Use the global address, not the ``fe80::``
   one.

   .. code-block:: cfg

      CONFIG_ROUTER_NODE_TCP_PEER_ADDR="2020:abcd::212:4b00:339a:6bde"

   .. code-block:: bash

      west build -p -b lp_mspm0g3519 samples/net/wisun/router_node -- \
        -DCONFIG_ROUTER_NODE_TCP_PEER_ADDR=\"2020:abcd::212:4b00:339a:6bde\"

   A value that is not an IPv6 address is reported once at run time
   (``TCP: "..." is not an IPv6 address``) and the client does not start.

#. Start a TCP server on that address before the node joins, for example with netcat on the
   border router host:

   .. code-block:: bash

      nc -6 -k -l 5678

The node then logs, and the server prints one ``router node message <n>`` line every 10 seconds:

.. code-block:: none

   <inf> router_node: router node connected
   <inf> router_node: TCP: connecting to [2020:abcd::212:4b00:339a:6bde]:5678
   <inf> router_node: TCP: connected
   <inf> router_node: TCP: sent message 0 (22 B)

What the server sends back is logged as a hex dump (``TCP: received``). When the server closes
the connection or the connection fails, the node connects again after
``CONFIG_ROUTER_NODE_TCP_RECONNECT_DELAY``. The first attempt right after a join can time out
(``TCP: connect failed (116)``) because the border router has no route back to the node yet; the
next attempt succeeds.

A TI NCP border router needs firmware that hands TCP to its host, see `Known limits`_. The pySpinel
CLI is not a TCP server for this client: it answers the connection with a reset, so run
``wfantund`` on the border router host for TCP.
``CONFIG_ROUTER_NODE_TCP_CLIENT=n`` removes the client; ``CONFIG_NET_TCP=n``
removes TCP.

CoAP LED
========

``CONFIG_ROUTER_NODE_COAP_LED`` (default y) starts a CoAP server on UDP port 5683 with the
resource ``led`` of the TI Wi-SUN CoAP node (``src/coap_led.c``). The ``coap`` command of the TI
pySpinel CLI on a border router uses it:

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Request
     - Answer
   * - GET
     - 2.05 with a two-byte payload: state of the red LED, state of the green LED
   * - PUT or POST
     - Payload of two bytes: LED (0 red, 1 green) and state (0 off, 1 on). 2.04 when done,
       4.00 for another payload.

The LEDs are the devicetree aliases ``coap-rled`` and ``coap-gled``, set in
``boards/lp_mspm0g3519.overlay`` to the red and the green LED of the LaunchPad. The option is off
on a board without these aliases.

On the pySpinel console of the border router, with the global address of the node:

.. code-block:: none

   spinel-cli > coap 2020:abcd::212:4b00:1506:45e6 post con led --led_state r 1
   CoAP packet received from 2020:abcd::212:4b00:1506:45e6: type: 2 (Acknowledgement), ... code: 2.04 (Changed)
   LED state successfully set
   spinel-cli > coap 2020:abcd::212:4b00:1506:45e6 get con led
   CoAP packet received from 2020:abcd::212:4b00:1506:45e6: type: 2 (Acknowledgement), ... code: 2.05 (Content)
   RLED state: On, GLED state: Off

The node logs ``CoAP: red LED on``. Use confirmable requests (``con``): pySpinel only reports
the answer to those. Another resource is one more ``COAP_RESOURCE_DEFINE()`` in
``src/coap_led.c``. The CoAP server takes one eventfd next to the one of the socket services
(``CONFIG_ZVFS_EVENTFD_MAX=2`` in ``prj.conf``).

UDP
===

Zephyr UDP sockets work over the mesh as on any Zephyr network interface: ``zsock_socket()``,
``zsock_sendto()`` and ``zsock_recvfrom()`` with the global address of the node. The stack keeps
the UDP ports it uses itself (for example DHCPv6) and hands every other datagram to Zephyr.

The sample has no UDP application code. Its UDP use is the zperf server on port 5001
(`Throughput test`_) and the CoAP server on port 5683, which is UDP underneath.

Test procedures
===============

Each test starts from a joined node (``router node connected`` in its log).

.. list-table::
   :header-rows: 1
   :widths: 22 43 35

   * - Test
     - Steps
     - Pass
   * - 1. Reachability
     - On the border router host: ``ping -6 <node global address>``
     - Replies.
   * - 2. TCP connection
     - Start a server on the border router host (``nc -6 -k -l 5678``), set
       ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR`` to the border router address, power the node.
     - Node logs ``TCP: connected``.
   * - 3. TCP data, node to server
     - Leave the connection of test 2 open.
     - The server prints ``router node message <n>`` every 10 seconds.
   * - 4. TCP data, server to node
     - Type a line into the ``nc`` server.
     - Node logs ``TCP: received`` with the bytes.
   * - 5. TCP reconnect
     - Stop the server, wait, start it again.
     - Node logs ``TCP: closed by the server``, then ``TCP: connecting`` every 5 seconds, then
       ``TCP: connected``.
   * - 6. CoAP LED
     - On the pySpinel console: ``coap <node global address> post con led --led_state r 1``,
       then ``coap <node global address> get con led``
     - ``LED state successfully set``, the red LED is on, and the GET prints
       ``RLED state: On``.
   * - 7. Throughput
     - ``iperf`` from the border router host, see `Throughput test`_
     - Node logs ``zperf udp rx`` or ``zperf tcp rx`` with the result.

Deployment
==========

.. code-block:: none

   Router node (TCP client, CoAP server)      Border router (NCP)       Host
   +--------------------------------+   Wi-SUN  +--------------+  UART  +------------------------+
   | sample on LP-MSPM0G3519        | <-------> | TI NCP       | <----> | wfantund: TCP server,  |
   | + CC1407                       |  1..n hops| firmware     |        |   ping, iperf          |
   +--------------------------------+           +--------------+        | pySpinel: coap command |
                                                                        +------------------------+

The node is the TCP client and the server is on the border router host: the data collection case,
where nodes report to a gateway. The TCP client was run from nodes at one and two hops.

For a TCP server on the host of a TI NCP border router, the border router firmware has to hand
TCP to its host (`Known limits`_).

TCP between two router nodes of this sample is not set up: the sample has no TCP server for the
client's messages. ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR`` accepts any global address, so a node
that runs a Zephyr TCP server on port 5678 can be the peer.

TCP parameters
==============

Application settings, in the ``Kconfig`` of this sample:

.. list-table::
   :header-rows: 1
   :widths: 45 15 40

   * - Option
     - Default
     - Meaning
   * - ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR``
     - see `TCP client`_
     - Server address
   * - ``CONFIG_ROUTER_NODE_TCP_PEER_PORT``
     - 5678
     - Server port
   * - ``CONFIG_ROUTER_NODE_TCP_SEND_INTERVAL``
     - 10 s
     - Time between two messages
   * - ``CONFIG_ROUTER_NODE_TCP_RECONNECT_DELAY``
     - 5 s
     - Wait before a new connection attempt

Stack settings. TCP is Zephyr's (``subsys/net/ip/tcp.c``), so these are Zephyr options:

.. list-table::
   :header-rows: 1
   :widths: 45 15 40

   * - Option
     - In this sample
     - Meaning
   * - ``CONFIG_NET_SOCKETS_CONNECT_TIMEOUT``
     - 30000 ms
     - Longest wait for the answer to a connection request. A request and its answer take
       seconds over several hops.
   * - ``CONFIG_NET_TCP_INIT_RETRANSMISSION_TIMEOUT``
     - 200 ms (Zephyr default)
     - First retransmission timeout. Raise it for paths of several hops, where a round trip takes
       longer than this default.
   * - ``CONFIG_NET_TCP_RETRY_COUNT``
     - 9 (Zephyr default)
     - Retransmissions before the connection is given up
   * - ``CONFIG_NET_TCP_MAX_SEND_WINDOW_SIZE``, ``CONFIG_NET_TCP_MAX_RECV_WINDOW_SIZE``
     - 2440 B
     - Window: two full segments. A larger window needs more packet buffers
       (``CONFIG_NET_BUF_RX_COUNT``, ``CONFIG_NET_BUF_TX_COUNT``) and so more RAM.
   * - ``CONFIG_NET_MAX_CONN``, ``CONFIG_NET_MAX_CONTEXTS``
     - 5
     - Sockets: zperf UDP, zperf TCP listening and accepted, TCP client, CoAP
   * - ``CONFIG_ZVFS_POLL_MAX``, ``CONFIG_ZVFS_EVENTFD_MAX``
     - 8, 2
     - Poll entries and eventfds of the zperf and CoAP servers. One more server needs more of
       both.

Fast retransmit and congestion avoidance are on (Zephyr defaults). The radio link sets the
throughput.

Log lines
=========

.. code-block:: none

   <inf> router_node: router node connected
   <inf> router_node: TCP: connecting to [2020:abcd::212:4b00:339a:6bde]:5678
   <inf> router_node: TCP: connected
   <inf> router_node: TCP: sent message 3 (22 B)
   <inf> router_node: TCP: received
                      61 63 6b 20 33 0a                                |ack 3.
   <wrn> router_node: TCP: connect failed (116)
   <inf> router_node: TCP: closed by the server
   <inf> router_node: CoAP: GET led, red 0 green 0
   <inf> router_node: CoAP: red LED on
   <wrn> router_node: CoAP: led request with a bad payload (1 B)
   <inf> router_node: zperf tcp rx: 0 pkts, 0 lost, 0 out of order, 87900 B in 39109 ms

Error 116 is a timeout and 111 a refused connection (no server on that port). For the TCP
segments themselves, set ``CONFIG_NET_TCP_LOG_LEVEL_DBG=y``; for CoAP,
``CONFIG_COAP_LOG_LEVEL_DBG=y``. Both need a larger ``CONFIG_LOG_BUFFER_SIZE``.

Compared with the TI SDK examples
=================================

For users of the SimpleLink SDK router node, CoAP node and border router examples (``ns_node``,
``ns_coap_node``, ``ns_br``):

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - TI SDK example feature
     - This sample
   * - Join a border router, network settings fixed at build time in SysConfig
     - Same, with Kconfig in place of SysConfig (`Configuration`_)
   * - Start without a host (autostart)
     - Always
   * - TCP client with a peer address (``WISUN_APP_TCP_MODE=2``, ``TCP_PEER_ADDR_STR``)
     - `TCP client`_, ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR``, with reconnect
   * - TCP server (``WISUN_APP_TCP_MODE=1``, port 5678)
     - Not in the sample. The zperf TCP server on port 5001 accepts connections for throughput
       tests only.
   * - TCP payload on button 2
     - A message every 10 seconds instead; no button
   * - UDP unicast and multicast on button 1
     - Not in the sample
   * - Green LED shows the TCP connection and UDP sends, red LED shows the join
     - Not in the sample; the state is in the log
   * - CoAP server, resource ``led``
     - `CoAP LED`_, same requests and payloads
   * - CoAP PAN ID allow and deny lists, ``rssi`` and ``metrics`` resources
     - Not in the sample
   * - Settings and commands sent to the node at run time by a host (NCP mode: pySpinel or
       ``wfantund`` on the node's UART), such as region, PHY, network name or the ``tcp`` commands
     - Not applicable. The node is a standalone application with no host and no shell. Every
       setting is a Kconfig option fixed at build time, the counterpart of SysConfig
       (`Configuration`_).
   * - Secure boot with MCUboot, firmware update over the air
     - Not in the sample: the image uses both flash banks

Configuration
*************

Everything is Kconfig, set in ``prj.conf`` or on the build command line. The node only joins when
network name, PAN ID, PHY and certificates match the border router.

Network
=======

.. list-table::
   :header-rows: 1
   :widths: 45 15 40

   * - Option
     - Default in this sample
     - Meaning
   * - ``CONFIG_WISUN_NETWORK_NAME``
     - ``"Wi-SUN Network"``
     - Network name. A wrong name gives silent discovery forever.
   * - ``CONFIG_WISUN_PAN_ID``
     - ``0xABCD``
     - PAN ID
   * - ``CONFIG_WISUN_NETWORK_SIZE_SMALL`` / ``_MEDIUM`` / ``_LARGE``
     - small
     - Timing preset of the stack. Use the border router's preset.
   * - ``CONFIG_WISUN_RAPID_JOIN``
     - y
     - Shorter discovery and authentication timers. Use the border router's setting.
   * - ``CONFIG_WISUN_TX_POWER_DBM``, ``CONFIG_WISUN_CCA_THRESHOLD_DBM``
     -
     - Radio
   * - ``CONFIG_WISUN_CHANNEL_FUNCTION_FIXED`` + ``CONFIG_WISUN_FIXED_CHANNEL``
     - hopping
     - One fixed channel, for bench work
   * - ``CONFIG_WISUN_UNICAST_EXCLUDED_CHANNELS``, ``CONFIG_WISUN_ASYNC_EXCLUDED_CHANNELS``
     - empty
     - Channels to leave out of hopping, e.g. ``"0-3,64"``

Application
===========

The options of the TCP client and of the CoAP LED resource are in `TCP client`_, `CoAP LED`_ and
`TCP parameters`_.

PHY and channel plan
====================

One choice selects region, operating mode and channel plan. Set exactly one
``CONFIG_WISUN_PHY_<name>=y``. The first table lists the SUN FSK profiles, which are the
combinations TI SysConfig offers for the Wi-SUN stack; the SUN OFDM profiles follow.

.. list-table::
   :header-rows: 1
   :widths: 16 14 14 6 10 8 12 10 10

   * - ``CONFIG_WISUN_PHY_...``
     - Region
     - FSK mode, rate
     - Class
     - PhyModeId
     - Channel plan
     - Channel 0
     - Spacing
     - Channels
   * - ``NA_1B_PLAN1``
     - North America
     - 1b, 50 kbps
     - 1
     - 2
     - 1
     - 902.2 MHz
     - 200 kHz
     - 129
   * - ``NA_2A_PLAN1``
     - North America
     - 2a, 100 kbps
     - 1
     - 3
     - 1
     - 902.2 MHz
     - 200 kHz
     - 129
   * - ``NA_3_PLAN2``
     - North America
     - 3, 150 kbps
     - 2
     - 5
     - 2
     - 902.4 MHz
     - 400 kHz
     - 64
   * - ``NA_4A_PLAN2``
     - North America
     - 4a, 200 kbps
     - 2
     - 6
     - 2
     - 902.4 MHz
     - 400 kHz
     - 64
   * - ``NA_5_PLAN3``
     - North America
     - 5, 300 kbps
     - 3
     - 8
     - 3
     - 902.6 MHz
     - 600 kHz
     - 42
   * - ``BZ_1B_PLAN1``
     - Brazil
     - 1b, 50 kbps
     - 1
     - 2
     - 1
     - 902.2 MHz
     - 200 kHz
     - 129
   * - ``BZ_2A_PLAN1``
     - Brazil
     - 2a, 100 kbps
     - 1
     - 3
     - 1
     - 902.2 MHz
     - 200 kHz
     - 129
   * - ``BZ_3_PLAN2``
     - Brazil
     - 3, 150 kbps
     - 2
     - 5
     - 2
     - 902.4 MHz
     - 400 kHz
     - 64
   * - ``BZ_4A_PLAN2``
     - Brazil
     - 4a, 200 kbps
     - 2
     - 6
     - 2
     - 902.4 MHz
     - 400 kHz
     - 64
   * - ``BZ_5_PLAN3``
     - Brazil
     - 5, 300 kbps
     - 3
     - 8
     - 3
     - 902.6 MHz
     - 600 kHz
     - 42
   * - ``JP_1B_PLAN21``
     - Japan
     - 1b, 50 kbps
     - 1
     - 2
     - 21
     - 920.6 MHz
     - 200 kHz
     - 38
   * - ``JP_2B_PLAN22``
     - Japan
     - 2b, 100 kbps
     - 2
     - 4
     - 22
     - 920.9 MHz
     - 400 kHz
     - 18
   * - ``JP_3_PLAN22``
     - Japan
     - 3, 150 kbps
     - 2
     - 5
     - 22
     - 920.9 MHz
     - 400 kHz
     - 18
   * - ``JP_4B_PLAN23``
     - Japan
     - 4b, 200 kbps
     - 3
     - 7
     - 23
     - 920.8 MHz
     - 600 kHz
     - 12
   * - ``JP_5_PLAN23``
     - Japan
     - 5, 300 kbps
     - 3
     - 8
     - 23
     - 920.8 MHz
     - 600 kHz
     - 12
   * - ``EU_1A_PLAN32``
     - Europe
     - 1a, 50 kbps
     - 1
     - 1
     - 32
     - 863.1 MHz
     - 100 kHz
     - 69
   * - ``EU_2A_PLAN33``
     - Europe
     - 2a, 100 kbps
     - 2
     - 3
     - 33
     - 863.1 MHz
     - 200 kHz
     - 35
   * - ``EU_3_PLAN33``
     - Europe
     - 3, 150 kbps
     - 2
     - 5
     - 33
     - 863.1 MHz
     - 200 kHz
     - 35
   * - ``EU_1A_PLAN34``
     - Europe
     - 1a, 50 kbps
     - 3
     - 1
     - 34
     - 870.1 MHz
     - 100 kHz
     - 55
   * - ``EU_2A_PLAN35``
     - Europe
     - 2a, 100 kbps
     - 4
     - 3
     - 35
     - 870.2 MHz
     - 200 kHz
     - 27
   * - ``EU_3_PLAN35``
     - Europe
     - 3, 150 kbps
     - 4
     - 5
     - 35
     - 870.2 MHz
     - 200 kHz
     - 27
   * - ``EU_1A_PLAN36``
     - Europe
     - 1a, 50 kbps
     - 1
     - 1
     - 36
     - 863.1 MHz
     - 100 kHz
     - 125
   * - ``EU_2A_PLAN37``
     - Europe
     - 2a, 100 kbps
     - 2
     - 3
     - 37
     - 863.1 MHz
     - 200 kHz
     - 62
   * - ``EU_3_PLAN37``
     - Europe
     - 3, 150 kbps
     - 2
     - 5
     - 37
     - 863.1 MHz
     - 200 kHz
     - 62

``NA_1B_PLAN1`` is the default.

SUN OFDM profiles, North America:

.. list-table::
   :header-rows: 1
   :widths: 26 20 12 12 10 12 10 10

   * - ``CONFIG_WISUN_PHY_...``
     - OFDM mode
     - Rate
     - PhyModeId
     - Channel plan
     - Channel 0
     - Spacing
     - Channels
   * - ``NA_OFDM_O1_MCS3_PLAN5``
     - Option 1, MCS3
     - 800 kbps
     - 0x23 (35)
     - 5
     - 903.2 MHz
     - 1200 kHz
     - 21
   * - ``NA_OFDM_O1_MCS4_PLAN5``
     - Option 1, MCS4
     - 1200 kbps
     - 0x24 (36)
     - 5
     - 903.2 MHz
     - 1200 kHz
     - 21
   * - ``NA_OFDM_O1_MCS5_PLAN5``
     - Option 1, MCS5
     - 1600 kbps
     - 0x25 (37)
     - 5
     - 903.2 MHz
     - 1200 kHz
     - 21
   * - ``NA_OFDM_O1_MCS6_PLAN5``
     - Option 1, MCS6
     - 2400 kbps
     - 0x26 (38)
     - 5
     - 903.2 MHz
     - 1200 kHz
     - 21
   * - ``NA_OFDM_O2_MCS5_PLAN4``
     - Option 2, MCS5
     - 800 kbps
     - 0x35 (53)
     - 4
     - 902.8 MHz
     - 800 kHz
     - 32
   * - ``NA_OFDM_O2_MCS6_PLAN4``
     - Option 2, MCS6
     - 1200 kbps
     - 0x36 (54)
     - 4
     - 902.8 MHz
     - 800 kHz
     - 32

The OFDM channel plans have no FAN 1.0 operating class: the stack is configured with the
regulatory domain and the channel plan ID. The border router must use the same OFDM mode and
channel plan. OFDM needs the layered RCP image (``rcp_trx.out``) on the CC1407;
``1407_rcp.out`` is FSK only.

``CONFIG_WISUN_PHY_CUSTOM=y`` makes domain, class, mode, PhyModeId, channel 0, spacing and channel
count editable. The build stops when the operating mode and the PhyModeId do not name the same PHY.

The CC1407 firmware must support the selected PHY. The host reports a PHY the radio refuses as
``RCP Set CNF received with status <non-zero>, set attribute ID: 4101``.

Certificates
============

``certs/`` holds the public Arm Mbed Wi-SUN test credentials (root CA "CN = CA") that this port
previously carried in a header of the stack glue. They match a border router that runs with the
same test certificate authority. The private key is public knowledge: use them for development
only.

.. list-table::
   :header-rows: 1
   :widths: 20 40 40

   * - File
     - Content
     - Kconfig option
   * - ``root_ca.pem``
     - Root CA certificate (trust anchor)
     - ``CONFIG_WISUN_ROOT_CERTIFICATE_FILE``
   * - ``router_cert.pem``
     - Certificate of this node
     - ``CONFIG_WISUN_OWN_CERTIFICATE_FILE``
   * - ``router_key.pem``
     - EC private key of ``router_cert.pem``
     - ``CONFIG_WISUN_OWN_KEY_FILE``

A product supplies its own three PEM files and points these three options at them:

.. code-block:: none

   CONFIG_WISUN_ROOT_CERTIFICATE_FILE
   CONFIG_WISUN_OWN_CERTIFICATE_FILE
   CONFIG_WISUN_OWN_KEY_FILE

Relative paths are taken from the application directory.

Memory and logging
==================

.. list-table::
   :header-rows: 1
   :widths: 40 15 45

   * - Option
     - Default
     - Meaning
   * - ``CONFIG_WISUN_RCP_HOST_HEAP_SIZE``
     - 35000 in this sample
     - Heap of the stack
   * - ``CONFIG_WISUN_RCP_HOST_HEAP_IN_SRAM1``
     - y in this sample
     - Put that heap in the second RAM bank
   * - ``CONFIG_WISUN_RCP_HOST_TRACE``
     - y
     - Stack trace on the console. ``n`` makes the image smaller.
   * - ``CONFIG_WISUN_RCP_HOST_MT_MSG_SIZE``
     - 2064
     - Buffer for one message from the RCP. Must hold a full 2047 byte radio frame.
   * - ``CONFIG_WISUN_NV_SETTINGS``
     - y
     - Keep network state across resets (`Saved network state`_)

Saved network state
*******************

The stack stores its keys, frame counters and routing state through Zephyr settings on NVS, in a
16 KB partition at the top of flash (``storage_partition`` in ``boards/lp_mspm0g3519.overlay`` of
this sample). After a reset the node rejoins without a new authentication.

A mass erase clears this state and the next join is a full one. Without
``CONFIG_WISUN_NV_SETTINGS`` the node does a full join after every reset.

Use it from an application
**************************

Direct API, ``#include <zephyr/net/wisun.h>``:

.. code-block:: c

   int ret = wisun_router_start();              /* start stack, RCP link and join */
   wisun_router_wait_connected(K_FOREVER);      /* 0 when joined */
   enum wisun_router_state s = wisun_router_state_get();
   wisun_router_log_stats();                    /* link counters to the log */

Zephyr network interface (``CONFIG_NET_L2_WISUN``, on in this sample): the node appears as
interface ``wisun0``. The stack starts when the interface comes up, the interface leaves the
dormant state when the node has joined, and the node's link-local and global addresses are set on
it. Zephyr UDP and TCP sockets then work over the mesh (``CONFIG_NET_UDP`` and
``CONFIG_NET_TCP``, both on in this sample; an application that needs only UDP can set
``CONFIG_NET_TCP=n``). The TCP client of this sample (``tcp_client_run()`` in ``src/main.c``,
see `TCP client`_) is a starting point for an application connection. The stack keeps
neighbor discovery, DHCPv6, ICMPv6 echo replies and routing to itself.

The application runs in its own threads. All stack code runs on one thread (``ns_event_loop``,
priority 5), timers on ``ns_hal_timer`` (priority 3) and the SPI receive path on the TRX link
thread (priority 2).

Throughput test
===============

The sample runs zperf servers on UDP and TCP port 5001. From the border router
host, with ``iperf`` 2 (the node logs ``zperf udp rx`` or ``zperf tcp rx`` with the result):

.. code-block:: bash

   iperf -V -u -c <node IPv6 address> -p 5001 -l 1232 -t 10 -b 40k   # UDP
   iperf -V -c <node IPv6 address> -p 5001 -t 30                     # TCP

The UDP and the TCP server each keep one session. Wait for the result line of the node before the
next test: a UDP test only ends when the node receives the final datagram, which a congested mesh
can lose, and a TCP test only ends when the queued data has arrived. Until then the next test is
refused (``Cannot get a session!`` or ``Dropping TCP connection, reached maximum limit``). Offer
UDP at a rate near the capacity of the path (``-b``); the default of ``iperf`` 2 is 1 Mbit/s,
which congests a 50 kbps mesh for longer than the test runs.

Join order
==========

A router joins after the router before it on the path has joined, so the join time grows with the
number of hops. With the saved state a router skips the certificate exchange. If the routers stay
at join state 3 or 4 after the border router was reflashed, erase their saved state
(``west flash`` with a mass erase).

Troubleshooting
***************

.. list-table::
   :header-rows: 1
   :widths: 30 30 40

   * - Symptom
     - Likely cause
     - What to do
   * - ``waiting for RCP_INIT_CNF`` repeats
     - CC1407 not answering: no RCP firmware, or wiring
     - Flash the RCP firmware (`Flash the CC1407 (RCP firmware)`_). Check the six signals of
       `Requirements`_.
   * - ``still joining (state 2)`` forever, no other activity
     - Network name, PAN ID or PHY differs from the border router
     - Compare with the border router settings. The ``PHY:`` line at boot shows what the node uses.
   * - ``RCP Set CNF ... status`` non-zero for attribute 4101
     - The RCP firmware does not support the selected PHY
     - Use a PHY the firmware supports, or newer RCP firmware.
   * - Join stops during authentication
     - Certificates do not match the border router's certificate authority
     - Use matching certificates on both sides.
   * - ``MT rx frame of N bytes exceeds buffer``
     - ``CONFIG_WISUN_RCP_HOST_MT_MSG_SIZE`` lowered
     - Keep it at 2061 or more.
   * - ``rx header declares payload length ... > max 122``, ``crc_errors`` rising
     - Bit errors on the SPI link
     - Check the board seating. Try ``spi-max-frequency = <2000000>`` in the overlay.
   * - Build stops with "cannot be combined with CONFIG_MBEDTLS"
     - Zephyr's mbed TLS enabled
     - Disable it and whatever selects it.
   * - ``TCP: connect failed (116)`` every few seconds
     - ``CONFIG_ROUTER_NODE_TCP_PEER_ADDR`` is not the address of your server, or the border
       router does not hand TCP to its host
     - Set the address (`TCP client`_). Check `Known limits`_ for the border router firmware.
       One failure right after the join is normal.
   * - ``TCP: connect failed (111)``
     - No server on that port, or pySpinel is attached to the border router
     - Start the server; use ``wfantund`` on the host for TCP.
   * - No answer to the pySpinel ``coap`` command
     - Node not joined, wrong address, or a non-confirmable request
     - Check ``connecteddevices``; use the global address and ``con``.
   * - ``zvfs_eventfd failed (-12)`` at boot, then no ``router_node`` log lines
     - A server was added without an eventfd for it
     - Raise ``CONFIG_ZVFS_EVENTFD_MAX``.
   * - Board does not start after flashing
     - Old image faulted and left the device locked up
     - Mass-erase and program (`Flash the MSPM0`_).

``CONFIG_WISUN_RCP_HOST_LINK_LOG_LEVEL_DBG=y`` logs every SPI transfer.
``wisun_router_log_stats()`` prints the link counters, including CRC errors.

Related tests
*************

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Path
     - What it does
   * - ``tests/modules/ti-wisun-nanostack/nv``
     - On-target test of the saved-state layer.

Where the code is
*****************

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Path
     - Content
   * - ``samples/net/wisun/router_node/src/main.c``
     - This sample: the TCP client (``tcp_client_run()``) and the start of the zperf UDP and TCP
       servers (``zperf_servers_start()``). The sample has no UDP socket code of its own.
   * - ``samples/net/wisun/router_node/src/coap_led.c``
     - CoAP server with the ``led`` resource
   * - ``samples/net/wisun/router_node/Kconfig``
     - Options of the TCP client (server address and port) and of the CoAP LED resource
   * - ``subsys/net/lib/zperf``
     - zperf servers: ``zperf_udp_receiver.c`` and ``zperf_tcp_receiver.c``
   * - ``subsys/net/ip``
     - Zephyr UDP and TCP (``udp.c``, ``tcp.c``) and the socket layer
   * - ``modules/lib/ti-wisun-nanostack``
     - TI Nanostack and mbed TLS 2.22, west project
   * - ``modules/ti-wisun-nanostack/rcp_host``
     - Host side of the TI RCP protocol, TI code with two local fixes listed in its ``README.md``
   * - ``modules/ti-wisun-nanostack``
     - Zephyr port: OS layer, timers, entropy, trace, saved state, MT framing, SPI link, router
       glue, Kconfig
   * - ``include/zephyr/net/wisun.h``
     - Application API
   * - ``subsys/net/l2/wisun``
     - Zephyr network interface (L2). ``wisun_l2.c`` passes whole IPv6 packets between Zephyr and
       the stack: UDP and TCP from Zephyr sockets go out through ``wisun_router_ip6_send()``, and
       the stack hands received UDP and TCP to Zephyr in
       ``nanostack_process_stream_net_from_stack()`` (both in
       ``modules/ti-wisun-nanostack/wisun_router.c``).
   * - ``drivers/spi/spi_mspm0.c``, ``soc/ti/mspm``
     - Two host-side additions: asynchronous SPI transfers, and clearing a stale SRAM error flag at
       boot

What was tested
***************

On LP-MSPM0G3519 + CC1407, Zephyr 4.4.0, SDK 1.0.1:

- Build: all 24 FSK and 6 OFDM profiles, the custom PHY, the overlays, and the option variants
  of `Configuration`_ build without warnings.
- Hardware: the default image (North America, 50 kbps) joins a TI border router after a mass
  erase. After a reset with the saved state kept it connects again without a new
  authentication.
  ``west flash`` with TI OpenOCD programs the board.

- UDP and TCP through the Zephyr network interface: zperf from the border router host to the
  node over one to five hops.
- CoAP: the pySpinel console of the border router read and set the LED resource of a node at
  one hop (GET, PUT and POST, confirmable), at 50 kbps.
- TCP client: nodes at one and two hops connected to a server on the border router host and
  exchanged a message and an answer every 10 seconds.

- OFDM: each of the six profiles joined a Linux border router on the same mode and carried
  1200-byte UDP datagrams in both directions, with the layered RCP image.

Not tested on hardware: the 300 kbps profile and the other regional FSK profiles.

Known limits
************

- Router role only. No border router role on the host.
- The regulatory duty-cycle limits of SysConfig are not applied: the host has no way to pass them
  to the RCP.
- Frequency hopping, CSMA and acknowledgements run on the CC1407; their timing is a property of
  the RCP firmware.
- The join blocks the stack thread for several seconds during the EAP-TLS key exchange.
- TCP: the stack hands TCP addressed to the node to Zephyr and opens no TCP socket of its own. A
  TCP peer on the host of a TI NCP border router needs border router firmware that hands TCP to
  its host in the same way; the stock NCP firmware answers such connections with a reset.
- zperf: one UDP and one TCP session at a time.

Porting to another host board
*****************************

The stack, the RCP link, the L2 and the sample sources name no board, SoC or pin. They use four
things, all taken from devicetree and Kconfig:

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Needed
     - Taken from
   * - SPI bus, chip select, INT and RESET of the CC14xx
     - The ``ti,cc14xx-trx`` devicetree node
   * - Entropy for the stack and its TLS
     - ``chosen zephyr,entropy``
   * - Flash for the saved state
     - ``storage_partition``, through settings / NVS
   * - RAM for the stack heap
     - Main RAM, or a ``zephyr,memory-region`` named ``SRAM1``

A new host board needs no source change. Its details are in these places:

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - File
     - Content
   * - ``boards/<vendor>/<board>/boosterpack_connector.dtsi``
     - The host's BoosterPack connector: MCU pin of each header pin (``boosterpack_header``) and the
       SPI controller of pins 7, 14, 15 (``boosterpack_spi``). Part of the board, used by every
       BoosterPack.
   * - ``boards/shields/ti_bp_em_cc1407/boards/<board>.overlay``
     - Only if the host differs from the standard connector (shared SPI bus, a pin not connected).
       See the shield's ``doc/index.rst``.
   * - ``samples/net/wisun/router_node/boards/<board>.overlay``
     - Memory layout: code partition, ``storage_partition``, and the ``SRAM1`` region if the heap
       goes to a second RAM bank. Not needed if the board's own layout fits.
   * - ``samples/net/wisun/router_node/boards/<board>.conf``
     - Sizes: ``CONFIG_SETTINGS_NVS_SECTOR_COUNT`` (storage size / flash sector size),
       ``CONFIG_WISUN_RCP_HOST_HEAP_SIZE``, ``CONFIG_WISUN_RCP_HOST_HEAP_IN_SRAM1``.

``<board>`` is the board name, with the SoC qualifier when the board has several. The samples add
the ``ti_bp_em_cc1407`` shield themselves, so the build command only changes in ``-b <board>``.

Checks on the new board:

#. The image is about 450 KB and needs about 105 KB of RAM with the 35000 byte heap of this
   sample, of which at least 21 KB must stay free for the libc heap of the EAP-TLS join.
#. The board has an entropy driver. If it cannot be read at any time (a driver that gives a fixed
   amount once, at boot), set ``CONFIG_WISUN_RCP_HOST_ENTROPY_DRBG=y``.
#. ``CONFIG_MBEDTLS`` is off (the stack links its own mbed TLS).
#. Bring-up: the line ``RCP EUI-64 ...`` in the log of this sample shows that SPI, INT and
   RESET_N to the RCP work.

Add the board to ``platform_allow`` in ``sample.yaml`` and in the ``testcase.yaml`` of the test.
