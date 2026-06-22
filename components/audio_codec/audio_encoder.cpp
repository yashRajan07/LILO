#include "audio_encoder.h"
#include "network_transport.h" // Bring in the network layer
#include "esp_log.h"

static const char* TAG = "OPUS_CORE";

// Constructor now safely stores the network pointer
AudioEncoder::AudioEncoder(I2SMicrophone* mic, NetworkTransport* network) 
    : encoder_task_handle(nullptr), is_running(false), mic_source(mic), network_transport(network), opus_enc(nullptr) {}

AudioEncoder::~AudioEncoder() { 
    stop(); 
    if (opus_enc) {
        opus_encoder_destroy(opus_enc);
    }
}

bool AudioEncoder::init() {
    ESP_LOGI(TAG, "Initializing Opus Encoder...");
    int err;
    
    opus_enc = opus_encoder_create(SAMPLE_RATE, CHANNELS, OPUS_APPLICATION_VOIP, &err);
    if (err != OPUS_OK || opus_enc == nullptr) {
        ESP_LOGE(TAG, "Failed to create Opus encoder: %s", opus_strerror(err));
        return false;
    }

    opus_encoder_ctl(opus_enc, OPUS_SET_BITRATE(24000));
    opus_encoder_ctl(opus_enc, OPUS_SET_COMPLEXITY(0)); // Fixed-point max speed
    opus_encoder_ctl(opus_enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));

    ESP_LOGI(TAG, "Opus Encoder initialized successfully.");
    return true;
}

void AudioEncoder::start() {
    if (is_running) return;
    is_running = true;

    xTaskCreatePinnedToCore(
        encoder_task_wrapper,
        "OpusTask",
        1024 * 16,
        this,
        4, 
        &encoder_task_handle,
        1
    );
}

void AudioEncoder::stop() {
    is_running = false;
    if (encoder_task_handle) {
        vTaskDelete(encoder_task_handle);
        encoder_task_handle = nullptr;
    }
}

void AudioEncoder::encoder_task_wrapper(void* arg) {
    static_cast<AudioEncoder*>(arg)->encoder_task();
}

void AudioEncoder::encoder_task() {
    ESP_LOGI(TAG, "Opus compression & streaming task running on Core %d", xPortGetCoreID());

    uint8_t pcm_buffer[PCM_BYTE_SIZE];       
    unsigned char opus_packet[MAX_COMPRESSED_SIZE]; 

    while (is_running) {
        size_t bytes_read = mic_source->read_audio(pcm_buffer, PCM_BYTE_SIZE, portMAX_DELAY);

        if (bytes_read == PCM_BYTE_SIZE) {
            opus_int16* pcm_samples = (opus_int16*)pcm_buffer;

            int compressed_length = opus_encode(
                opus_enc, 
                pcm_samples, 
                PCM_FRAME_SIZE, 
                opus_packet, 
                MAX_COMPRESSED_SIZE
            );

            if (compressed_length > 0) {
                // STREAMING LAYER: Only send if Wi-Fi and WebSocket are actually connected
                if (network_transport->is_ready()) {
                    network_transport->send_audio_packet(opus_packet, compressed_length);
                }

                static int frame_counter = 0;
                if (++frame_counter % 50 == 0) {
                    ESP_LOGI(TAG, "CRUSHED & SENT: 640 Bytes -> %d Bytes", compressed_length);
                }
            } else {
                ESP_LOGE(TAG, "Opus encoding failed: %s", opus_strerror(compressed_length));
            }
        }
    }
    vTaskDelete(nullptr);
}