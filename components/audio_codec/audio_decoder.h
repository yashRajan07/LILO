#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/ringbuf.h"
#include "i2s_amplifier.h"
#include <opus.h>

class AudioDecoder {
private:
    TaskHandle_t decoder_task_handle;
    bool is_running;
    I2SAmplifier* speaker_out;
    
    // The Opus Decompression Engine
    OpusDecoder* opus_dec;
    
    // The Inter-Core Waiting Room for incoming network packets
    RingbufHandle_t rx_ring_buffer;

    const int SAMPLE_RATE = 16000;
    const int CHANNELS = 1;
    const int MAX_FRAME_SIZE = 960; // 60ms maximum frame window at 16kHz

    static void decoder_task_wrapper(void* arg);
    void decoder_task();

public:
    AudioDecoder(I2SAmplifier* amp);
    ~AudioDecoder();

    bool init();
    void start();
    void stop();
    
    // Invoked by the Core 0 Network thread to drop raw binary payloads across the boundary
    void enqueue_audio(const uint8_t* data, size_t length);
};