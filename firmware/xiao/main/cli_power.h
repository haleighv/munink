/*
 * cli_power.h
 *
 * Rev A CLI commands for the power and sensor parts: charger, gauge,
 * temperature. Rows for them are in cli_cmds.c's root table.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef CLI_POWER_H
#define CLI_POWER_H

#include "cli.h"

#ifdef __cplusplus
extern "C" {
#endif

cli_status_t cmd_charger(cli_s *cli, int argc, char **argv);
cli_status_t cmd_gauge(cli_s *cli, int argc, char **argv);
cli_status_t cmd_temperature(cli_s *cli, int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif /* CLI_POWER_H */
