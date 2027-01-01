/*
 * cli_power.c
 *
 * See cli_power.h. Everything prints "not on this board" on the prototype.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "cli_power.h"
#include "board.h"
#include "charge.h"

#include <stdlib.h>
#include <string.h>

static bool parse_u16(const char *s, uint16_t *out)
{
    char *end;
    unsigned long v = strtoul(s, &end, 10);
    if (*s == '\0' || *end != '\0' || v > UINT16_MAX) {
        return false;
    }
    *out = (uint16_t)v;
    return true;
}

/* 24500 -> "24.5" */
static void print_mc(cli_s *cli, const char *label, int32_t mc)
{
    int32_t tenths = (mc >= 0) ? (mc + 50) / 100 : (mc - 50) / 100;
    cli_printf(cli, "%-12s %s%ld.%ld C\r\n", label, (tenths < 0) ? "-" : "",
               (long)(labs(tenths) / 10), (long)(labs(tenths) % 10));
}

static int32_t report(cli_s *cli, const char *what, int32_t err)
{
    if (err != 0) {
        cli_printf(cli, "%s: %s\r\n", what, strerror((int)-err));
    }
    return err;
}

/* --- charger --- */

static const char *const state_names[] = { "not charging", "constant current", "constant voltage", "done or off" };
static const char *const ts_names[] = { "normal", "suspended", "cool", "warm" };

static void charger_status(cli_s *cli, bq25180_s *chg)
{
    bq25180_status_s st;
    bq25180_flags_s fl;
    uint16_t ichg = 0, vreg = 0, ilim = 0;
    if (report(cli, "status", bq25180_read_status(chg, &st)) != 0 ||
        report(cli, "flags", bq25180_read_flags(chg, &fl)) != 0) {
        return;
    }
    (void)bq25180_get_charge_current_ma(chg, &ichg);
    (void)bq25180_get_charge_voltage_mv(chg, &vreg);
    (void)bq25180_get_input_current_limit_ma(chg, &ilim);

    charge_status_s cs;
    charge_get_status(&cs);

    cli_printf(cli, "%-12s %s\r\n", "usb", st.input_good ? "power good" : "none");
    cli_printf(cli, "%-12s %s\r\n", "state", state_names[st.charge & 3]);
    cli_printf(cli, "%-12s %u mA, %u mV, input limit %u mA\r\n", "set to", ichg, vreg, ilim);
    cli_printf(cli, "%-12s %s zone: %s, %u mA, %u mV\r\n", "temperature", charge_zone_name(cs.applied.zone),
               cs.applied.enable ? "allowed" : "off", cs.applied.current_ma, cs.applied.voltage_mv);
    if (cs.manual_off || cs.manual_max_ma != 0) {
        cli_printf(cli, "%-12s %s, cap %u mA\r\n", "by hand", cs.manual_off ? "off" : "on", cs.manual_max_ma);
    }
    cli_printf(cli, "%-12s%s%s%s%s%s%s\r\n", "limiting", st.input_limit_active ? " input" : "",
               st.vindpm_active ? " vindpm" : "", st.vdppm_active ? " vdppm" : "",
               st.thermal_regulation ? " thermal" : "",
               (st.input_limit_active || st.vindpm_active || st.vdppm_active || st.thermal_regulation) ? "" : " no",
               "");
    cli_printf(cli, "%-12s ts %s%s\r\n", "ts pin", ts_names[st.ts_zone & 3], st.ts_open ? ", open" : "");
    cli_printf(cli, "%-12s%s%s%s%s%s%s%s\r\n", "faults",
               st.input_overvoltage || fl.input_overvoltage ? " usb-overvoltage" : "",
               st.battery_uvlo || fl.battery_uvlo ? " battery-uvlo" : "",
               fl.battery_overcurrent ? " battery-overcurrent" : "",
               st.safety_timer_fault ? " safety-timer" : "",
               fl.ts_fault ? " ts" : "",
               (st.wake1 || st.wake2) ? " (button pressed)" : "",
               (st.input_overvoltage || fl.input_overvoltage || st.battery_uvlo || fl.battery_uvlo ||
                fl.battery_overcurrent || st.safety_timer_fault || fl.ts_fault) ? "" : " none");
}

cli_status_t cmd_charger(cli_s *cli, int argc, char **argv)
{
    bq25180_s *chg = board_charger();
    if (chg == NULL) {
        cli_printf(cli, "no charger on this board (or it didn't answer at boot)\r\n");
        return CLI_OK;
    }
    charge_status_s cs;
    charge_get_status(&cs);
    uint16_t v;

    if (argc == 1) {
        charger_status(cli, chg);
    } else if (argc == 2 && strcmp(argv[1], "on") == 0) {
        charge_set_manual(false, cs.manual_max_ma);
        cli_printf(cli, "charging allowed (temperature limits still apply)\r\n");
    } else if (argc == 2 && strcmp(argv[1], "off") == 0) {
        charge_set_manual(true, cs.manual_max_ma);
        cli_printf(cli, "charging off until \"charger on\" or a reboot\r\n");
    } else if (argc == 3 && strcmp(argv[1], "current") == 0 && parse_u16(argv[2], &v) && v <= 1000) {
        charge_set_manual(cs.manual_off, v);
        if (v != 0) {
            cli_printf(cli, "current capped at %u mA\r\n", v);
        } else {
            cli_printf(cli, "cap cleared\r\n");
        }
    } else if (argc == 3 && strcmp(argv[1], "limit") == 0 && parse_u16(argv[2], &v)) {
        if (report(cli, "input limit", bq25180_set_input_current_limit_ma(chg, v)) == 0 &&
            bq25180_get_input_current_limit_ma(chg, &v) == 0) {
            cli_printf(cli, "input limit %u mA\r\n", v);
        }
    } else if (argc == 2 && strcmp(argv[1], "registers") == 0) {
        uint8_t r[BQ25180_REG_COUNT];
        if (report(cli, "read", bq25180_read_all(chg, r)) == 0) {
            for (int i = 0; i < BQ25180_REG_COUNT; i++) {
                cli_printf(cli, "0x%02x: 0x%02x%s", i, r[i], ((i % 4) == 3) ? "\r\n" : "   ");
            }
            cli_printf(cli, "\r\n");
        }
    } else if (argc == 2 && strcmp(argv[1], "ship") == 0) {
        cli_printf(cli, "ship mode: off until the button is pressed or USB is plugged in\r\n");
        (void)report(cli, "ship", bq25180_enter_ship_mode(chg));
    } else {
        return CLI_ERR_ARGS;
    }
    return CLI_OK;
}

/* --- gauge --- */

cli_status_t cmd_gauge(cli_s *cli, int argc, char **argv)
{
    max17048_s *g = board_gauge();
    if (g == NULL) {
        cli_printf(cli, "no fuel gauge on this board (or it didn't answer at boot)\r\n");
        return CLI_OK;
    }
    if (argc == 1) {
        uint16_t mv, soc, version;
        int32_t rate;
        uint8_t rcomp, alerts;
        bool hib;
        if (report(cli, "voltage", max17048_read_voltage_mv(g, &mv)) != 0 ||
            report(cli, "soc", max17048_read_soc(g, &soc)) != 0) {
            return CLI_OK;
        }
        cli_printf(cli, "%-12s %u mV\r\n", "battery", mv);
        cli_printf(cli, "%-12s %u.%02u %%\r\n", "charge", soc / 100, soc % 100);
        if (max17048_read_charge_rate(g, &rate) == 0) {
            cli_printf(cli, "%-12s %s%ld.%02ld %%/h\r\n", "rate", (rate < 0) ? "-" : "",
                       labs(rate) / 100, labs(rate) % 100);
        }
        if (max17048_read_version(g, &version) == 0 && max17048_get_rcomp(g, &rcomp) == 0 &&
            max17048_is_hibernating(g, &hib) == 0) {
            cli_printf(cli, "%-12s version 0x%04x, rcomp 0x%02x, %s\r\n", "gauge", version, rcomp,
                       hib ? "hibernating" : "active");
        }
        if (max17048_read_alerts(g, &alerts) == 0) {
            cli_printf(cli, "%-12s%s%s%s%s%s%s%s\r\n", "alerts", (alerts & MAX17048_ALERT_RESET) ? " reset" : "",
                       (alerts & MAX17048_ALERT_VOLTAGE_HIGH) ? " voltage-high" : "",
                       (alerts & MAX17048_ALERT_VOLTAGE_LOW) ? " voltage-low" : "",
                       (alerts & MAX17048_ALERT_VOLTAGE_RESET) ? " voltage-reset" : "",
                       (alerts & MAX17048_ALERT_SOC_LOW) ? " charge-low" : "",
                       (alerts & MAX17048_ALERT_SOC_CHANGE) ? " charge-changed" : "",
                       alerts ? "" : " none");
        }
    } else if (argc == 2 && strcmp(argv[1], "quickstart") == 0) {
        if (report(cli, "quickstart", max17048_quick_start(g)) == 0) {
            cli_printf(cli, "restarted the estimate from the present voltage (do this at rest, not charging)\r\n");
        }
    } else if (argc == 2 && strcmp(argv[1], "clear") == 0) {
        if (report(cli, "clear", max17048_clear_alerts(g, MAX17048_ALERT_ALL)) == 0) {
            cli_printf(cli, "alerts cleared\r\n");
        }
    } else if (argc == 2 && strcmp(argv[1], "registers") == 0) {
        static const uint8_t regs[] = { 0x02, 0x04, 0x06, 0x08, 0x0A, 0x0C, 0x14, 0x16, 0x18, 0x1A };
        for (size_t i = 0; i < sizeof(regs); i++) {
            uint16_t val;
            if (max17048_read_reg(g, regs[i], &val) == 0) {
                cli_printf(cli, "0x%02x: 0x%04x\r\n", regs[i], val);
            }
        }
    } else {
        return CLI_ERR_ARGS;
    }
    return CLI_OK;
}

/* --- temperature --- */

cli_status_t cmd_temperature(cli_s *cli, int argc, char **argv)
{
    (void)argv;
    tmp1075_s *t = board_temperature();
    if (t == NULL) {
        cli_printf(cli, "no temperature sensor on this board (or it didn't answer at boot)\r\n");
        return CLI_OK;
    }
    if (argc != 1) {
        return CLI_ERR_ARGS;
    }
    int32_t mc, lo, hi;
    if (report(cli, "read", tmp1075_read_mc(t, &mc)) != 0) {
        return CLI_OK;
    }
    print_mc(cli, "board", mc);
    lis2dw12_s *acc = board_lis2dw12();
    if (acc != NULL && lis2dw12_read_temperature_mc(acc, &mc) == 0) {
        print_mc(cli, "accelerometer", mc);
    }
    if (tmp1075_get_limits(t, &lo, &hi) == 0) {
        print_mc(cli, "alert low", lo);
        print_mc(cli, "alert high", hi);
    }
    charge_status_s cs;
    charge_get_status(&cs);
    cli_printf(cli, "%-12s %s\r\n", "charge zone", charge_zone_name(cs.applied.zone));
    return CLI_OK;
}
