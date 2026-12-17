.. _ti_bp_em_cc1407:

TI BP-EM-CC1407: Sub-1 GHz transceiver BoosterPack
##################################################

Overview
********

The BP-EM-CC1407 carries a CC1407 Sub-1 GHz transceiver (TRX). A host MCU
drives it over SPI, with one interrupt line and one reset line. With the
Wi-SUN RCP firmware the CC1407 is the radio co-processor of the Wi-SUN FAN
host stack (:kconfig:option:`CONFIG_WISUN_RCP_HOST`).

The shield adds one ``ti,cc14xx-trx`` devicetree node, labelled
``ti_cc14xx``. The Wi-SUN RCP link takes the SPI bus and the pins from that
node; no source file names a pin.

Pins assignments
================

+--------------------+----------+--------------------------------------------+
| BoosterPack pin    | Signal   | Function                                   |
+====================+==========+============================================+
| 7                  | SCLK     | SPI clock (``boosterpack_spi``)            |
+--------------------+----------+--------------------------------------------+
| 14                 | POCI     | SPI data to the host                       |
+--------------------+----------+--------------------------------------------+
| 15                 | PICO     | SPI data to the TRX                        |
+--------------------+----------+--------------------------------------------+
| 18                 | CS_N     | Chip select, active low                    |
+--------------------+----------+--------------------------------------------+
| 23                 | INT      | Active low: the TRX has data for the host  |
+--------------------+----------+--------------------------------------------+
| 36                 | RESET_N  | Low holds the TRX in reset                 |
+--------------------+----------+--------------------------------------------+

SPI runs at 4 MHz, mode 0, MSB first.

Requirements
************

The host board describes its BoosterPack connector in its own board
directory (``boosterpack_connector.dtsi``): a ``boosterpack_header`` GPIO
nexus node that passes the GPIO flags through, and a ``boosterpack_spi`` label
on the SPI controller of pins 7, 14 and 15. A host with that description
needs nothing else.

A host that differs from the standard connector has one file,
``boards/<board>.overlay`` in the shield directory, with the differences only:

+-----------------------------------------+----------------------------------+
| Host                                    | Difference                       |
+=========================================+==================================+
| ``lp_mspm0g3519``                       | SPI1 clock on PB31 (pin 7)       |
|                                         | instead of the board default.    |
+-----------------------------------------+----------------------------------+

Adding a host board
===================

#. In the board directory, add or complete ``boosterpack_connector.dtsi``
   (pins 18, 23 and 36 in ``boosterpack_header``, and ``boosterpack_spi``).
#. Only if the host differs (shared SPI bus, a pin that is not connected,
   another peripheral on one of the pins), add ``boards/<board>.overlay``
   here.
#. Build ``samples/net/wisun/router_node`` to check the link: its log shows
   ``RCP EUI-64 ...`` when SPI, INT and RESET_N work.

Programming
***********

Set ``--shield ti_bp_em_cc1407`` when you invoke ``west build``. The Wi-SUN
and CC1407 samples add the shield themselves. For example:

.. zephyr-app-commands::
   :zephyr-app: samples/net/wisun/router_node
   :board: lp_mspm0g3519
   :shield: ti_bp_em_cc1407
   :goals: build
