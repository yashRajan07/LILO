#include <iostream>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "i2s_microphone.h"
#include "audio_encoder.h"
#include "network_transport.h" // Bring in the network layer
#include "i2s_amplifier.h"
#include "audio_decoder.h"

static const char* TAG = "LILO_CORE";

// 1. Create global instances of all modules
I2SMicrophone micEngine;
NetworkTransport netEngine;
AudioEncoder codecEngine(&micEngine, &netEngine); // Link mic and network into the encoder

I2SAmplifier speakerEngine;
AudioDecoder* global_decoder = nullptr; // Expose global decoder for network_transport to invoke

extern "C" {
    void app_main(void);
}

void app_main(void) {
    ESP_LOGI(TAG, "Booting Connected LILO AI Voice System...");

    // 1. Initialize Microphone Hardware
    if (!micEngine.init()) {
        ESP_LOGE(TAG, "Microphone Init Failed!");
        return;
    }

    // 2. Instantiate and initialize the physical I2SAmplifier
    if (!speakerEngine.init()) {
        ESP_LOGE(TAG, "Speaker Init Failed!");
        return;
    }

    // 3. Construct the AudioDecoder instance, passing a reference to the amplifier object
    global_decoder = new AudioDecoder(&speakerEngine);

    // 4. Call global_decoder->init() and start() to bring Core 1's processing task live
    if (!global_decoder->init()) {
        ESP_LOGE(TAG, "Opus Decoder Init Failed!");
        return;
    }
    global_decoder->start();

    // 5. Boot network transport handlers on Core 0 to complete the end-to-end loop
    ESP_LOGI(TAG, "Starting Wi-Fi...");
    if (!netEngine.init_wifi("DinkerRavi", "Dinker@07")) {
        ESP_LOGE(TAG, "Wi-Fi Authentication Failed! Check credentials.");
        return;
    }

    ESP_LOGI(TAG, "Connecting to WebSocket...");
    if (!netEngine.connect_websocket("ws://192.168.29.127:8765")) {
        ESP_LOGE(TAG, "WebSocket Handshake Failed!");
        return;
    }

    // 6. Initialize Opus Math Engine (Encoder)
    if (!codecEngine.init()) {
        ESP_LOGE(TAG, "Opus Encoder Init Failed!");
        return;
    }

    ESP_LOGI(TAG, "All systems go. Launching multi-core engines...");

    // 7. Start the background tasks
    micEngine.start();   // Core 0 starts recording
    codecEngine.start(); // Core 1 starts compressing and streaming

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(10000)); 
    }
}