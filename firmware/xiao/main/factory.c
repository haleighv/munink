/*
 * factory.c
 *
 * Reads the "factory" partition into RAM at boot. See factory.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "factory"
#include "factory.h"
#include "config.h"
#include "log.h"

#include <string.h>

#include "nvs.h"
#include "nvs_flash.h"

#define BOARD_MAX   16
#define PW_MAX      64

static bool present;
static char board[BOARD_MAX + 1];
static char api_key[CONFIG_API_KEY_MAX + 1];
static char setup_pw[PW_MAX + 1];
static char cli_pw[PW_MAX + 1];

/* Missing keys stay "" */
static void read_str(nvs_handle_t h, const char *key, char *out, size_t cap)
{
    size_t len = cap;
    if (nvs_get_str(h, key, out, &len) != ESP_OK) {
        out[0] = '\0';
    }
}

void factory_init(void)
{
    esp_err_t err = nvs_flash_init_partition(FACTORY_PARTITION);
    if (err != ESP_OK) {
        LOG_W("no factory data (%s), run scripts/provision.sh", esp_err_to_name(err));
        return;
    }

    nvs_handle_t h;
    err = nvs_open_from_partition(FACTORY_PARTITION, FACTORY_NAMESPACE, NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        err = nvs_open_from_partition(FACTORY_PARTITION, FACTORY_NAMESPACE_OLD, NVS_READONLY, &h);
    }
    if (err != ESP_OK) {
        LOG_W("factory partition empty (%s), run scripts/provision.sh", esp_err_to_name(err));
        return;
    }

    read_str(h, "board", board, sizeof(board));
    read_str(h, "api_key", api_key, sizeof(api_key));
    read_str(h, "setup_pw", setup_pw, sizeof(setup_pw));
    read_str(h, "cli_pw", cli_pw, sizeof(cli_pw));
    nvs_close(h);

    present = true;
    LOG_I("board %s, api key %s", (board[0] != '\0') ? board : "(not set)",
          (api_key[0] != '\0') ? "set" : "not set");
}

bool factory_present(void)
{
    return present;
}

const char *factory_board(void)
{
    return board;
}

const char *factory_api_key(void)
{
    return api_key;
}

const char *factory_setup_pw(void)
{
    return setup_pw;
}

const char *factory_cli_pw(void)
{
    return cli_pw;
}
