/*
 * max17048.h
 *
 * Driver for the Analog Devices (Maxim) MAX17048 1-cell fuel gauge
 * (ModelGauge) over I2C. Portable: talks only through hal_i2c_s.
 *
 * Usage:
 *     static max17048_s gauge;
 *     max17048_init(&gauge, i2c);
 *     uint16_t mv; uint16_t soc;
 *     max17048_read_voltage_mv(&gauge, &mv);
 *     max17048_read_soc(&gauge, &soc);          // hundredths of a percent
 *
 * Notes:
 * - Registers are 16 bits, MSB first, at even addresses.
 * - VCELL: 78.125 uV per LSB. SOC: 1/256 % per LSB. CRATE: 0.208 %/hour
 *   per LSB, signed.
 * - The ALRT pin (open drain, active low) is driven by: SOC below the
 *   empty threshold, VCELL outside the voltage window, a voltage reset,
 *   a 1 % SOC change (if enabled), and reset. Read the causes with
 *   max17048_read_alerts(), then clear them with max17048_clear_alerts().
 * - RCOMP tracks temperature for accuracy: call
 *   max17048_compensate_temperature() every few minutes with the board
 *   temperature, using the defaults for the stock model or your own.
 * - Returns 0 or a negative errno. -ENODEV: VERSION wasn't 0x001x.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef MAX17048_H
#define MAX17048_H

#include <stdbool.h>
#include <stdint.h>
#include "hal_i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MAX17048_ADDR           0x36

/* Registers */
#define MAX17048_REG_VCELL      0x02
#define MAX17048_REG_SOC        0x04
#define MAX17048_REG_MODE       0x06
#define MAX17048_REG_VERSION    0x08
#define MAX17048_REG_HIBRT      0x0A
#define MAX17048_REG_CONFIG     0x0C
#define MAX17048_REG_VALRT      0x14
#define MAX17048_REG_CRATE      0x16
#define MAX17048_REG_VRESET_ID  0x18
#define MAX17048_REG_STATUS     0x1A
#define MAX17048_REG_CMD        0xFE

/* Stock ModelGauge model: RCOMP at 20 C and its temperature slopes */
#define MAX17048_RCOMP0_DEFAULT         0x97
#define MAX17048_TEMPCO_UP_X100         (-50)   /* -0.5 per C above 20 C */
#define MAX17048_TEMPCO_DOWN_X100       (-500)  /* -5.0 per C below 20 C */

/* Alert causes (STATUS) */
#define MAX17048_ALERT_RESET            0x01    /* RI: powered up, not yet configured */
#define MAX17048_ALERT_VOLTAGE_HIGH     0x02    /* VH */
#define MAX17048_ALERT_VOLTAGE_LOW      0x04    /* VL */
#define MAX17048_ALERT_VOLTAGE_RESET    0x08    /* VR: cell removed or dropped below VRESET */
#define MAX17048_ALERT_SOC_LOW          0x10    /* HD: SOC below the empty threshold */
#define MAX17048_ALERT_SOC_CHANGE       0x20    /* SC: SOC changed by 1 % */
#define MAX17048_ALERT_ALL              0x3F

typedef struct max17048_s max17048_s;

/* A custom battery model, from the INI file of a Maxim/ADI characterization
 * of the actual cell. Without one the gauge uses its built-in generic
 * model, which is fine for an ordinary 4.2 V Li-ion pouch. */
typedef struct {
    uint8_t  table[64];         /* 0x40 to 0x7F, in INI order */
    uint16_t rcomp_seg;         /* INI RCOMPSeg; 0x0080 if the INI has none */
    uint16_t ocv_test;          /* INI OCVTest */
    uint8_t  soc_check_a;       /* INI SOCCheckA..B: expected SOC high byte */
    uint8_t  soc_check_b;
    uint8_t  bits;              /* INI bits: 18 or 19 (SOC LSB 1/256 or 1/512 %) */
} max17048_model_s;

/* Check VERSION. Changes nothing on the part. Assumes the built-in model
 * (18-bit SOC) until max17048_load_model() or max17048_set_soc_bits(). */
int32_t max17048_init(max17048_s *dev, hal_i2c_s *bus);
int32_t max17048_read_version(max17048_s *dev, uint16_t *version);
int32_t max17048_read_id(max17048_s *dev, uint8_t *id);

/* Measurements */
int32_t max17048_read_voltage_uv(max17048_s *dev, uint32_t *uv);
int32_t max17048_read_voltage_mv(max17048_s *dev, uint16_t *mv);
int32_t max17048_read_soc(max17048_s *dev, uint16_t *soc_centi_percent);   /* 0 to 10000+ */
int32_t max17048_read_soc_percent(max17048_s *dev, uint8_t *percent);      /* rounded, capped at 100 */
int32_t max17048_read_charge_rate(max17048_s *dev, int32_t *centi_percent_per_hour);

/* Restart the SOC estimate from the present voltage. Use only when the
 * cell is settled (no load transients), e.g. at first power-up. */
int32_t max17048_quick_start(max17048_s *dev);
/* Full power-on reset of the gauge */
int32_t max17048_reset(max17048_s *dev);

/* Temperature compensation */
int32_t max17048_set_rcomp(max17048_s *dev, uint8_t rcomp);
int32_t max17048_get_rcomp(max17048_s *dev, uint8_t *rcomp);
/* RCOMP from temperature: rcomp0 and slopes (x100) for the model; the
 * MAX17048_*_DEFAULT values for the stock one */
int32_t max17048_compensate_temperature(max17048_s *dev, int32_t temp_mc, uint8_t rcomp0,
                                        int16_t tempco_up_x100, int16_t tempco_down_x100);

/* Hibernate: the gauge samples less often (about 3 uA instead of 23 uA)
 * while the charge rate stays under hib_threshold and wakes when the
 * voltage moves by act_threshold. Defaults: 0x8030 register value. */
int32_t max17048_set_hibernate(max17048_s *dev, uint16_t hib_threshold_centi_percent_per_hour,
                               uint16_t act_threshold_uv);
int32_t max17048_hibernate_always(max17048_s *dev);
int32_t max17048_hibernate_never(max17048_s *dev);
int32_t max17048_is_hibernating(max17048_s *dev, bool *hibernating);

/* Sleep: the gauge stops (under 1 uA); wake with max17048_sleep(false) */
int32_t max17048_sleep(max17048_s *dev, bool sleep);

/* Alerts */
int32_t max17048_set_empty_alert_percent(max17048_s *dev, uint8_t percent);     /* 1 to 32 */
int32_t max17048_set_voltage_alert_mv(max17048_s *dev, uint16_t min_mv, uint16_t max_mv);  /* 0 to 5100, 20 mV steps */
int32_t max17048_set_soc_change_alert(max17048_s *dev, bool enable);
/* Voltage below reset_mv counts as the cell removed (VR alert when
 * enabled); comparator_off saves power. */
int32_t max17048_set_voltage_reset(max17048_s *dev, uint16_t reset_mv, bool comparator_off, bool alert);
int32_t max17048_read_alerts(max17048_s *dev, uint8_t *causes);     /* MAX17048_ALERT_* */
int32_t max17048_clear_alerts(max17048_s *dev, uint8_t causes);     /* also releases ALRT */

/* Raw access, for the CLI */
/* Load a custom model and verify it took (the unlock, table, OCV test and
 * SOC check sequence from the datasheet), retrying up to 3 times. CONFIG,
 * HIBRT and OCV are put back as they were. Takes about 0.5 s a try.
 * -EIO if model access wouldn't unlock, -EBADMSG if it didn't verify.
 * The model is lost when the gauge loses power: check for
 * MAX17048_ALERT_RESET at boot and load it again. */
int32_t max17048_load_model(max17048_s *dev, const max17048_model_s *model);

/* For a unit already running a 19-bit model (loaded by an earlier boot) */
void max17048_set_soc_bits(max17048_s *dev, uint8_t bits);

int32_t max17048_read_reg(max17048_s *dev, uint8_t reg, uint16_t *val);
int32_t max17048_write_reg(max17048_s *dev, uint8_t reg, uint16_t val);

/* ---------------------------------------------------------------------
 * Internal: allocate one, but don't touch the fields.
 * --------------------------------------------------------------------- */

struct max17048_s {
    hal_i2c_s *bus;
    uint8_t    soc_bits;        /* 18 (1/256 %) unless a 19-bit model was loaded */
};

#ifdef __cplusplus
}
#endif

#endif /* MAX17048_H */
