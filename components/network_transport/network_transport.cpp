#include "network_transport.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include <string.h>

#include "audio_decoder.h"

extern AudioDecoder* global_decoder;

static const char* TAG = "NET_TRANSPORT";

NetworkTransport::NetworkTransport() : ws_client(nullptr), wifi_event_group(nullptr), is_wifi_connected(false), is_ws_connected(false) {}

NetworkTransport::~NetworkTransport() {
    if (ws_client) {
        esp_websocket_client_destroy(ws_client);
    }
}

// Global handlers to route C-style ESP-IDF events into our C++ class
void NetworkTransport::wifi_event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data) {
    NetworkTransport* self = static_cast<NetworkTransport*>(arg);
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        self->is_wifi_connected = false;
        ESP_LOGW(TAG, "Disconnected from Wi-Fi. Reconnecting...");
        esp_wifi_connect();
        xEventGroupClearBits(self->wifi_event_group, WIFI_CONNECTED_BIT);
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Successfully assigned IP: " IPSTR, IP2STR(&event->ip_info.ip));
        self->is_wifi_connected = true;
        xEventGroupSetBits(self->wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

void NetworkTransport::websocket_event_handler(void* handler_args, esp_event_base_t base, int32_t event_id, void* event_data) {
    NetworkTransport* self = static_cast<NetworkTransport*>(handler_args);
    esp_websocket_event_data_t* data = (esp_websocket_event_data_t*)event_data;
    
    switch (event_id) {
        case WEBSOCKET_EVENT_CONNECTED:
            ESP_LOGI(TAG, "WebSocket pipeline connected to AI Server!");
            self->is_ws_connected = true;
            break;
        case WEBSOCKET_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "WebSocket disconnected from server.");
            self->is_ws_connected = false;
            break;
        case WEBSOCKET_EVENT_DATA:
            if (data->op_code == WS_TRANSPORT_OPCODES_TEXT) {
                ESP_LOGI(TAG, "Received Text Response: %.*s", data->data_len, (char*)data->data_ptr);
            } else if (data->op_code == WS_TRANSPORT_OPCODES_BINARY || data->op_code == 0x02) {
                if (data->data_len > 0 && data->data_ptr != nullptr && global_decoder != nullptr) {
                    global_decoder->enqueue_audio((const uint8_t*)data->data_ptr, data->data_len);
                }
            }
            break;
        case WEBSOCKET_EVENT_ERROR:
            ESP_LOGE(TAG, "WebSocket error encountered.");
            break;
    }
}

bool NetworkTransport::init_wifi(const char* ssid, const char* password) {
    ESP_LOGI(TAG, "Initializing Wi-Fi Station Mode...");
    
    // Initialize NVS (Required by the Wi-Fi driver to store credentials)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    wifi_event_group = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, this, &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, this, &instance_got_ip));

    wifi_config_t wifi_config = {};
    strncpy((char*)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid));
    strncpy((char*)wifi_config.sta.password, password, sizeof(wifi_config.sta.password));
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    // Wait blocks up to 15 seconds for connection bit
    EventBits_t bits = xEventGroupWaitBits(wifi_event_group, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT, pdFALSE, pdFALSE, pdMS_TO_TICKS(15000));
    return (bits & WIFI_CONNECTED_BIT) != 0;
}

bool NetworkTransport::connect_websocket(const char* server_uri) {
    ESP_LOGI(TAG, "Connecting to WebSocket Server: %s", server_uri);
    
    esp_websocket_client_config_t ws_cfg = {};
    ws_cfg.uri = server_uri;
    
    // Xiaozhi standard sets a larger buffer size for incoming audio strings
    ws_cfg.buffer_size = 1024 * 4; 

    ws_client = esp_websocket_client_init(&ws_cfg);
    if (ws_client == nullptr) {
        ESP_LOGE(TAG, "Failed to initialize WebSocket client handle.");
        return false;
    }

    ESP_ERROR_CHECK(esp_websocket_register_events(ws_client, WEBSOCKET_EVENT_ANY, &websocket_event_handler, this));
    esp_err_t err = esp_websocket_client_start(ws_client);
    
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Could not launch WebSocket client thread.");
        return false;
    }
    
    return true;
}

int NetworkTransport::send_audio_packet(const uint8_t* data, size_t length) {
    if (!is_ws_connected || ws_client == nullptr) return -1;
    
    // Explicitly send packets as raw binary streams (WS_TRANSPORT_OPCODES_BINARY)
    return esp_websocket_client_send_bin(ws_client, (const char*)data, length, portMAX_DELAY);
}