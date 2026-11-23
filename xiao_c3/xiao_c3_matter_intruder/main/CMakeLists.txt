idf_component_register(SRCS "main.c" "wifi_sta.c" "csi_sensor.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES esp_wifi esp_netif esp_event esp_timer nvs_flash lwip esp_driver_gpio)
