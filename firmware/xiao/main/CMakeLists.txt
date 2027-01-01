# App sources, the portable code shared with the host tests (firmware/lib:
# drivers, CLI core, parsers), and the ESP32 side of the hal interfaces
# (firmware/port/esp32). Add a .c here when you add a task.
# cJSON comes from idf_component.yml (ESP-IDF 6 dropped the built-in json).
idf_component_register(
    SRCS "app_main.c"
         "task_init.c"
         "task_utilities.c"
         "task_cli.c"
         "cli_cmds.c"
         "task_led.c"
         "task_wifi.c"
         "task_transit.c"
         "spi_bus.c"
         "board.c"
         "settings.c"
         "factory.c"
         "crash.c"
         "mode.c"
         "task_setup.c"
         "power.c"
         "task_display.c"
         "task_shake.c"
         "charge.c"
         "cli_power.c"
         "../../lib/drivers/adxl362.c"
         "../../lib/drivers/lis2dw12.c"
         "../../lib/drivers/bq25180.c"
         "../../lib/drivers/max17048.c"
         "../../lib/drivers/tmp1075.c"
         "../../lib/drivers/headlight.c"
         "../../lib/charge_policy.c"
         "../../lib/drivers/ssd1680.c"
         "../../port/esp32/esp32_gpio.c"
         "../../port/esp32/esp32_i2c.c"
         "../../port/esp32/esp32_kvs.c"
         "../../port/esp32/esp32_pwm.c"
         "../../port/esp32/esp32_spi.c"
         "../../port/esp32/esp32_time.c"
         "../../lib/cli.c"
         "../../lib/config.c"
         "../../lib/form.c"
         "../../lib/shake.c"
         "../../lib/gzip.c"
         "../../lib/transit.c"
         "../../lib/fb.c"
         "../../lib/bus_view.c"
         "../../lib/fonts/bold16.c"
         "../../lib/fonts/bold22.c"
         "../../lib/fonts/bold30.c"
         "../../lib/fonts/digits72.c"
    INCLUDE_DIRS "." "../../lib" "../../lib/hal" "../../lib/drivers" "../../port/esp32"
    REQUIRES esp_driver_gpio
             esp_driver_i2c
             esp_driver_ledc
             esp_driver_spi
             esp_driver_usb_serial_jtag
             esp_wifi
             esp_netif
             esp_event
             esp_timer
             esp_http_client
             esp_http_server
             lwip
             esp-tls
             mbedtls
             esp_rom
             esp_app_format
             nvs_flash
             app_update
             esp_partition
             espcoredump
             bootloader_support
             efuse
)
