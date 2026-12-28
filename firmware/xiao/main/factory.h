/*
 * factory.h
 *
 * Per-device factory data, read once at boot from the read-only "fctry"
 * NVS partition. scripts/provision.sh writes it over USB; nothing on the
 * device can change it, and a settings reset doesn't touch it.
 *
 * Notes:
 * - Keys (namespace "fctry"): board, api_key, setup_pw, cli_pw. Every key
 *   is optional; a missing one reads as "".
 * - An unprovisioned unit (no fctry image yet) still boots: factory_init()
 *   logs it and every getter returns "".
 * - See docs/FLASH.md for the layout and the provisioning steps.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef FACTORY_H
#define FACTORY_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FACTORY_PARTITION   "fctry"
#define FACTORY_NAMESPACE   "fctry"

/* Read the partition. Call once from app_main, before settings_init(). */
void factory_init(void);

/* True if the partition held a factory image */
bool factory_present(void);

/* Board the unit was provisioned as ("proto", "revA"), or "" */
const char *factory_board(void);

/* Default 511 API key; a key saved with "config set api_key" wins */
const char *factory_api_key(void);

/* Password for the setup access point, or "" */
const char *factory_setup_pw(void);

/* Password for "unlock", or "" (then only dev builds can unlock) */
const char *factory_cli_pw(void);

#ifdef __cplusplus
}
#endif

#endif /* FACTORY_H */
