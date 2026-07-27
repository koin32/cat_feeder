idf_component_register(
    SRCS "main.c"
         "wifi_manager.c"
         "captive_portal.c"
         "pump_control.c"
         "mqtt_handler.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp8266 esp_event nvs_flash tcpip_adapter esp_http_server json wpa_supplicant mqtt pthread
)
