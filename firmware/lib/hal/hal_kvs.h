/*
 * hal_kvs.h
 *
 * Key-value store for small strings that survive power loss (settings,
 * credentials). The port picks the backing store (NVS on the ESP32) and
 * the namespace.
 *
 * Notes:
 * - Keys are at most HAL_KVS_KEY_MAX characters (an NVS limit).
 * - Values are NUL-terminated strings. get() always terminates out.
 * - Writes are durable when set() returns.
 * - Returns 0, or a negative errno: -ENOENT if the key isn't stored,
 *   -ENOSPC if out is too small or the store is full, -EINVAL, -ENOSYS,
 *   -EIO.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef HAL_KVS_H
#define HAL_KVS_H

#include <errno.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HAL_KVS_KEY_MAX     15

typedef struct hal_kvs_s hal_kvs_s;

/* Read key into out (cap bytes, including the NUL) */
static inline int32_t hal_kvs_get(hal_kvs_s *kvs, const char *key, char *out, size_t cap);

/* Store value under key, replacing any old value */
static inline int32_t hal_kvs_set(hal_kvs_s *kvs, const char *key, const char *value);

/* Remove key. Removing a key that isn't stored is not an error. */
static inline int32_t hal_kvs_erase(hal_kvs_s *kvs, const char *key);

/* Remove every key in the namespace (factory reset) */
static inline int32_t hal_kvs_erase_all(hal_kvs_s *kvs);

/* ---------------------------------------------------------------------
 * Internal: filled in by the port. Callers use the functions above.
 * --------------------------------------------------------------------- */

struct hal_kvs_s {
    int32_t (*get)(hal_kvs_s *kvs, const char *key, char *out, size_t cap);
    int32_t (*set)(hal_kvs_s *kvs, const char *key, const char *value);
    int32_t (*erase)(hal_kvs_s *kvs, const char *key);
    int32_t (*erase_all)(hal_kvs_s *kvs);
};

static inline int32_t hal_kvs_get(hal_kvs_s *kvs, const char *key, char *out, size_t cap)
{
    if (kvs == NULL || key == NULL || out == NULL || cap == 0) {
        return -EINVAL;
    }
    out[0] = '\0';
    if (kvs->get == NULL) {
        return -ENOSYS;
    }
    return kvs->get(kvs, key, out, cap);
}

static inline int32_t hal_kvs_set(hal_kvs_s *kvs, const char *key, const char *value)
{
    if (kvs == NULL || key == NULL || value == NULL) {
        return -EINVAL;
    }
    if (kvs->set == NULL) {
        return -ENOSYS;
    }
    return kvs->set(kvs, key, value);
}

static inline int32_t hal_kvs_erase(hal_kvs_s *kvs, const char *key)
{
    if (kvs == NULL || key == NULL) {
        return -EINVAL;
    }
    if (kvs->erase == NULL) {
        return -ENOSYS;
    }
    return kvs->erase(kvs, key);
}

static inline int32_t hal_kvs_erase_all(hal_kvs_s *kvs)
{
    if (kvs == NULL) {
        return -EINVAL;
    }
    if (kvs->erase_all == NULL) {
        return -ENOSYS;
    }
    return kvs->erase_all(kvs);
}

#ifdef __cplusplus
}
#endif

#endif /* HAL_KVS_H */
