/*
 * cli_cmds.h
 *
 * Board command tables for the CLI, grouped by module ("sys", "flash")
 * with a level on every row. The parser itself is portable, in lib/cli.c.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef CLI_CMDS_H
#define CLI_CMDS_H

#include <stddef.h>
#include "cli.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The root table ("?" lists it) */
extern const cli_table_s cli_root;

/* Level the console starts at: dev on dev builds, user on release builds
 * (CONFIG_MUNINK_RELEASE) or once secure boot is on */
cli_level_t cli_cmds_start_level(void);

#ifdef __cplusplus
}
#endif

#endif /* CLI_CMDS_H */
