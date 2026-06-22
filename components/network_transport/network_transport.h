#pragma once

#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

class NetworkTransport {
private:
    esp_websocket_client_handle_t ws_client;
    EventGroupHandle_t wifi_event_group;
    bool is_wifi_connected;
    bool is_ws_connected;

    // Wi-Fi Connection Bits
    static const int WIFI_CONNECTED_BIT = BIT0;
    static const int WIFI_FAIL_BIT      = BIT1;

    static void wifi_event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data);
    static void websocket_event_handler(void* handler_args, esp_event_base_t base, int32_t event_id, void* event_data);

public:
    NetworkTransport();
    ~NetworkTransport();

    bool init_wifi(const char* ssid, const char* password);
    bool connect_websocket(const char* server_uri);
    
    // Send binary Opus data over the network
    int send_audio_packet(const uint8_t* data, size_t length);
    
    bool is_ready() const { return is_wifi_connected && is_ws_connected; }
};