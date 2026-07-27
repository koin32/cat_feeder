/**
 * @file main.c
 * @brief Entry point for the Cat Feeder application
 *
 * Controls a pump for dispensing cat food via MQTT.
 * On first boot, creates a WiFi AP "CatFeeder-Setup" with a captive portal
 * for configuring WiFi and MQTT settings. After setup, switches to STA mode.
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "driver/gpio.h"

#include "wifi_manager.h"
#include "captive_portal.h"
#include "pump_control.h"
#include "mqtt_handler.h"

static const char *TAG = "main";

/** Built-in LED GPIO (D4 on NodeMCU) */
#define LED_GPIO 2

/** Flag: MQTT commands control the pump manually */
static bool mqtt_manual_control = false;

/** Current pump state (on/off) */
static bool mqtt_pump_state = true;

/**
 * @brief Callback for MQTT pump control commands
 * @param on true - turn pump on, false - turn pump off
 */
static void mqtt_pump_callback(bool on)
{
    ESP_LOGI(TAG, "MQTT pump command: %s", on ? "ON" : "OFF");
    mqtt_manual_control = true;
    mqtt_pump_state = on;
    pump_set_state(on);
    gpio_set_level(LED_GPIO, on ? 1 : 0);
}

/**
 * @brief Setup mode (AP + captive portal)
 *
 * Starts a WiFi access point and web interface for
 * configuring WiFi and MQTT broker settings.
 * Runs indefinitely until device restarts after saving settings.
 */
static void setup_mode(void)
{
    ESP_LOGI(TAG, "Starting AP setup mode");
    wifi_manager_start_ap();
    captive_portal_start();
    while (1) { vTaskDelay(pdMS_TO_TICKS(1000)); }
}

/**
 * @brief Normal operation mode (STA)
 *
 * Connects to saved WiFi network, initializes MQTT.
 * Falls back to setup mode if connection fails.
 */
static void connected_mode(void)
{
    ESP_LOGI(TAG, "Connecting to saved WiFi...");
    if (wifi_manager_start_sta() != 0) {
        ESP_LOGW(TAG, "Connection failed, entering AP setup");
        setup_mode();
        return;
    }
    ESP_LOGI(TAG, "Connected! IP: %s", wifi_manager_get_ip_str());

    mqtt_config_t mqtt_cfg;
    if (wifi_manager_load_mqtt_config(&mqtt_cfg)) {
        mqtt_handler_init(mqtt_cfg.broker_ip, mqtt_cfg.broker_port,
                          mqtt_cfg.username, mqtt_cfg.password);
        mqtt_handler_set_pump_callback(mqtt_pump_callback);
    } else {
        ESP_LOGW(TAG, "No MQTT config found");
    }
}

/**
 * @brief Application entry point
 *
 * Initializes NVS, GPIO, WiFi, and MQTT.
 * Main loop: publishes status every 10 seconds,
 * pump runs continuously unless MQTT commands override.
 */
void app_main(void)
{
    ESP_LOGI(TAG, "=== Cat Feeder Starting ===");

    /* Initialize NVS (stores WiFi and MQTT settings) */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    /* Configure GPIO for status LED */
    gpio_config_t io = {.pin_bit_mask = (1ULL << LED_GPIO), .mode = GPIO_MODE_OUTPUT}; gpio_config(&io);
    gpio_set_level(LED_GPIO, 1);

    /* Initialize pump (GPIO12) */
    pump_init();

    /* Initialize WiFi manager */
    wifi_manager_init();

    /* Check if saved WiFi credentials exist */
    wifi_mgr_credentials_t creds;
    if (wifi_manager_load_credentials(&creds)) {
        connected_mode();
    } else {
        setup_mode();
    }

    /* Main loop: publish MQTT status every 10 seconds */
    uint32_t last_mqtt = 0;
    while (1) {
        uint32_t now = xTaskGetTickCount() * portTICK_PERIOD_MS / 1000;

        /* If no MQTT commands, pump runs continuously */
        if (!mqtt_manual_control) {
            pump_set_state(true);
            gpio_set_level(LED_GPIO, 1);
        }

        /* Publish status every 10 seconds */
        if ((xTaskGetTickCount() * portTICK_PERIOD_MS - last_mqtt) >= 10000) {
            mqtt_handler_publish_status(wifi_manager_get_state(),
                                        wifi_manager_get_ip_str(),
                                        pump_get_state(), now);
            last_mqtt = xTaskGetTickCount() * portTICK_PERIOD_MS;
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
