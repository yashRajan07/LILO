idf_component_register(
    SRCS "i2s_microphone.cpp" "i2s_amplifier.cpp"
    INCLUDE_DIRS "."
    REQUIRES driver esp_ringbuf
)