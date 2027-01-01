idf_component_register(
    SRCS "bringup.c"
         "../../lib/drivers/ssd1680.c"
         "../../port/esp32/esp32_gpio.c"
         "../../port/esp32/esp32_spi.c"
         "../../port/esp32/esp32_time.c"
    INCLUDE_DIRS "." "../../lib" "../../lib/hal" "../../lib/drivers" "../../port/esp32"
    REQUIRES esp_driver_gpio esp_driver_spi esp_driver_i2c esp_driver_usb_serial_jtag
             console esp_timer esp_system)
