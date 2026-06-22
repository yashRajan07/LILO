#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_std.h"
#include <cstdint>

class I2SAmplifier {
private:
    i2s_chan_handle_t tx_handle;
    
    // Standard I2S pins for ESP32-S3
    const int I2S_WS_PIN  = 5;  // Word Select / LRC
    const int I2S_SCK_PIN = 4;  // Bit Clock
    const int I2S_SD_PIN  = 6;  // Data Out

public:
    I2SAmplifier();
    ~I2SAmplifier();

    bool init();
    bool play_audio(const uint8_t* data, size_t length);
};
