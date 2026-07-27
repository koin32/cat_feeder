/**
 * @file wifi_manager.c
 * @brief WiFi connection management implementation
 *
 * Manages WiFi in STA and AP modes.
 * Stores WiFi and MQTT credentials in NVS (Non-Volatile Storage).
 * Scans available WiFi networks for captive portal.
 */

#include "wifi_manager.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "tcpip_adapter.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <string.h>

static const char *TAG = "wifi_mgr";

/** Event bits for event group */
#define WIFI_CONNECTED_BIT  BIT0
#define WIFI_FAIL_BIT       BIT1

/** NVS namespace for storing credentials */
#define NVS_NAMESPACE       "wifi_creds"
#define NVS_KEY_SSID        "ssid"
#define NVS_KEY_PSK         "psk"

/** Event group for WiFi event synchronization */
static EventGroupHandle_t s_wifi_event_group;

/** Current manager state */
static wifi_mgr_state_t s_state = WIFI_MGR_STATE_IDLE;

/** Current IP address (string) */
static char s_ip_str[16] = "0.0.0.0";

/** SSID of currently connected network */
static char s_ssid[WIFI_MGR_SSID_MAX_LEN + 1];

/** Connection retry counter */
static int s_retry_count = 0;

/** Maximum connection retries */
#define MAX_RETRY 3

/**
 * @brief WiFi and IP event handler
 *
 * Handles:
 * - WIFI_EVENT_STA_START: connection started
 * - WIFI_EVENT_STA_DISCONNECTED: disconnection with retries
 * - WIFI_EVENT_AP_STACONNECTED/STADISCONNECTED: AP clients
 * - IP_EVENT_STA_GOT_IP: IP address received
 */
static void event_handler(void *arg, esp_event_base_t event_base,
                          int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
        case WIFI_EVENT_STA_START:
            s_state = WIFI_MGR_STATE_CONNECTING;
            esp_wifi_connect();
            break;
        case WIFI_EVENT_STA_DISCONNECTED:
            if (s_state == WIFI_MGR_STATE_CONNECTING && s_retry_count < MAX_RETRY) {
                esp_wifi_connect();
                s_retry_count++;
                ESP_LOGI(TAG, "Retry connect (%d/%d)", s_retry_count, MAX_RETRY);
            } else {
                xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
                s_state = WIFI_MGR_STATE_FAILED;
            }
            break;
        case WIFI_EVENT_AP_STACONNECTED: {
            wifi_event_ap_staconnected_t *event = (wifi_event_ap_staconnected_t *)event_data;
            ESP_LOGI(TAG, "Station connected, MAC=" MACSTR, MAC2STR(event->mac));
            break;
        }
        case WIFI_EVENT_AP_STADISCONNECTED: {
            wifi_event_ap_stadisconnected_t *event = (wifi_event_ap_stadisconnected_t *)event_data;
            ESP_LOGI(TAG, "Station disconnected, MAC=" MACSTR, MAC2STR(event->mac));
            break;
        }
        default:
            break;
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        snprintf(s_ip_str, sizeof(s_ip_str), IPSTR, IP2STR(&event->ip_info.ip));
        ESP_LOGI(TAG, "Got IP: %s", s_ip_str);
        s_retry_count = 0;
        s_state = WIFI_MGR_STATE_CONNECTED;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

void wifi_manager_init(void)
{
    /* Create event group for synchronization */
    s_wifi_event_group = xEventGroupCreate();

    /* Initialize TCP/IP adapter */
    tcpip_adapter_init();

    /* Create event loop */
    ESP_ERROR_CHECK(esp_event_loop_init(NULL, NULL));

    /* Initialize WiFi with default config */
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    /* Register WiFi and IP event handlers */
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               &event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               &event_handler, NULL));

    ESP_LOGI(TAG, "WiFi manager initialized");
}

int wifi_manager_start_ap(void)
{
    ESP_LOGI(TAG, "Starting AP mode");

    /* Access point configuration */
    wifi_config_t wifi_config = {
        .ap = {
            .ssid = CONFIG_AP_SSID,
            .ssid_len = strlen(CONFIG_AP_SSID),
            .channel = 1,
            .authmode = WIFI_AUTH_OPEN,
            .max_connection = 4,
            .ssid_hidden = 0,
        },
    };

    /* Start in APSTA mode (AP + STA simultaneously for scanning) */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(ESP_IF_WIFI_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    s_state = WIFI_MGR_STATE_AP_MODE;
    ESP_LOGI(TAG, "AP started: %s", CONFIG_AP_SSID);
    return 0;
}

int wifi_manager_start_sta(void)
{
    /* Load saved credentials */
    wifi_mgr_credentials_t creds;
    if (!wifi_manager_load_credentials(&creds)) {
        ESP_LOGW(TAG, "No saved credentials");
        return -1;
    }

    ESP_LOGI(TAG, "Connecting to: %s", creds.ssid);
    s_state = WIFI_MGR_STATE_CONNECTING;
    s_retry_count = 0;

    /* STA config with WPA2 encryption */
    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid, creds.ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password, creds.psk, sizeof(wifi_config.sta.password) - 1);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    strncpy(s_ssid, creds.ssid, WIFI_MGR_SSID_MAX_LEN);

    /* Start in STA mode */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(ESP_IF_WIFI_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    /* Start DHCP client */
    tcpip_adapter_dhcpc_start(TCPIP_ADAPTER_IF_STA);

    /* Wait for connection or failure (15 second timeout) */
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
        WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
        pdFALSE, pdFALSE, pdMS_TO_TICKS(15000));

    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "Connected to %s", creds.ssid);
        return 0;
    }

    ESP_LOGE(TAG, "Connection failed");
    s_state = WIFI_MGR_STATE_FAILED;
    return -1;
}

void wifi_manager_disconnect(void)
{
    esp_wifi_disconnect();
    esp_wifi_stop();
}

int wifi_manager_scan(wifi_mgr_scan_list_t *list)
{
    if (!list) return -1;
    list->count = 0;

    /* Start WiFi for scanning if not running */
    if (s_state == WIFI_MGR_STATE_IDLE) {
        wifi_config_t wc = {0};
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_set_config(ESP_IF_WIFI_STA, &wc));
        ESP_ERROR_CHECK(esp_wifi_start());
        vTaskDelay(pdMS_TO_TICKS(200));
    } else if (s_state == WIFI_MGR_STATE_AP_MODE) {
        /* Switch to APSTA mode for scanning in AP mode */
        esp_wifi_set_mode(WIFI_MODE_APSTA);
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    /* Start WiFi network scan */
    wifi_scan_config_t scan_config = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
    };

    esp_err_t ret = esp_wifi_scan_start(&scan_config, true);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Scan failed: %s", esp_err_to_name(ret));
        if (s_state == WIFI_MGR_STATE_AP_MODE) {
            esp_wifi_set_mode(WIFI_MODE_AP);
        }
        return -1;
    }

    /* Get scan results */
    uint16_t ap_count = 0;
    esp_wifi_scan_get_ap_num(&ap_count);

    if (ap_count == 0) {
        ESP_LOGI(TAG, "No networks found");
        if (s_state == WIFI_MGR_STATE_AP_MODE) {
            esp_wifi_set_mode(WIFI_MODE_AP);
        }
        return 0;
    }

    /* Limit number of results */
    uint16_t to_get = ap_count > WIFI_MGR_MAX_SCAN_RESULTS
                      ? WIFI_MGR_MAX_SCAN_RESULTS : ap_count;
    wifi_ap_record_t *ap_records = malloc(sizeof(wifi_ap_record_t) * to_get);
    if (!ap_records) {
        if (s_state == WIFI_MGR_STATE_AP_MODE) {
            esp_wifi_set_mode(WIFI_MODE_AP);
        }
        return -1;
    }

    esp_wifi_scan_get_ap_records(&to_get, ap_records);

    /* Filter duplicates and empty SSIDs */
    for (int i = 0; i < to_get; i++) {
        if (strlen((char *)ap_records[i].ssid) == 0) continue;

        bool dup = false;
        for (int j = 0; j < list->count; j++) {
            if (strcmp(list->results[j].ssid, (char *)ap_records[i].ssid) == 0) {
                dup = true;
                break;
            }
        }
        if (dup) continue;

        /* Store result */
        strncpy(list->results[list->count].ssid, (char *)ap_records[i].ssid,
                WIFI_MGR_SSID_MAX_LEN);
        list->results[list->count].rssi = ap_records[i].rssi;
        list->results[list->count].channel = ap_records[i].primary;
        snprintf(list->results[list->count].bssid, sizeof(list->results[0].bssid),
                 MACSTR, MAC2STR(ap_records[i].bssid));
        list->count++;
    }

    free(ap_records);

    /* Return to AP mode after scanning */
    if (s_state == WIFI_MGR_STATE_AP_MODE) {
        esp_wifi_set_mode(WIFI_MODE_AP);
    }

    ESP_LOGI(TAG, "Scan found %d networks", list->count);
    return 0;
}

void wifi_manager_save_credentials(const char *ssid, const char *psk)
{
    nvs_handle_t handle;
    esp_err_t ret = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "NVS open failed: %s", esp_err_to_name(ret));
        return;
    }
    nvs_set_str(handle, NVS_KEY_SSID, ssid);
    nvs_set_str(handle, NVS_KEY_PSK, psk);
    nvs_commit(handle);
    nvs_close(handle);
    ESP_LOGI(TAG, "Credentials saved for: %s", ssid);
}

bool wifi_manager_load_credentials(wifi_mgr_credentials_t *creds)
{
    memset(creds, 0, sizeof(*creds));
    nvs_handle_t handle;
    esp_err_t ret = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (ret != ESP_OK) return false;

    /* Load SSID */
    size_t len = WIFI_MGR_SSID_MAX_LEN + 1;
    if (nvs_get_str(handle, NVS_KEY_SSID, creds->ssid, &len) != ESP_OK || len <= 1) {
        nvs_close(handle);
        return false;
    }

    /* Load password */
    len = WIFI_MGR_PSK_MAX_LEN + 1;
    nvs_get_str(handle, NVS_KEY_PSK, creds->psk, &len);
    nvs_close(handle);

    ESP_LOGI(TAG, "Loaded credentials for: %s", creds->ssid);
    return true;
}

void wifi_manager_clear_credentials(void)
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) == ESP_OK) {
        nvs_erase_all(handle);
        nvs_commit(handle);
        nvs_close(handle);
    }
    ESP_LOGI(TAG, "Credentials cleared");
}

/** NVS keys for MQTT configuration storage */
#define NVS_KEY_MQTT_IP   "mqtt_ip"
#define NVS_KEY_MQTT_PORT "mqtt_port"
#define NVS_KEY_MQTT_USER "mqtt_user"
#define NVS_KEY_MQTT_PASS "mqtt_pass"

void wifi_manager_save_mqtt_config(const char *broker_ip, uint16_t broker_port,
                                    const char *username, const char *password)
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return;
    nvs_set_str(handle, NVS_KEY_MQTT_IP, broker_ip);
    nvs_set_u16(handle, NVS_KEY_MQTT_PORT, broker_port);
    if (username) nvs_set_str(handle, NVS_KEY_MQTT_USER, username);
    if (password) nvs_set_str(handle, NVS_KEY_MQTT_PASS, password);
    nvs_commit(handle);
    nvs_close(handle);
    ESP_LOGI(TAG, "MQTT config saved: %s:%d user=%s", broker_ip, broker_port,
             username ? username : "(none)");
}

bool wifi_manager_load_mqtt_config(mqtt_config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return false;

    /* Load broker IP */
    size_t len = WIFI_MGR_MQTT_IP_LEN + 1;
    if (nvs_get_str(handle, NVS_KEY_MQTT_IP, cfg->broker_ip, &len) != ESP_OK || len <= 1) {
        nvs_close(handle);
        return false;
    }

    /* Load port (default 1883) */
    nvs_get_u16(handle, NVS_KEY_MQTT_PORT, &cfg->broker_port);
    if (cfg->broker_port == 0) cfg->broker_port = 1883;

    /* Load username */
    len = sizeof(cfg->username);
    nvs_get_str(handle, NVS_KEY_MQTT_USER, cfg->username, &len);

    /* Load password */
    len = sizeof(cfg->password);
    nvs_get_str(handle, NVS_KEY_MQTT_PASS, cfg->password, &len);

    nvs_close(handle);
    ESP_LOGI(TAG, "Loaded MQTT config: %s:%d user=%s", cfg->broker_ip, cfg->broker_port,
             cfg->username[0] ? cfg->username : "(none)");
    return true;
}

wifi_mgr_state_t wifi_manager_get_state(void)
{
    return s_state;
}

const char *wifi_manager_get_ip_str(void)
{
    return s_ip_str;
}

const char *wifi_manager_get_ssid(void)
{
    if (s_state == WIFI_MGR_STATE_AP_MODE) {
        return CONFIG_AP_SSID;
    }
    return s_ssid;
}

#ifndef CONFIG_AP_SSID
#define CONFIG_AP_SSID "CatFeeder-Setup"
#endif
