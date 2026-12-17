/*
 * Copyright (c) 2026 Texas Instruments Incorporated
 * SPDX-License-Identifier: Apache-2.0
 *
 * CoAP server with the "led" resource of the TI Wi-SUN CoAP node, so that the
 * coap command of the TI pySpinel CLI on a border router reads and sets the
 * LEDs of this node:
 *   GET        answers 2.05 with the payload [red state, green state]
 *   PUT, POST  take the payload [LED (0 red, 1 green), state (0 off, 1 on)]
 *              and answer 2.04, or 4.00 for another payload
 */

#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/coap_service.h>

LOG_MODULE_DECLARE(router_node, LOG_LEVEL_INF);

#define LED_RED   0
#define LED_GREEN 1

static const struct gpio_dt_spec leds[] = {
	[LED_RED] = GPIO_DT_SPEC_GET(DT_ALIAS(coap_rled), gpios),
	[LED_GREEN] = GPIO_DT_SPEC_GET(DT_ALIAS(coap_gled), gpios),
};
static uint8_t led_state[ARRAY_SIZE(leds)];

static const uint16_t coap_port = 5683;

COAP_SERVICE_DEFINE(router_node_coap, NULL, &coap_port, COAP_SERVICE_AUTOSTART);

/* Piggybacked answer to a confirmable request, a non-confirmable one otherwise */
static int led_respond(struct coap_resource *resource, struct coap_packet *request,
		       struct net_sockaddr *addr, net_socklen_t addr_len, uint8_t code,
		       const uint8_t *payload, uint16_t len)
{
	uint8_t data[32];
	uint8_t token[COAP_TOKEN_MAX_LEN];
	struct coap_packet response;
	uint8_t tkl = coap_header_get_token(request, token);
	uint8_t type = coap_header_get_type(request) == COAP_TYPE_CON ? COAP_TYPE_ACK
								      : COAP_TYPE_NON_CON;
	int ret;

	ret = coap_packet_init(&response, data, sizeof(data), COAP_VERSION_1, type, tkl, token,
			       code, coap_header_get_id(request));
	if (ret == 0 && len > 0) {
		ret = coap_append_option_int(&response, COAP_OPTION_CONTENT_FORMAT,
					     COAP_CONTENT_FORMAT_TEXT_PLAIN);
		if (ret == 0) {
			ret = coap_packet_append_payload_marker(&response);
		}
		if (ret == 0) {
			ret = coap_packet_append_payload(&response, payload, len);
		}
	}
	if (ret < 0) {
		return ret;
	}
	return coap_resource_send(resource, &response, addr, addr_len, NULL);
}

static int led_get(struct coap_resource *resource, struct coap_packet *request,
		   struct net_sockaddr *addr, net_socklen_t addr_len)
{
	LOG_INF("CoAP: GET led, red %u green %u", led_state[LED_RED], led_state[LED_GREEN]);
	return led_respond(resource, request, addr, addr_len, COAP_RESPONSE_CODE_CONTENT,
			   led_state, sizeof(led_state));
}

static int led_set(struct coap_resource *resource, struct coap_packet *request,
		   struct net_sockaddr *addr, net_socklen_t addr_len)
{
	uint16_t len;
	const uint8_t *payload = coap_packet_get_payload(request, &len);
	uint8_t code = COAP_RESPONSE_CODE_BAD_REQUEST;

	if (payload != NULL && len == 2 && payload[0] < ARRAY_SIZE(leds) && payload[1] <= 1) {
		gpio_pin_set_dt(&leds[payload[0]], payload[1]);
		led_state[payload[0]] = payload[1];
		code = COAP_RESPONSE_CODE_CHANGED;
		LOG_INF("CoAP: %s LED %s", payload[0] == LED_RED ? "red" : "green",
			payload[1] ? "on" : "off");
	} else {
		LOG_WRN("CoAP: led request with a bad payload (%u B)", len);
	}
	return led_respond(resource, request, addr, addr_len, code, NULL, 0);
}

static const char * const led_path[] = { "led", NULL };

COAP_RESOURCE_DEFINE(led, router_node_coap, {
	.get = led_get,
	.put = led_set,
	.post = led_set,
	.path = led_path,
});

static int coap_led_init(void)
{
	ARRAY_FOR_EACH(leds, i) {
		if (!gpio_is_ready_dt(&leds[i]) ||
		    gpio_pin_configure_dt(&leds[i], GPIO_OUTPUT_INACTIVE) < 0) {
			LOG_ERR("CoAP: LED %u not ready", (unsigned int)i);
			return -ENODEV;
		}
	}
	return 0;
}

SYS_INIT(coap_led_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
