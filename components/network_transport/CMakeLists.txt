idf_component_register(
    SRCS "network_transport.cpp"
    INCLUDE_DIRS "."
    REQUIRES esp_wifi esp_event esp_eth esp_websocket_client nvs_flash audio_codec
)