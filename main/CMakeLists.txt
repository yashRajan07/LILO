idf_component_register(
    SRCS "LILO_esp.cpp"
    INCLUDE_DIRS "."
    REQUIRES audio_hal audio_codec network_transport
)