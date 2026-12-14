set(srcs
    "app_main.cpp"
    "ncap_task.cpp"
    "poll/ncap_poll.cpp"
    "poll/ncap_decode.cpp"
    "events/ncap_events.cpp")

if(CONFIG_IEEE1451_NCAP_DISPLAY)
    list(APPEND srcs "display/ncap_display.cpp")
endif()

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "." "poll" "events" "display"
    PRIV_REQUIRES
        core
        thread_comm
        esp_driver_gpio
        esp_event
        esp_netif
        esp_timer
        nvs_flash
        vfs)
