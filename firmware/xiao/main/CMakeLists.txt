# App sources, plus the portable CLI core shared with the host tests
# (firmware/lib). Add a .c here when you add a task.
idf_component_register(
    SRCS "app_main.c"
         "task_init.c"
         "task_utilities.c"
         "task_cli.c"
         "cli_cmds.c"
         "task_led.c"
         "task_wifi.c"
         "../../lib/cli.c"
    INCLUDE_DIRS "." "../../lib"
    REQUIRES esp_driver_gpio
             esp_driver_usb_serial_jtag
             esp_wifi
             esp_netif
             esp_event
             esp_timer
             esp_app_format
             nvs_flash
)
