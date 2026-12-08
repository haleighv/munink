/*
 * fake_kvs.c
 *
 * In-memory hal_kvs_s for host tests, see fake_kvs.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "fake_kvs.h"

#include <stdio.h>
#include <string.h>

static int find(fake_kvs_s *k, const char *key)
{
    for (int i = 0; i < FAKE_KVS_SLOTS; i++) {
        if (k->slot[i].used && strcmp(k->slot[i].key, key) == 0) {
            return i;
        }
    }
    return -1;
}

static int32_t get(hal_kvs_s *hal, const char *key, char *out, size_t cap)
{
    fake_kvs_s *k = (fake_kvs_s *)hal;
    if (k->fail_with != 0) {
        return k->fail_with;
    }
    int i = find(k, key);
    if (i < 0) {
        return -ENOENT;
    }
    if (strlen(k->slot[i].value) + 1 > cap) {
        return -ENOSPC;
    }
    strcpy(out, k->slot[i].value);
    return 0;
}

static int32_t set(hal_kvs_s *hal, const char *key, const char *value)
{
    fake_kvs_s *k = (fake_kvs_s *)hal;
    if (k->fail_with != 0) {
        return k->fail_with;
    }
    if (strlen(key) > HAL_KVS_KEY_MAX || strlen(value) >= FAKE_KVS_VALUE_MAX) {
        return -EINVAL;
    }
    int i = find(k, key);
    for (int j = 0; i < 0 && j < FAKE_KVS_SLOTS; j++) {
        if (!k->slot[j].used) {
            i = j;
        }
    }
    if (i < 0) {
        return -ENOSPC;
    }
    k->slot[i].used = 1;
    snprintf(k->slot[i].key, sizeof(k->slot[i].key), "%s", key);
    snprintf(k->slot[i].value, sizeof(k->slot[i].value), "%s", value);
    k->sets++;
    return 0;
}

static int32_t erase(hal_kvs_s *hal, const char *key)
{
    fake_kvs_s *k = (fake_kvs_s *)hal;
    if (k->fail_with != 0) {
        return k->fail_with;
    }
    int i = find(k, key);
    if (i >= 0) {
        k->slot[i].used = 0;
    }
    return 0;
}

static int32_t erase_all(hal_kvs_s *hal)
{
    fake_kvs_s *k = (fake_kvs_s *)hal;
    for (int i = 0; i < FAKE_KVS_SLOTS; i++) {
        k->slot[i].used = 0;
    }
    return 0;
}

void fake_kvs_init(fake_kvs_s *kvs)
{
    memset(kvs, 0, sizeof(*kvs));
    kvs->hal.get       = get;
    kvs->hal.set       = set;
    kvs->hal.erase     = erase;
    kvs->hal.erase_all = erase_all;
}
