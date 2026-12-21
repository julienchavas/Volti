set(MAIN_REQUIRES
    arduino-audio-tools
    ESP32-A2DP
    codec-sbc
    codec-helix
    bt
    nvs_flash
    esp_adc
    esp_timer
    driver
)

if(IDF_VERSION_MAJOR GREATER_EQUAL 6 OR (IDF_VERSION_MAJOR EQUAL 5 AND IDF_VERSION_MINOR GREATER_EQUAL 2))
    list(APPEND MAIN_REQUIRES esp_driver_i2c esp_driver_gpio esp_driver_rmt esp_driver_uart)
endif()

idf_component_register(
    SRCS
        "main.cpp"
        "audio/audio_pipeline.cpp"
        "audio/es8388_driver.cpp"
        "params/dsp_params.cpp"
        "control/serial_cli.cpp"
        "control/ble_gatt.cpp"
        "control/adc1_shared.cpp"
        "control/pot_controller.cpp"
        "control/power_controller.cpp"
        "led/led_controller.cpp"
        "led/dmx_controller.cpp"
    INCLUDE_DIRS "."
    REQUIRES ${MAIN_REQUIRES}
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    ESP32_CMAKE=1
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -O2
    -Wno-format
    -Wno-overloaded-virtual
    -Wno-unused-function
    -Wno-sign-compare
    -Wno-strict-aliasing
)
