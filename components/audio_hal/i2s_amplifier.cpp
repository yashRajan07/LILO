#include "i2s_amplifier.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

static const char* TAG = "I2S_AMP";

I2SAmplifier::I2SAmplifier() : tx_handle(nullptr) {}

I2SAmplifier::~I2SAmplifier() {
    if (tx_handle) {
        i2s_channel_disable(tx_handle);
        i2s_del_channel(tx_handle);
    }
}

bool I2SAmplifier::init() {
    ESP_LOGI(TAG, "Initializing I2S Amplifier...");

    // Configure the I2S Channel (Modern v5.x API)
    i2s_chan_config_t tx_chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    tx_chan_cfg.dma_desc_num = 6;
    tx_chan_cfg.dma_frame_num = 240;
    tx_chan_cfg.auto_clear = true; // Prevents noise on underflow
    ESP_ERROR_CHECK(i2s_new_channel(&tx_chan_cfg, &tx_handle, nullptr));

    // Set standard audio format: 16kHz, 16-bit, Mono
    i2s_std_config_t tx_std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)I2S_SCK_PIN,
            .ws   = (gpio_num_t)I2S_WS_PIN,
            .dout = (gpio_num_t)I2S_SD_PIN,
            .din  = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false, .bclk_inv = false, .ws_inv = false
            },
        },
    };
    tx_std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
    
    // Apply configurations
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_handle, &tx_std_cfg));
    
    // Start the TX channel
    ESP_ERROR_CHECK(i2s_channel_enable(tx_handle));

    ESP_LOGI(TAG, "I2S Amplifier initialized successfully.");
    return true;
}

bool I2SAmplifier::play_audio(const uint8_t* data, size_t length) {
    if (!tx_handle) return false;
    
    size_t bytes_written = 0;
    esp_err_t res = i2s_channel_write(tx_handle, data, length, &bytes_written, portMAX_DELAY);
    
    if (res != ESP_OK || bytes_written != length) {
        ESP_LOGW(TAG, "I2S Write incomplete or failed.");
        return false;
    }
    return true;
}
