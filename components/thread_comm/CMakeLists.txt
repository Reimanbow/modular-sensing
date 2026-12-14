idf_component_register(
    SRCS
        "src/adapter/comm.cpp"
        "src/adapter/net_comm.cpp"
        "src/platform/esp_openthread.cpp"
        "src/protocol/channel.cpp"
        "src/protocol/destination_registry.cpp"
        "src/protocol/discovery.cpp"
        "src/transport/udp.cpp"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "src"
    REQUIRES core openthread
    PRIV_REQUIRES esp_netif)
