/**
 * @file captive_portal.c
 * @brief Captive portal implementation
 *
 * HTTP server with web interface for configuration:
 * - WiFi network selection (with scanning)
 * - WiFi password input
 * - MQTT broker setup (IP, port, username, password)
 *
 * Supports captive portal detection for automatic
 * opening on different devices (Android, iOS, Windows).
 */

#include "captive_portal.h"
#include "wifi_manager.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static const char *TAG = "portal";

/** HTTP server */
static httpd_handle_t s_server = NULL;

/** HTTP response header */
static const char *HTML_HEADER =
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/html; charset=utf-8\r\n"
    "Connection: close\r\n"
    "\r\n";

/**
 * @brief Configuration page HTML
 *
 * Contains:
 * - List of available WiFi networks (scanning)
 * - WiFi password input form
 * - MQTT broker configuration form
 */
static const char *HTML_PAGE =
    "<!DOCTYPE html><html><head>"
    "<meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Cat Feeder Setup</title>"
    "<style>"
    "body{font-family:sans-serif;background:#1a1a2e;color:#eee;"
    "max-width:420px;margin:0 auto;padding:20px;}"
    "h1{text-align:center;color:#e94560;}"
    ".net{background:#16213e;padding:10px;margin:5px 0;border-radius:8px;"
    "cursor:pointer;display:flex;justify-content:space-between;}"
    ".net:hover,.net.sel{background:#0f3460;border:2px solid #e94560;}"
    ".rssi{color:#aaa;font-size:0.9em;}"
    "input[type=text],input[type=password]{width:100%%;padding:12px;margin:8px 0;"
    "border:none;border-radius:8px;font-size:16px;box-sizing:border-box;}"
    "button{width:100%%;padding:14px;background:#e94560;color:#fff;"
    "border:none;border-radius:8px;font-size:18px;cursor:pointer;margin-top:8px;}"
    "button:hover{background:#c73650;}"
    ".scan{background:#0f3460;color:#e94560;border:1px solid #e94560;"
    "padding:8px 16px;border-radius:8px;cursor:pointer;margin:10px 0;}"
    "</style></head><body>"
    "<h1>Cat Feeder</h1>"
    "<button class='scan' onclick='location.reload()'>Scan Networks</button>"
    "<p>Select WiFi:</p>"
    "<div id='nets'>";

/** WiFi and MQTT configuration form template */
static const char *HTML_FOOTER_TEMPLATE =
    "</div>"
    "<form method='POST' action='/connect'>"
    "<input type='hidden' name='ssid' id='sf' value=''>"
    "<input type='text' name='ssid_disp' id='sd' placeholder='WiFi name' readonly>"
    "<input type='password' name='psk' placeholder='WiFi password'>"
    "<hr style='border-color:#333;margin:16px 0'>"
    "<p>Home Assistant MQTT:</p>"
    "<input type='text' name='mqtt_ip' placeholder='MQTT broker IP (e.g. 192.168.1.18)'>"
    "<input type='text' name='mqtt_port' placeholder='MQTT port (default 1883)'>"
    "<input type='text' name='mqtt_user' placeholder='MQTT username (optional)'>"
    "<input type='password' name='mqtt_pass' placeholder='MQTT password (optional)'>"
    "<button type='submit'>Connect</button>"
    "</form>"
    "<script>"
    "document.querySelectorAll('.net').forEach(el=>{"
    "el.onclick=()=>{document.querySelectorAll('.net').forEach(n=>n.classList.remove('sel'));"
    "el.classList.add('sel');"
    "document.getElementById('sf').value=el.dataset.ssid;"
    "document.getElementById('sd').value=el.dataset.ssid;"
    "};});"
    "</script></body></html>";

/** "Connecting..." page (sent before restart) */
static const char *HTML_CONNECTING =
    "<!DOCTYPE html><html><head>"
    "<meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Connecting</title>"
    "<style>body{font-family:sans-serif;background:#1a1a2e;color:#eee;"
    "max-width:420px;margin:0 auto;padding:40px;text-align:center;}"
    "h1{color:#e94560;}</style></head><body>"
    "<h1>Cat Feeder</h1>"
    "<p>Connecting to WiFi...</p>"
    "<p>If connection fails, device will restart in AP mode.</p>"
    "</body></html>";

/**
 * @brief Generate HTML with found WiFi networks
 * @param buf HTML buffer
 * @param buflen Buffer size
 */
static void build_nets_json(char *buf, size_t buflen)
{
    /* Scan WiFi networks */
    wifi_mgr_scan_list_t list = {0};
    wifi_manager_scan(&list);

    /* Start HTML page */
    int off = snprintf(buf, buflen, "%s%s", HTML_HEADER, HTML_PAGE);

    /* Add found networks to HTML */
    for (int i = 0; i < list.count && off < (int)buflen - 200; i++) {
        int rssi = list.results[i].rssi;
        /* Signal indicator: # = weak, #### = strong */
        const char *sig = rssi > -50 ? "####" : rssi > -70 ? "###" : rssi > -80 ? "##" : "#";
        off += snprintf(buf + off, buflen - off,
            "<div class='net' data-ssid='%s'>"
            "<span>%s</span><span class='rssi'>%s %ddBm</span></div>",
            list.results[i].ssid, list.results[i].ssid, sig, rssi);
    }

    /* Message if no networks found */
    if (list.count == 0) {
        off += snprintf(buf + off, buflen - off,
            "<p style='text-align:center;color:#aaa'>No networks found</p>");
    }

    /* Add configuration form */
    snprintf(buf + off, buflen - off, "%s", HTML_FOOTER_TEMPLATE);
}

/**
 * @brief Parse URL-encoded parameter from string
 * @param buf Input string
 * @param key Parameter name
 * @param out Output buffer
 * @param out_len Output buffer size
 */
static void parse_param(const char *buf, const char *key, char *out, int out_len)
{
    char *p = strstr(buf, key);
    if (p) {
        p += strlen(key);
        int i = 0;
        while (*p && *p != '&' && i < out_len - 1) {
            out[i++] = (*p == '+') ? ' ' : *p;
            p++;
        }
        out[i] = '\0';
    }
}

/**
 * @brief GET / handler - main page
 *
 * Returns HTML with configuration form and WiFi network list.
 */
static esp_err_t root_handler(httpd_req_t *req)
{
    char *buf = malloc(4096);
    if (!buf) return ESP_FAIL;
    build_nets_json(buf, 4096);
    httpd_resp_send(req, buf, -1);
    free(buf);
    return ESP_OK;
}

/**
 * @brief POST /connect handler - WiFi connection
 *
 * Saves WiFi and MQTT credentials, restarts device.
 */
static esp_err_t connect_handler(httpd_req_t *req)
{
    char buf[512];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret <= 0) return ESP_FAIL;
    buf[ret] = '\0';

    char ssid[WIFI_MGR_SSID_MAX_LEN + 1] = {0};
    char psk[WIFI_MGR_PSK_MAX_LEN + 1] = {0};
    char mqtt_ip[WIFI_MGR_MQTT_IP_LEN + 1] = {0};
    char mqtt_port_str[8] = {0};
    char mqtt_user[33] = {0};
    char mqtt_pass[65] = {0};

    /* Parse parameters from POST request */
    parse_param(buf, "ssid=", ssid, WIFI_MGR_SSID_MAX_LEN + 1);
    parse_param(buf, "psk=", psk, WIFI_MGR_PSK_MAX_LEN + 1);
    parse_param(buf, "mqtt_ip=", mqtt_ip, WIFI_MGR_MQTT_IP_LEN + 1);
    parse_param(buf, "mqtt_port=", mqtt_port_str, 8);
    parse_param(buf, "mqtt_user=", mqtt_user, 33);
    parse_param(buf, "mqtt_pass=", mqtt_pass, 65);

    /* Check required SSID parameter */
    if (ssid[0] == '\0') {
        httpd_resp_send(req, "Missing SSID", -1);
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Connect request: SSID=%s MQTT=%s:%s", ssid, mqtt_ip, mqtt_port_str);

    /* Send "Connecting..." page */
    httpd_resp_send(req, HTML_CONNECTING, -1);

    vTaskDelay(pdMS_TO_TICKS(500));

    /* Save WiFi credentials */
    wifi_manager_save_credentials(ssid, psk);

    /* Save MQTT configuration (if provided) */
    if (mqtt_ip[0] != '\0') {
        uint16_t port = 1883;
        if (mqtt_port_str[0] != '\0') {
            port = (uint16_t)atoi(mqtt_port_str);
        }
        wifi_manager_save_mqtt_config(mqtt_ip, port, mqtt_user, mqtt_pass);
    }

    vTaskDelay(pdMS_TO_TICKS(500));

    /* Restart to connect to WiFi */
    esp_restart();

    return ESP_OK;
}

/**
 * @brief Redirect handler for captive portal detection
 *
 * Redirects detection requests to main page.
 * Supports:
 * - Android: /generate_204, /hotspot-detect.html
 * - iOS: /hotspot-detect.html
 * - Windows: /connecttest.txt, /ncsi.txt, /fwlink
 */
static esp_err_t redirect_handler(httpd_req_t *req)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

int captive_portal_start(void)
{
    /* HTTP server configuration */
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 8;
    config.stack_size = 8192;

    /* Start HTTP server */
    esp_err_t ret = httpd_start(&s_server, &config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "HTTP start failed: %s", esp_err_to_name(ret));
        return -1;
    }

    /* Register handlers */
    httpd_uri_t root = {
        .uri = "/", .method = HTTP_GET,
        .handler = root_handler,
    };
    httpd_register_uri_handler(s_server, &root);

    httpd_uri_t connect = {
        .uri = "/connect", .method = HTTP_POST,
        .handler = connect_handler,
    };
    httpd_register_uri_handler(s_server, &connect);

    /* Register captive portal detection handlers */
    const char *captive_urls[] = {
        "/generate_204", "/hotspot-detect.html", "/redirect",
        "/ncsi.txt", "/connecttest.txt", "/fwlink",
    };
    for (int i = 0; i < 6; i++) {
        httpd_uri_t redir = {
            .uri = captive_urls[i], .method = HTTP_GET,
            .handler = redirect_handler,
        };
        httpd_register_uri_handler(s_server, &redir);
    }

    ESP_LOGI(TAG, "Captive portal started on port %d", config.server_port);
    return 0;
}

void captive_portal_stop(void)
{
    if (s_server) {
        httpd_stop(s_server);
        s_server = NULL;
    }
}
