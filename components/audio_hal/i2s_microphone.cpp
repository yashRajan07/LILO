#include "i2s_microphone.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

static const char* TAG = "MIC_HAL";

I2SMicrophone::I2SMicrophone() : rx_handle(nullptr), ring_buffer(nullptr), capture_task_handle(nullptr), is_running(false) {}

I2SMicrophone::~I2SMicrophone() {
    stop();
    if (rx_handle) i2s_del_channel(rx_handle);
    if (ring_buffer) vRingbufferDelete(ring_buffer);
}

bool I2SMicrophone::init() {
    ESP_LOGI(TAG, "Initializing I2S Microphone...");

    // 1. Create a huge Ring Buffer in the 8MB Octal PSRAM (64KB size)
    // We use No-Split buffers for raw audio for faster reading
    ring_buffer = xRingbufferCreate(64 * 1024, RINGBUF_TYPE_BYTEBUF);
    if (ring_buffer == nullptr) {
        ESP_LOGE(TAG, "Failed to create PSRAM ring buffer!");
        return false;
    }

    // 2. Configure the I2S Channel (Modern v5.x API)
    i2s_chan_config_t rx_chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    ESP_ERROR_CHECK(i2s_new_channel(&rx_chan_cfg, nullptr, &rx_handle));

    // 3. Set standard audio format: 16kHz, 16-bit, Mono (Perfect for AI Voice)
    i2s_std_config_t rx_std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)I2S_SCK_PIN,
            .ws   = (gpio_num_t)I2S_WS_PIN,
            .dout = I2S_GPIO_UNUSED,
            .din  = (gpio_num_t)I2S_SD_PIN,
            .invert_flags = {
                .mclk_inv = false, .bclk_inv = false, .ws_inv = false
            },
        },
    };
    
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx_handle, &rx_std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(rx_handle));

    ESP_LOGI(TAG, "I2S initialized successfully.");
    return true;
}

void I2SMicrophone::start() {
    if (is_running) return;
    is_running = true;

    // Pin the continuous capture task to Core 0 with high priority (Priority 5)
    xTaskCreatePinnedToCore(
        capture_task_wrapper, 
        "MicCaptureTask", 
        4096, 
        this, 
        5, 
        &capture_task_handle, 
        0
    );
}

void I2SMicrophone::stop() {
    is_running = false;
    if (capture_task_handle) {
        vTaskDelete(capture_task_handle);
        capture_task_handle = nullptr;
    }
}

// FreeRTOS requires a static wrapper to call a C++ member function
void I2SMicrophone::capture_task_wrapper(void* arg) {
    static_cast<I2SMicrophone*>(arg)->capture_task();
}

void I2SMicrophone::capture_task() {
    ESP_LOGI(TAG, "Capture task running on Core %d", xPortGetCoreID());
    
    size_t bytes_read;
    uint8_t dma_buffer[1024]; // Small temporary DMA buffer

    while (is_running) {
        // Read directly from the physical microphone
        if (i2s_channel_read(rx_handle, dma_buffer, sizeof(dma_buffer), &bytes_read, portMAX_DELAY) == ESP_OK) {
            
            // Push it immediately into the PSRAM Ring Buffer
            if (bytes_read > 0) {
                BaseType_t res = xRingbufferSend(ring_buffer, dma_buffer, bytes_read, pdMS_TO_TICKS(10));
                if (res != pdTRUE) {
                    ESP_LOGW(TAG, "PSRAM Buffer Overflow! Data dropped.");
                }
            }
        }
    }
    vTaskDelete(nullptr);
}

size_t I2SMicrophone::read_audio(uint8_t* dest, size_t max_size, TickType_t ticks_to_wait) {
    if (!ring_buffer) return 0;

    size_t item_size = 0;
    // Pull audio from the safe PSRAM buffer
    uint8_t* item = (uint8_t*)xRingbufferReceiveUpTo(ring_buffer, &item_size, ticks_to_wait, max_size);
    
    if (item != nullptr) {
        memcpy(dest, item, item_size);
        vRingbufferReturnItem(ring_buffer, (void*)item);
        return item_size;
    }
    return 0;
}