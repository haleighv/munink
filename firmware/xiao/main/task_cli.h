/*
 * task_cli.h
 *
 * CLI task over the USB-Serial/JTAG port (the XIAO's USB-C), the same
 * port idf.py monitor opens.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef TASK_CLI_H
#define TASK_CLI_H

#ifdef __cplusplus
extern "C" {
#endif

void task_cli(void *arg);

#ifdef __cplusplus
}
#endif

#endif /* TASK_CLI_H */
