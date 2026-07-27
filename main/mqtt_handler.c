/**
 * @file mqtt_handler.c
 * @brief MQTT handler implementation
 *
 * Connects to MQTT broker, subscribes to command topics,
 * publishes status, integrates with Home Assistant Discovery.
 */

#include "mqtt_handler.h"
#include "mqtt_client.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "mqtt";

/** MQTT client handle */
static esp_mqtt_client_handle_t s_client;

/** Pump command callback */
static mqtt_pump_cmd_cb_t s_pump_cb;

/** MQTT broker connection flag */
static bool s_connected = false;

/** MQTT topics */
#define MQTT_CMD_PUMP       "cat_feeder/pump/set"    /**< Pump control command topic */
#define MQTT_STATE_PUMP     "cat_feeder/pump/state"  /**< Pump state publish topic */

/** Home Assistant Discovery prefix */
#define HA_DISCOVERY_PREFIX "homeassistant"

/**
 * @brief Publish Home Assistant Discovery configuration
 *
 * Automatically registers device as a switch in Home Assistant.
 * Topic: homeassistant/switch/cat_feeder_pump/config
 */
static void publish_ha_discovery(void)
{
    char payload[256];
    snprintf(payload, sizeof(payload),
        "{\"name\":\"Cat Feeder\","
         "\"command_topic\":\"%s\","
         "\"state_topic\":\"%s\","
         "\"payload_on\":\"ON\","
         "\"payload_off\":\"OFF\","
         "\"icon\":\"mdi:cat\","
         "\"unique_id\":\"cat_feeder_pump\"}",
        MQTT_CMD_PUMP, MQTT_STATE_PUMP);
    esp_mqtt_client_publish(s_client,
        HA_DISCOVERY_PREFIX "/switch/cat_feeder_pump/config",
        payload, 0, 1, 1);
    ESP_LOGI(TAG, "HA discovery published");
}

/**
 * @brief MQTT event handler
 *
 * Handles:
 * - MQTT_EVENT_CONNECTED: subscribe to topics, publish discovery
 * - MQTT_EVENT_DISCONNECTED: reset connection flag
 * - MQTT_EVENT_DATA: receive pump control commands
 */
static void mqtt_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;
    switch (event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "Connected to MQTT broker");
        s_connected = true;
        /* Subscribe to pump control command topic */
        esp_mqtt_client_subscribe(s_client, MQTT_CMD_PUMP, 1);
        /* Publish discovery for Home Assistant */
        publish_ha_discovery();
        break;
    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "Disconnected from MQTT broker");
        s_connected = false;
        break;
    case MQTT_EVENT_DATA:
        /* Check topic and invoke pump command callback */
        if (event->topic_len > 0 && event->data_len > 0 &&
            strncmp(event->topic, MQTT_CMD_PUMP, event->topic_len) == 0) {
            char data[8] = {0};
            int len = event->data_len < 7 ? event->data_len : 7;
            strncpy(data, event->data, len);
            data[len] = '\0';
            ESP_LOGI(TAG, "Pump command: %s", data);
            if (s_pump_cb) {
                s_pump_cb(strcmp(data, "ON") == 0);
            }
        }
        break;
    default:
        break;
    }
}

void mqtt_handler_init(const char *broker_ip, uint16_t broker_port,
                        const char *username, const char *password)
{
    /* Form broker URI */
    char uri[64];
    snprintf(uri, sizeof(uri), "mqtt://%s:%d", broker_ip, broker_port);

    /* MQTT client configuration */
    esp_mqtt_client_config_t mqtt_cfg = {
        .uri = uri,
        .client_id = "cat_feeder",
        .username = (username && username[0]) ? username : NULL,
        .password = (password && password[0]) ? password : NULL,
    };

    /* Initialize and start client */
    s_client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(s_client);
    ESP_LOGI(TAG, "MQTT connecting to %s user=%s", uri,
             (username && username[0]) ? username : "(none)");
}

void mqtt_handler_publish_status(wifi_mgr_state_t wifi_state, const char *ip_str,
                                  bool pump_on, uint32_t uptime_sec)
{
    if (!s_connected) return;
    /* Publish pump state (ON/OFF) */
    esp_mqtt_client_publish(s_client, MQTT_STATE_PUMP,
                            pump_on ? "ON" : "OFF", 0, 1, 1);
}

void mqtt_handler_set_pump_callback(mqtt_pump_cmd_cb_t cb) { s_pump_cb = cb; }
bool mqtt_handler_is_connected(void) { return s_connected; }
