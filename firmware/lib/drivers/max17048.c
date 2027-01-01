/*
 * max17048.c
 *
 * See max17048.h. Register map from the MAX17048/MAX17049 datasheet.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "max17048.h"
#include "hal_time.h"

#define MODE_QUICK_START        0x4000
#define MODE_EN_SLEEP           0x2000
#define MODE_HIB_STAT           0x1000
#define CONFIG_SLEEP            0x0080
#define CONFIG_ALSC             0x0040
#define CONFIG_ALRT             0x0020
#define CONFIG_ATHD_MASK        0x001F
#define STATUS_ALERTS_SHIFT     8           /* RI..SC are bits 8 to 13 */
#define STATUS_EN_VR            0x4000
#define VRESET_DIS              0x0100
#define CMD_POR                 0x5400
#define HIBRT_ALWAYS            0xFFFF
#define HIBRT_NEVER             0x0000
#define VERSION_MASK            0xFFF0
#define VERSION_FAMILY          0x0010

int32_t max17048_read_reg(max17048_s *d, uint8_t reg, uint16_t *val)
{
    uint8_t b[2];
    int32_t err = hal_i2c_read_regs(d->bus, MAX17048_ADDR, reg, b, 2);
    if (err == 0) {
        *val = (uint16_t)((b[0] << 8) | b[1]);
    }
    return err;
}

int32_t max17048_write_reg(max17048_s *d, uint8_t reg, uint16_t val)
{
    uint8_t b[3] = { reg, (uint8_t)(val >> 8), (uint8_t)val };
    return hal_i2c_write_read(d->bus, MAX17048_ADDR, b, 3, NULL, 0);
}

static int32_t update(max17048_s *d, uint8_t reg, uint16_t mask, uint16_t val)
{
    uint16_t v;
    int32_t err = max17048_read_reg(d, reg, &v);
    if (err != 0) {
        return err;
    }
    return max17048_write_reg(d, reg, (uint16_t)((v & ~mask) | (val & mask)));
}

int32_t max17048_init(max17048_s *d, hal_i2c_s *bus)
{
    if (d == NULL || bus == NULL) {
        return -EINVAL;
    }
    d->bus = bus;
    d->soc_bits = 18;
    uint16_t v;
    int32_t err = max17048_read_version(d, &v);
    if (err != 0) {
        return err;
    }
    return ((v & VERSION_MASK) == VERSION_FAMILY) ? 0 : -ENODEV;
}

int32_t max17048_read_version(max17048_s *d, uint16_t *version)
{
    return max17048_read_reg(d, MAX17048_REG_VERSION, version);
}

int32_t max17048_read_id(max17048_s *d, uint8_t *id)
{
    uint16_t v;
    int32_t err = max17048_read_reg(d, MAX17048_REG_VRESET_ID, &v);
    if (err == 0) {
        *id = (uint8_t)v;
    }
    return err;
}

int32_t max17048_read_voltage_uv(max17048_s *d, uint32_t *uv)
{
    uint16_t raw;
    int32_t err = max17048_read_reg(d, MAX17048_REG_VCELL, &raw);
    if (err == 0) {
        *uv = ((uint32_t)raw * 625u) / 8u;          /* 78.125 uV/LSB, fits in 32 bits */
    }
    return err;
}

int32_t max17048_read_voltage_mv(max17048_s *d, uint16_t *mv)
{
    uint32_t uv;
    int32_t err = max17048_read_voltage_uv(d, &uv);
    if (err == 0) {
        *mv = (uint16_t)((uv + 500) / 1000);
    }
    return err;
}

int32_t max17048_read_soc(max17048_s *d, uint16_t *soc)
{
    uint16_t raw;
    int32_t err = max17048_read_reg(d, MAX17048_REG_SOC, &raw);
    if (err == 0) {
        uint32_t div = (d->soc_bits == 19) ? 512u : 256u;          /* LSB 1/256 or 1/512 % */
        *soc = (uint16_t)(((uint32_t)raw * 100u + div / 2u) / div);
    }
    return err;
}

int32_t max17048_read_soc_percent(max17048_s *d, uint8_t *percent)
{
    uint16_t soc;
    int32_t err = max17048_read_soc(d, &soc);
    if (err == 0) {
        uint16_t p = (uint16_t)((soc + 50) / 100);
        *percent = (uint8_t)((p > 100) ? 100 : p);
    }
    return err;
}

int32_t max17048_read_charge_rate(max17048_s *d, int32_t *rate)
{
    uint16_t raw;
    int32_t err = max17048_read_reg(d, MAX17048_REG_CRATE, &raw);
    if (err == 0) {
        *rate = ((int32_t)(int16_t)raw * 208) / 10;    /* 0.208 %/h/LSB -> 1/100 %/h */
    }
    return err;
}

int32_t max17048_quick_start(max17048_s *d)
{
    return max17048_write_reg(d, MAX17048_REG_MODE, MODE_QUICK_START);
}

int32_t max17048_reset(max17048_s *d)
{
    /* The gauge resets without acknowledging, so a NAK here is expected */
    (void)max17048_write_reg(d, MAX17048_REG_CMD, CMD_POR);
    return 0;
}

int32_t max17048_set_rcomp(max17048_s *d, uint8_t rcomp)
{
    return update(d, MAX17048_REG_CONFIG, 0xFF00, (uint16_t)(rcomp << 8));
}

int32_t max17048_get_rcomp(max17048_s *d, uint8_t *rcomp)
{
    uint16_t v;
    int32_t err = max17048_read_reg(d, MAX17048_REG_CONFIG, &v);
    if (err == 0) {
        *rcomp = (uint8_t)(v >> 8);
    }
    return err;
}

int32_t max17048_compensate_temperature(max17048_s *d, int32_t temp_mc, uint8_t rcomp0,
                                        int16_t up_x100, int16_t down_x100)
{
    /* RCOMP = RCOMP0 + (T - 20) * TempCo, with a separate slope each side
     * of 20 C. Everything in 1/100000 units to stay in integers. */
    int32_t dt_mc = temp_mc - 20000;
    int32_t slope = (dt_mc > 0) ? up_x100 : down_x100;
    int32_t delta = (dt_mc * slope) / 100000;           /* mC * x100 / 1e5 = units */
    int32_t r = (int32_t)rcomp0 + delta;
    if (r < 0) {
        r = 0;
    } else if (r > 255) {
        r = 255;
    }
    return max17048_set_rcomp(d, (uint8_t)r);
}

int32_t max17048_set_hibernate(max17048_s *d, uint16_t hib_centi, uint16_t act_uv)
{
    /* HibThr: 0.208 %/h per LSB (MSB). ActThr: 1.25 mV per LSB (LSB). */
    uint32_t hib = ((uint32_t)hib_centi * 10 + 104) / 208;
    uint32_t act = ((uint32_t)act_uv + 625) / 1250;
    if (hib > 255) {
        hib = 255;
    }
    if (act > 255) {
        act = 255;
    }
    return max17048_write_reg(d, MAX17048_REG_HIBRT, (uint16_t)((hib << 8) | act));
}

int32_t max17048_hibernate_always(max17048_s *d)
{
    return max17048_write_reg(d, MAX17048_REG_HIBRT, HIBRT_ALWAYS);
}

int32_t max17048_hibernate_never(max17048_s *d)
{
    return max17048_write_reg(d, MAX17048_REG_HIBRT, HIBRT_NEVER);
}

int32_t max17048_is_hibernating(max17048_s *d, bool *hib)
{
    uint16_t v;
    int32_t err = max17048_read_reg(d, MAX17048_REG_MODE, &v);
    if (err == 0) {
        *hib = (v & MODE_HIB_STAT) != 0;
    }
    return err;
}

int32_t max17048_sleep(max17048_s *d, bool sleep)
{
    if (sleep) {
        int32_t err = update(d, MAX17048_REG_MODE, MODE_EN_SLEEP, MODE_EN_SLEEP);
        return (err == 0) ? update(d, MAX17048_REG_CONFIG, CONFIG_SLEEP, CONFIG_SLEEP) : err;
    }
    return update(d, MAX17048_REG_CONFIG, CONFIG_SLEEP, 0);
}

int32_t max17048_set_empty_alert_percent(max17048_s *d, uint8_t percent)
{
    if (percent < 1 || percent > 32) {
        return -EINVAL;
    }
    return update(d, MAX17048_REG_CONFIG, CONFIG_ATHD_MASK, (uint16_t)((32 - percent) & CONFIG_ATHD_MASK));
}

int32_t max17048_set_voltage_alert_mv(max17048_s *d, uint16_t min_mv, uint16_t max_mv)
{
    if (min_mv > 5100 || max_mv > 5100 || min_mv > max_mv) {
        return -EINVAL;
    }
    return max17048_write_reg(d, MAX17048_REG_VALRT, (uint16_t)(((min_mv / 20) << 8) | ((max_mv + 19) / 20)));
}

int32_t max17048_set_soc_change_alert(max17048_s *d, bool enable)
{
    return update(d, MAX17048_REG_CONFIG, CONFIG_ALSC, enable ? CONFIG_ALSC : 0);
}

int32_t max17048_set_voltage_reset(max17048_s *d, uint16_t reset_mv, bool comparator_off, bool alert)
{
    if (reset_mv > 5080) {
        return -EINVAL;
    }
    /* VRESET: 40 mV per LSB in bits 15:9; Dis in bit 8; ID in 7:0 (read-only) */
    uint16_t v = (uint16_t)((((reset_mv + 20) / 40) << 9) | (comparator_off ? VRESET_DIS : 0));
    int32_t err = update(d, MAX17048_REG_VRESET_ID, 0xFF00, v);
    if (err != 0) {
        return err;
    }
    return update(d, MAX17048_REG_STATUS, STATUS_EN_VR, alert ? STATUS_EN_VR : 0);
}

int32_t max17048_read_alerts(max17048_s *d, uint8_t *causes)
{
    uint16_t v;
    int32_t err = max17048_read_reg(d, MAX17048_REG_STATUS, &v);
    if (err == 0) {
        *causes = (uint8_t)((v >> STATUS_ALERTS_SHIFT) & MAX17048_ALERT_ALL);
    }
    return err;
}

int32_t max17048_clear_alerts(max17048_s *d, uint8_t causes)
{
    int32_t err = update(d, MAX17048_REG_STATUS, (uint16_t)((causes & MAX17048_ALERT_ALL) << STATUS_ALERTS_SHIFT), 0);
    if (err != 0) {
        return err;
    }
    return update(d, MAX17048_REG_CONFIG, CONFIG_ALRT, 0);     /* releases the pin */
}

/* --- Custom model ---
 * Model access registers, only visible while unlocked */
#define REG_OCV             0x0E
#define REG_UNLOCK          0x3E
#define UNLOCK_KEY          0x4A57
#define REG_TABLE           0x40
#define REG_RCOMP_SEG       0x80    /* 0x80 to 0x9F, RCOMPSeg in every word */
#define RCOMP_SEG_END       0xA0
#define MODEL_TRIES         3

void max17048_set_soc_bits(max17048_s *d, uint8_t bits)
{
    d->soc_bits = (bits == 19) ? 19 : 18;
}

static int32_t lock(max17048_s *d, bool locked)
{
    return max17048_write_reg(d, REG_UNLOCK, locked ? 0 : UNLOCK_KEY);
}

/* One pass. Leaves the part locked whatever happens. */
static int32_t load_once(max17048_s *d, const max17048_model_s *m)
{
    uint16_t config, hibrt, ocv, soc;
    int32_t err = max17048_read_reg(d, MAX17048_REG_CONFIG, &config);
    if (err == 0) {
        err = max17048_read_reg(d, MAX17048_REG_HIBRT, &hibrt);
    }
    if (err == 0) {
        err = lock(d, false);
    }
    if (err == 0) {
        err = max17048_read_reg(d, REG_OCV, &ocv);
    }
    if (err == 0 && ocv == 0xFFFF) {
        err = -EIO;                             /* still locked: reads all ones */
    }
    /* Table (write-only: reads back 0xFF), then RCOMPSeg */
    for (uint8_t i = 0; err == 0 && i < sizeof(m->table); i += 2) {
        err = max17048_write_reg(d, (uint8_t)(REG_TABLE + i), (uint16_t)((m->table[i] << 8) | m->table[i + 1]));
    }
    for (uint8_t r = REG_RCOMP_SEG; err == 0 && r < RCOMP_SEG_END; r += 2) {
        err = max17048_write_reg(d, r, m->rcomp_seg);
    }
    if (err != 0) {
        (void)lock(d, true);
        return err;
    }

    /* Verify: from the test OCV, a correctly loaded model lands on a known
     * SOC. Hibernate off so SOC updates; locked so the algorithm runs. */
    hal_delay_ms(150);
    err = max17048_write_reg(d, REG_OCV, m->ocv_test);
    if (err == 0) {
        err = max17048_write_reg(d, MAX17048_REG_HIBRT, 0);
    }
    if (err == 0) {
        err = lock(d, true);
    }
    if (err == 0) {
        hal_delay_ms(200);                      /* 150 to 600 ms */
        err = max17048_read_reg(d, MAX17048_REG_SOC, &soc);
    }
    bool ok = (err == 0) && (soc >> 8) >= m->soc_check_a && (soc >> 8) <= m->soc_check_b;

    /* Put back CONFIG (RCOMP, alerts), the real OCV and HIBRT */
    int32_t e2 = lock(d, false);
    if (e2 == 0) {
        e2 = max17048_write_reg(d, MAX17048_REG_CONFIG, config);
    }
    if (e2 == 0) {
        e2 = max17048_write_reg(d, REG_OCV, ocv);
    }
    if (e2 == 0) {
        e2 = max17048_write_reg(d, MAX17048_REG_HIBRT, hibrt);
    }
    int32_t e3 = lock(d, true);
    hal_delay_ms(150);                          /* SOC recalculates from the real OCV */

    if (err != 0) {
        return err;
    }
    if (e2 != 0) {
        return e2;
    }
    if (e3 != 0) {
        return e3;
    }
    return ok ? 0 : -EBADMSG;
}

int32_t max17048_load_model(max17048_s *d, const max17048_model_s *m)
{
    if (d == NULL || m == NULL || (m->bits != 18 && m->bits != 19) || m->soc_check_a > m->soc_check_b) {
        return -EINVAL;
    }
    int32_t err = -EIO;
    for (int i = 0; i < MODEL_TRIES && err != 0; i++) {
        err = load_once(d, m);
    }
    if (err == 0) {
        d->soc_bits = m->bits;
    }
    return err;
}
