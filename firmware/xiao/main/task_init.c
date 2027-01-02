/*
 * task_init.c
 *
 * Task tables, one per boot mode (mode.h), and init. Add a task by adding
 * a row to the table(s) it belongs in.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "init"
#include "task_init.h"
#include "log.h"
#include "mode.h"
#include "task_button.h"
#include "log_sink.h"
#include "task_cli.h"
#include "charge.h"
#include "task_led.h"
#include "task_display.h"
#include "task_setup.h"
#include "task_shake.h"
#include "task_transit.h"
#include "task_wifi.h"
#include "task_utilities.h"

/* Stack sizes in bytes. sync: true if the task calls task_sync(). */

/* MODE_NORMAL: fetch and show arrivals */
static const task_descriptor_s normal_tasks[] = {
    {task_cli,            "cli",          1024*4, NULL, TASK_PRIORITY_LOW,    NULL, true },
    {task_logs,           "log",          1024*3, NULL, TASK_PRIORITY_LOW,    NULL, true },
    {task_led,            "led",          1024*2, NULL, TASK_PRIORITY_LOW,    NULL, true },
    {task_wifi,           "wifi",         1024*4, NULL, TASK_PRIORITY_NORMAL, NULL, true },
    {task_display,        "display",      1024*4, NULL, TASK_PRIORITY_NORMAL, NULL, true },
    {task_transit,        "transit",      1024*20, NULL, TASK_PRIORITY_NORMAL, NULL, true },   /* tinfl + TLS */
    {task_shake,          "shake",        1024*3, NULL, TASK_PRIORITY_LOW,    NULL, true },
#if CONFIG_MUNINK_REVA
    {task_charge,         "charge",       1024*3, NULL, TASK_PRIORITY_LOW,    NULL, true },
    {task_button,         "button",       1024*3, NULL, TASK_PRIORITY_NORMAL, NULL, true },
#endif
};

/* MODE_SETUP: access point and setup page instead of Wi-Fi + transit */
static const task_descriptor_s setup_tasks[] = {
    {task_cli,            "cli",          1024*4, NULL, TASK_PRIORITY_LOW,    NULL, true },
    {task_logs,           "log",          1024*3, NULL, TASK_PRIORITY_LOW,    NULL, true },
    {task_led,            "led",          1024*2, NULL, TASK_PRIORITY_LOW,    NULL, true },
    {task_display,        "display",      1024*4, NULL, TASK_PRIORITY_NORMAL, NULL, true },
    {task_setup,          "setup",        1024*6, NULL, TASK_PRIORITY_NORMAL, NULL, true },
#if CONFIG_MUNINK_REVA
    {task_charge,         "charge",       1024*3, NULL, TASK_PRIORITY_LOW,    NULL, true },
    {task_button,         "button",       1024*3, NULL, TASK_PRIORITY_NORMAL, NULL, true },
#endif
};

/* Returns how many created tasks will call task_sync() */
static uint8_t init_tasks(void)
{
    uint8_t num_sync = 0;
    const task_descriptor_s *task_list = normal_tasks;
    size_t num_tasks = sizeof(normal_tasks) / sizeof(normal_tasks[0]);
    if (mode_get() == MODE_SETUP) {
        task_list = setup_tasks;
        num_tasks = sizeof(setup_tasks) / sizeof(setup_tasks[0]);
    }
    LOG_I("%s mode", mode_name(mode_get()));

    /* Sync point before tasks, so the first one to finish can check in */
    task_sync_init();

    for (size_t i = 0; i < num_tasks; i++) {
        LOG_I("Initializing task %s", task_list[i].task_name);
        if (pdPASS != xTaskCreate(task_list[i].pfunc, task_list[i].task_name,
                                  task_list[i].stack_size / sizeof(StackType_t),
                                  task_list[i].param, task_list[i].priority, task_list[i].handle)) {
            LOG_E("%s creation failed", task_list[i].task_name);
        } else if (task_list[i].sync) {
            num_sync++;     /* only count tasks that exist, or unblock waits forever */
        }
    }
    return num_sync;
}

void task_init_run(void)
{
    uint8_t num_sync = init_tasks();    /* create the table's tasks */
    task_sync_unblock(num_sync);        /* wait for their init, then release */
}
