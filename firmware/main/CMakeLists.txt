# SenseCore main component CMakeLists.txt
# Lists all source files for the main firmware component

idf_component_register(
    SRCS
        "main.c"
        "drivers/icm42688.c"
        "drivers/ws2812.c"
        "edge_impulse/ei_inference.c"
        "edge_impulse/ei_data_forwarder.c"
        "app/mode_demo.c"
        "app/mode_collect.c"
        "app/mode_stream.c"
        "ble/ble_gesture.c"
    INCLUDE_DIRS
        "."
        "drivers"
        "edge_impulse"
        "app"
        "ble"
    REQUIRES
        driver
        esp_adc
        esp_wifi
        esp_event
        esp_netif
        nvs_flash
        bt
        led_strip
        spi_flash
        esp_timer
        esp_system
        esp_rom
)
