idf_component_register(
    SRCS
        "src/args/argument.cpp"
        "src/util/codec.cpp"
        "src/transducer_services/ncap/ncap_services.cpp"
        "src/transducer_services/tim/cmd_dispatcher.cpp"
        "src/transducer_services/tim/cmd_handlers_data_system.cpp"
        "src/transducer_services/tim/cmd_handlers_discovery.cpp"
        "src/transducer_services/tim/cmd_handlers_status.cpp"
        "src/transducer_services/tim/cmd_handlers_teds.cpp"
        "src/transducer_services/tim/eeprom_teds_store.cpp"
        "src/transducer_services/tim/euasteds.c"
        "src/transducer_services/tim/i2c_script.c"
        "src/transducer_services/tim/status_register.cpp"
        "src/transducer_services/tim/tim_services.cpp"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS
        "include/transducer_services/tim"
        "include/transducer_services/ncap")

# Pass Kconfig values to the library as compile definitions, so that the
# library sources stay free of ESP-IDF headers (sdkconfig.h).
# PUBLIC: users of the headers must see the same array sizes.
target_compile_definitions(${COMPONENT_LIB} PUBLIC
    IEEE1451_MAX_TRANSDUCER_CHANNELS=${CONFIG_IEEE1451_MAX_TRANSDUCER_CHANNELS}
    IEEE1451_MAX_COMM_MODULES=${CONFIG_IEEE1451_MAX_COMM_MODULES}
    IEEE1451_MAX_DESTINATIONS=${CONFIG_IEEE1451_MAX_DESTINATIONS}
    IEEE1451_MAX_ARGS=${CONFIG_IEEE1451_MAX_ARGS}
    IEEE1451_MAX_TEDS_SIZE=${CONFIG_IEEE1451_MAX_TEDS_SIZE}
    IEEE1451_MAX_PAYLOAD_SIZE=${CONFIG_IEEE1451_MAX_PAYLOAD_SIZE})
