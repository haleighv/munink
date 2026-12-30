/*
 * crash.c
 *
 * See crash.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "crash"
#include "crash.h"
#include "log.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_core_dump.h"
#include "esp_system.h"

const char *crash_reset_reason(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "power-on";
    case ESP_RST_EXT:       return "reset pin";
    case ESP_RST_SW:        return "software";
    case ESP_RST_PANIC:     return "panic";
    case ESP_RST_INT_WDT:   return "interrupt watchdog";
    case ESP_RST_TASK_WDT:  return "task watchdog";
    case ESP_RST_WDT:       return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep wake";
    case ESP_RST_BROWNOUT:  return "brownout";
    case ESP_RST_SDIO:      return "sdio";
    case ESP_RST_USB:       return "usb";
    case ESP_RST_JTAG:      return "jtag";
    case ESP_RST_EFUSE:     return "efuse error";
    case ESP_RST_PWR_GLITCH: return "power glitch";
    case ESP_RST_CPU_LOCKUP: return "cpu lockup";
    default:                return "unknown";
    }
}

bool crash_last_reset_was_crash(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_CPU_LOCKUP:
        return true;
    default:
        return false;
    }
}

void crash_log_boot(void)
{
    if (!crash_last_reset_was_crash()) {
        return;
    }
#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH
    bool dump = (esp_core_dump_image_check() == ESP_OK);
#else
    bool dump = false;
#endif
    LOG_W("last reset: %s%s", crash_reset_reason(),
          dump ? ", core dump saved (flash coredump)" : ", no core dump");
}

#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH

/* RISC-V mcause codes for synchronous exceptions */
static const char *mcause_name(uint32_t mcause)
{
    if (mcause & 0x80000000U) {
        return "interrupt";
    }
    switch (mcause) {
    case 0:  return "instruction address misaligned";
    case 1:  return "instruction access fault";
    case 2:  return "illegal instruction";
    case 3:  return "breakpoint";
    case 4:  return "load address misaligned";
    case 5:  return "load access fault";
    case 6:  return "store address misaligned";
    case 7:  return "store access fault";
    case 8:  return "ecall from user mode";
    case 11: return "ecall from machine mode";
    default: return "other";
    }
}

/* Code lives in flash (IROM) or in internal RAM (IRAM). A stack word in
 * either range may be a return address. */
static bool looks_like_code(uint32_t a)
{
    return (a >= 0x42000000U && a < 0x42800000U) ||
           (a >= 0x40800000U && a < 0x40880000U);
}

bool crash_print_summary(crash_print_fn print, void *ctx)
{
    if (esp_core_dump_image_check() != ESP_OK) {
        return false;
    }
    size_t addr = 0;
    size_t size = 0;
    (void)esp_core_dump_image_get(&addr, &size);

    static esp_core_dump_summary_t sum;     /* static: about 1.2 KB */
    if (esp_core_dump_get_summary(&sum) != ESP_OK) {
        print(ctx, "core dump at 0x%06x, %u bytes, no summary (decode it on the host)\r\n",
              (unsigned)addr, (unsigned)size);
        return true;
    }

    char reason[96] = "";
    if (esp_core_dump_get_panic_reason(reason, sizeof(reason)) != ESP_OK) {
        strcpy(reason, "(not recorded)");
    }
    const esp_core_dump_summary_extra_info_t *x = &sum.ex_info;
    const char *app = (const char *)sum.app_elf_sha256;
    const char *mine = esp_app_get_elf_sha256_str();

    print(ctx, "%-8s %s\r\n", "reason", reason);
    print(ctx, "%-8s %s\r\n", "task", sum.exc_task);
    print(ctx, "%-8s 0x%08lx\r\n", "pc", (unsigned long)sum.exc_pc);
    print(ctx, "%-8s 0x%08lx\r\n", "ra", (unsigned long)x->ra);
    print(ctx, "%-8s 0x%08lx\r\n", "sp", (unsigned long)x->sp);
    print(ctx, "%-8s 0x%08lx (%s)\r\n", "mcause", (unsigned long)x->mcause,
          mcause_name(x->mcause));
    print(ctx, "%-8s 0x%08lx\r\n", "mtval", (unsigned long)x->mtval);
    print(ctx, "%-8s %s (%s)\r\n", "app", app,
          (strncmp(app, mine, strlen(mine)) == 0) ? "this build" : "an older build");
    print(ctx, "%-8s 0x%06x, %u bytes\r\n", "dump", (unsigned)addr, (unsigned)size);

    /* Return-address candidates from the crashed task's stack. Without
     * DWARF the chip can't walk frames, but scripts/addr2line.sh turns
     * this line into a rough backtrace. */
    print(ctx, "%-8s", "stack");
    const uint32_t *w = (const uint32_t *)sum.exc_bt_info.stackdump;
    size_t n = sum.exc_bt_info.dump_size / sizeof(uint32_t);
    int shown = 0;
    for (size_t i = 0; i < n && shown < 16; i++) {
        if (looks_like_code(w[i])) {
            print(ctx, " 0x%08lx", (unsigned long)w[i]);
            shown++;
        }
    }
    print(ctx, "%s\r\n", shown ? "" : " (none found)");
    print(ctx, "decode: scripts/coredump.sh, or scripts/addr2line.sh <addresses>\r\n");
    return true;
}

#else

bool crash_print_summary(crash_print_fn print, void *ctx)
{
    (void)print;
    (void)ctx;
    return false;
}

#endif /* CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH */

/* --- Crashing on purpose --- */

const char *const crash_type_names[CRASH_COUNT] = {
    [CRASH_ABORT]   = "abort",
    [CRASH_ASSERT]  = "assert",
    [CRASH_LOAD]    = "load",
    [CRASH_STORE]   = "store",
    [CRASH_ILLEGAL] = "illegal",
    [CRASH_STACK]   = "stack",
    [CRASH_HANG]    = "hang",
    [CRASH_INTWDT]  = "intwdt",
};

/* noinline and the volatile buffer keep the compiler from turning the
 * recursion into a loop. The volatile flag hides that it never ends. */
static volatile bool s_keep_going = true;

static __attribute__((noinline)) uint32_t recurse(uint32_t depth)
{
    volatile uint8_t pad[128];
    pad[0] = (uint8_t)depth;
    return s_keep_going ? recurse(depth + 1U) + pad[0] : pad[0];
}

void crash_now(crash_type_t type)
{
    volatile uint32_t *null_ptr = NULL;     /* volatile: the access must happen */
    volatile int zero = 0;

    switch (type) {
    case CRASH_ABORT:
        abort();
        break;
    case CRASH_ASSERT:
        assert(zero == 1);
        break;
    case CRASH_LOAD:
        (void)*null_ptr;
        break;
    case CRASH_STORE:
        *null_ptr = 0xDEADBEEFU;
        break;
    case CRASH_ILLEGAL:
        __asm__ volatile("unimp");
        break;
    case CRASH_STACK:
        (void)recurse(0);
        break;
    case CRASH_HANG:
        /* Starves the idle task; the task watchdog panics after
         * CONFIG_ESP_TASK_WDT_TIMEOUT_S */
        for (;;) {
        }
    case CRASH_INTWDT:
        portDISABLE_INTERRUPTS();
        for (;;) {
        }
    default:
        break;
    }
    abort();    /* anything that didn't crash above */
}
