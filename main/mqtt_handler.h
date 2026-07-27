/**
 * @file mqtt_handler.h
 * @brief MQTT connection handler
 *
 * Manages connection to MQTT broker.
 * Integrates with Home Assistant via MQTT Discovery.
 * Controls pump through MQTT commands.
 */

#ifndef MQTT_HANDLER_H
#define MQTT_HANDLER_H

#include "wifi_manager.h"
#include <stdbool.h>
#include <stdint.h>

/** Callback type for pump control commands */
typedef void (*mqtt_pump_cmd_cb_t)(bool on);

/**
 * @brief Initialize MQTT connection
 * @param broker_ip MQTT broker IP address
 * @param broker_port MQTT broker port
 * @param username Username (optional)
 * @param password Password (optional)
 */
void mqtt_handler_init(const char *broker_ip, uint16_t broker_port,
                        const char *username, const char *password);

/**
 * @brief Publish device status
 * @param wifi_state Current WiFi state
 * @param ip_str Device IP address
 * @param pump_on Pump state (on/off)
 * @param uptime_sec Uptime in seconds
 */
void mqtt_handler_publish_status(wifi_mgr_state_t wifi_state, const char *ip_str,
                                  bool pump_on, uint32_t uptime_sec);

/**
 * @brief Set pump command callback
 * @param cb Callback function
 */
void mqtt_handler_set_pump_callback(mqtt_pump_cmd_cb_t cb);

/**
 * @brief Check MQTT broker connection
 * @return true if connected, false otherwise
 */
bool mqtt_handler_is_connected(void);

#endif
