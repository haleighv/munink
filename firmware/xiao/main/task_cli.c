/*
 * task_cli.c
 *
 * CLI over USB-Serial/JTAG. Reads bytes from the driver and feeds them to
 * the CLI core (lib/cli.c), same parser as the pan tracker.
 *
 * Notes:
 * - Needs CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y (sdkconfig.defaults).
 * - Installs the USB-Serial/JTAG driver and points stdout at it, so logs
 *   and CLI output share one buffered, thread-safe path. Before that,
 *   output goes through the simple polled console, which drops input.
 * - CLI output goes through stdout too, so it lines up with ESP_LOGx.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "cli"
#include "task_cli.h"
#include "cli.h"
#include "cli_cmds.h"
#include "log.h"
#include "task_utilities.h"

#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"

#define CLI_RX_BUF_SIZE     256     /* driver RX ring buffer, bytes */
#define CLI_TX_BUF_SIZE     1024    /* driver TX ring buffer, bytes */

static cli_s cli;

static void cli_write(const char *s, size_t len)
{
    fwrite(s, 1, len, stdout);
    fflush(stdout);
}

static void initialize(void)
{
    usb_serial_jtag_driver_config_t cfg = {
        .rx_buffer_size = CLI_RX_BUF_SIZE,
        .tx_buffer_size = CLI_TX_BUF_SIZE,
    };
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&cfg));
    usb_serial_jtag_vfs_use_driver();

    cli_init(&cli, &cli_root, cli_cmds_start_level(), cli_write, "> ");
}

void task_cli(void *arg)
{
    (void)arg;

    initialize();
    task_sync();

    LOG_I("ready at level %s, type '?' for help", cli_level_name(cli_get_level(&cli)));
    cli_prompt(&cli);

    for (;;) {
        char buf[16];
        int n = usb_serial_jtag_read_bytes(buf, sizeof(buf), portMAX_DELAY);
        for (int i = 0; i < n; i++) {
            cli_input(&cli, buf[i]);
        }
    }
}
