set(srcs
    "app_main.cpp"
    "tim_task.cpp"
    "tim_uuid.cpp")

if(CONFIG_IEEE1451_TIM_DUMMY_MODE)
    list(APPEND srcs "sensor_backend/dummy_sensor_backend.cpp")
else()
    list(APPEND srcs
        "sensor_backend/hardware/script_sensor_backend.cpp"
        "sensor_backend/hardware/tim_i2c.cpp")
    if(CONFIG_IEEE1451_TIM_READ_NATIVE)
        list(APPEND srcs "sensor_backend/hardware/native_sensor_read.cpp")
    endif()
endif()

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "." "sensor_backend" "sensor_backend/hardware"
    PRIV_REQUIRES
        core
        thread_comm
        esp_driver_gpio
        esp_driver_i2c
        esp_event
        esp_netif
        esp_pm
        esp_timer
        nvs_flash
        uart_ota
        vfs)
