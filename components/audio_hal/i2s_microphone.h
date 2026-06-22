#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/ringbuf.h"
#include "driver/i2s_std.h"
#include <cstdint>

class I2SMicrophone {
private:
    i2s_chan_handle_t rx_handle;
    RingbufHandle_t ring_buffer;
    TaskHandle_t capture_task_handle;
    bool is_running;

    // Standard I2S pins for ESP32-S3 (Change these if your wiring is different)
    const int I2S_WS_PIN  = 4;  // L/R Clock
    const int I2S_SCK_PIN = 5;  // Bit Clock
    const int I2S_SD_PIN  = 6;   // Data In

    // FreeRTOS Task requirements
    static void capture_task_wrapper(void* arg);
    void capture_task();

public:
    I2SMicrophone();
    ~I2SMicrophone();

    bool init();
    void start();
    void stop();
    
    // Other classes will use this to pull audio chunks safely
    size_t read_audio(uint8_t* dest, size_t max_size, TickType_t ticks_to_wait);
};