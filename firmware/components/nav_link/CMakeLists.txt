idf_component_register(
    SRCS "nav_link_logic.c" "nav_link.c"
    INCLUDE_DIRS "include"
    REQUIRES nav_safety
    PRIV_REQUIRES esp_http_client esp-tls esp_wifi esp_event esp_netif esp_timer mbedtls
)
