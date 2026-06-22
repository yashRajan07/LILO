#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "i2s_microphone.h"
#include <opus.h> 

// Forward declaration so the compiler knows NetworkTransport exists 
// without creating a circular include dependency
class NetworkTransport;

class AudioEncoder {
private:
    TaskHandle_t encoder_task_handle;
    bool is_running;
    I2SMicrophone* mic_source;
    NetworkTransport* network_transport; // Pointer to our network engine

    // The Opus Compression Engine
    OpusEncoder* opus_enc;

    // AI Voice Standard Configurations
    const int SAMPLE_RATE = 16000; // 16 kHz
    const int CHANNELS = 1;        // Mono
    
    // Opus requires strict chunks. 20ms is the gold standard for real-time voice.
    // 16000 Hz * 20ms = 320 samples. (16-bit audio = 2 bytes per sample -> 640 bytes)
    const int PCM_FRAME_SIZE = 320;      // Number of samples
    const int PCM_BYTE_SIZE = 640;       // Number of bytes to read from RingBuffer
    const int MAX_COMPRESSED_SIZE = 128; // Max size we expect Opus to shrink it to

    static void encoder_task_wrapper(void* arg);
    void encoder_task();

public:
    // Updated constructor to accept both the microphone source and the network destination
    AudioEncoder(I2SMicrophone* mic, NetworkTransport* network);
    ~AudioEncoder();

    bool init();
    void start();
    void stop();
};