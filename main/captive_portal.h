/**
 * @file captive_portal.h
 * @brief Captive portal for WiFi configuration
 *
 * Web interface for configuring WiFi and MQTT.
 * Automatically opens on phones/computers
 * when connecting to the "CatFeeder-Setup" access point.
 */

#ifndef CAPTIVE_PORTAL_H
#define CAPTIVE_PORTAL_H

#include "wifi_manager.h"

/**
 * @brief Start captive portal
 *
 * Starts HTTP server with configuration form.
 * Supports redirects for captive portal detection.
 * @return 0 on success, -1 on error
 */
int captive_portal_start(void);

/**
 * @brief Stop captive portal
 */
void captive_portal_stop(void);

#endif
