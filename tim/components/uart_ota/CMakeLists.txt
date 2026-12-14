set(srcs)
if(CONFIG_UART_OTA_ENABLE)
    list(APPEND srcs "uart_ota.c")
endif()

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "include"
    PRIV_REQUIRES
        esp_driver_uart
        esp_pm
        esp_hw_support
        app_update
        esp_app_format
        esp_partition
        mbedtls
)
