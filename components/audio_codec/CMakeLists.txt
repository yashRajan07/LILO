idf_component_register(
    SRCS "audio_encoder.cpp" "audio_decoder.cpp"
    INCLUDE_DIRS "."
    REQUIRES audio_hal micro-opus network_transport
)