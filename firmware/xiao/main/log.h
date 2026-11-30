/*
 * log.h
 *
 * Leveled logging, same call sites as the pan-tracker firmware. For now
 * it's a thin wrapper over ESP_LOGx, which already timestamps, colors,
 * and serializes output. Swap in a log task + sinks later if needed;
 * callers won't change.
 *
 * Notes:
 * - Each file sets its tag before including this header:
 *       #define LOG_TAG "cli"
 *       #include "log.h"
 * - Runtime level: esp_log_level_set() (see the "log_level" CLI command).
 * - ESP_LOGx adds the newline, so messages don't end in "\n".
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef LOG_H
#define LOG_H

#include "esp_log.h"

#ifndef LOG_TAG
#define LOG_TAG     "-"
#endif

#define LOG_E(...)  ESP_LOGE(LOG_TAG, __VA_ARGS__)
#define LOG_W(...)  ESP_LOGW(LOG_TAG, __VA_ARGS__)
#define LOG_I(...)  ESP_LOGI(LOG_TAG, __VA_ARGS__)
#define LOG_D(...)  ESP_LOGD(LOG_TAG, __VA_ARGS__)

#endif /* LOG_H */
