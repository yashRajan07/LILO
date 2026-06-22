#include "audio_decoder.h"
#include "esp_log.h"

static const char* TAG = "OPUS_DEC";

AudioDecoder::AudioDecoder(I2SAmplifier* amp) : decoder_task_handle(nullptr), is_running(false), speaker_out(amp), opus_dec(nullptr) {
    // Allocate a 16KB ring buffer inside internal or external PSRAM.
    // RINGBUF_TYPE_NOSPLIT prevents network frames from fragmenting mid-transit.
    rx_ring_buffer = xRingbufferCreateNoSplit(1024 * 16, 1);
}

AudioDecoder::~AudioDecoder() {
    stop();
    if (opus_dec) opus_decoder_destroy(opus_dec);
    if (rx_ring_buffer) vRingbufferDelete(rx_ring_buffer);
}

bool AudioDecoder::init() {
    ESP_LOGI(TAG, "Initializing Opus Decoder Engine...");
    int err;
    
    opus_dec = opus_decoder_create(SAMPLE_RATE, CHANNELS, &err);
    if (err != OPUS_OK || opus_dec == nullptr) {
        ESP_LOGE(TAG, "Failed to instantiate Opus decoder configuration: %s", opus_strerror(err));
        return false;
    }

    ESP_LOGI(TAG, "Opus Decoder successfully initialized.");
    return true;
}

void AudioDecoder::enqueue_audio(const uint8_t* data, size_t length) {
    if (rx_ring_buffer) {
        // Core 0 executes this to transfer binary records down the pipeline
        xRingbufferSend(rx_ring_buffer, data, length, pdMS_TO_TICKS(10));
    }
}

void AudioDecoder::start() {
    if (is_running) return;
    is_running = true;

    // Asymmetric Core Assignment: Force computation onto Core 1
    xTaskCreatePinnedToCore(
        decoder_task_wrapper,
        "OpusDecTask",
        1024 * 16,
        this,
        4, // Matches encoder processing weight
        &decoder_task_handle,
        1  // Explicitly pinned to Core 1
    );
}

void AudioDecoder::stop() {
    is_running = false;
    if (decoder_task_handle) {
        vTaskDelete(decoder_task_handle);
        decoder_task_handle = nullptr;
    }
}

void AudioDecoder::decoder_task_wrapper(void* arg) {
    static_cast<AudioDecoder*>(arg)->decoder_task();
}

void AudioDecoder::decoder_task() {
    ESP_LOGI(TAG, "Opus Decompression worker online. Operating on Core %d", xPortGetCoreID());

    // Local buffer array to accumulate uncompressed 16-bit PCM arrays
    opus_int16 pcm_output[MAX_FRAME_SIZE]; 

    while (is_running) {
        size_t packet_size;
        
        // Block until a frame crosses the core boundary via the RingBuffer
        uint8_t* compressed_packet = (uint8_t*)xRingbufferReceive(rx_ring_buffer, &packet_size, portMAX_DELAY);

        if (compressed_packet != nullptr) {
            // Perform decompression math on Core 1
            int decoded_samples = opus_decode(
                opus_dec, 
                compressed_packet, 
                packet_size, 
                pcm_output, 
                MAX_FRAME_SIZE, 
                0
            );

            if (decoded_samples > 0) {
                size_t decoded_bytes = decoded_samples * sizeof(opus_int16);
                // Pipeline out: Push raw digital samples out to physical hardware
                speaker_out->play_audio((uint8_t*)pcm_output, decoded_bytes);
            } else {
                ESP_LOGW(TAG, "Codec pipeline decoding error anomaly: %s", opus_strerror(decoded_samples));
            }

            // Return memory allocation back to the pipeline queue
            vRingbufferReturnItem(rx_ring_buffer, (void*)compressed_packet);
        }
    }
    vTaskDelete(nullptr);
}