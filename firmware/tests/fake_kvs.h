/*
 * fake_kvs.h
 *
 * In-memory hal_kvs_s for host tests.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef FAKE_KVS_H
#define FAKE_KVS_H

#include "hal_kvs.h"

#define FAKE_KVS_SLOTS      16
#define FAKE_KVS_VALUE_MAX  96

typedef struct {
    hal_kvs_s hal;          /* first */
    struct {
        char key[HAL_KVS_KEY_MAX + 1];
        char value[FAKE_KVS_VALUE_MAX];
        int  used;
    } slot[FAKE_KVS_SLOTS];
    int32_t fail_with;      /* nonzero: every call returns this */
    int     sets;           /* successful set() calls */
} fake_kvs_s;

void fake_kvs_init(fake_kvs_s *kvs);

#endif /* FAKE_KVS_H */
