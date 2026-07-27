/**
 * @file wifi_manager.h
 * @brief WiFi connection management
 *
 * Supports two modes:
 * - STA: connect to home WiFi network
 * - AP: access point for configuration (captive portal)
 *
 * WiFi and MQTT credentials are stored in NVS.
 */

#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <stdbool.h>
#include <stdint.h>

/** Maximum SSID length */
#define WIFI_MGR_SSID_MAX_LEN 32

/** Maximum WiFi password length */
#define WIFI_MGR_PSK_MAX_LEN  64

/** Maximum MQTT broker IP length */
#define WIFI_MGR_MQTT_IP_LEN  64

/**
 * @brief WiFi manager states
 */
typedef enum {
    WIFI_MGR_STATE_IDLE,        /**< Not initialized */
    WIFI_MGR_STATE_CONNECTING,  /**< Connecting to WiFi */
    WIFI_MGR_STATE_CONNECTED,   /**< Connected to WiFi */
    WIFI_MGR_STATE_AP_MODE,     /**< Access point mode */
    WIFI_MGR_STATE_FAILED,      /**< Connection failed */
} wifi_mgr_state_t;

/**
 * @brief WiFi credentials
 */
typedef struct {
    char ssid[WIFI_MGR_SSID_MAX_LEN + 1];  /**< WiFi network name */
    char psk[WIFI_MGR_PSK_MAX_LEN + 1];    /**< WiFi password */
} wifi_mgr_credentials_t;

/**
 * @brief MQTT broker configuration
 */
typedef struct {
    char broker_ip[WIFI_MGR_MQTT_IP_LEN + 1];  /**< Broker IP address */
    uint16_t broker_port;                         /**< Broker port */
    char username[32 + 1];                        /**< Username */
    char password[64 + 1];                        /**< Password */
} mqtt_config_t;

/**
 * @brief WiFi scan result
 */
typedef struct {
    char ssid[WIFI_MGR_SSID_MAX_LEN + 1];  /**< Network SSID */
    int8_t rssi;                             /**< Signal strength (dBm) */
    uint8_t channel;                         /**< WiFi channel */
    char bssid[18];                          /**< MAC address (XX:XX:XX:XX:XX:XX) */
} wifi_mgr_scan_result_t;

/** Maximum number of scan results */
#define WIFI_MGR_MAX_SCAN_RESULTS 20

/**
 * @brief WiFi scan results list
 */
typedef struct {
    wifi_mgr_scan_result_t results[WIFI_MGR_MAX_SCAN_RESULTS];
    uint8_t count;  /**< Number of found networks */
} wifi_mgr_scan_list_t;

/**
 * @brief Initialize WiFi manager
 *
 * Creates event group, initializes TCP/IP adapter,
 * WiFi, and registers event handlers.
 */
void wifi_manager_init(void);

/**
 * @brief Start AP mode (access point)
 * @return 0 on success
 */
int wifi_manager_start_ap(void);

/**
 * @brief Start STA mode (connect to WiFi)
 * @return 0 if connected, -1 on error
 */
int wifi_manager_start_sta(void);

/**
 * @brief Disconnect from WiFi
 */
void wifi_manager_disconnect(void);

/**
 * @brief Scan for available WiFi networks
 * @param list[out] List to store results
 * @return 0 on success, -1 on error
 */
int wifi_manager_scan(wifi_mgr_scan_list_t *list);

/**
 * @brief Save WiFi credentials to NVS
 * @param ssid WiFi network name
 * @param psk WiFi password
 */
void wifi_manager_save_credentials(const char *ssid, const char *psk);

/**
 * @brief Load WiFi credentials from NVS
 * @param creds[out] Structure to store credentials
 * @return true if loaded, false if no saved data
 */
bool wifi_manager_load_credentials(wifi_mgr_credentials_t *creds);

/**
 * @brief Clear saved WiFi credentials
 */
void wifi_manager_clear_credentials(void);

/**
 * @brief Save MQTT configuration to NVS
 * @param broker_ip MQTT broker IP address
 * @param broker_port MQTT broker port
 * @param username Username (optional)
 * @param password Password (optional)
 */
void wifi_manager_save_mqtt_config(const char *broker_ip, uint16_t broker_port,
                                    const char *username, const char *password);

/**
 * @brief Load MQTT configuration from NVS
 * @param cfg[out] Structure to store configuration
 * @return true if loaded, false if no saved data
 */
bool wifi_manager_load_mqtt_config(mqtt_config_t *cfg);

/**
 * @brief Get current WiFi state
 * @return Current state (wifi_mgr_state_t)
 */
wifi_mgr_state_t wifi_manager_get_state(void);

/**
 * @brief Get device IP address
 * @return IP address string (e.g. "192.168.1.100")
 */
const char *wifi_manager_get_ip_str(void);

/**
 * @brief Get current WiFi network name
 * @return SSID or AP name
 */
const char *wifi_manager_get_ssid(void);

#endif
