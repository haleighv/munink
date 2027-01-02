/*
 * bringup.c
 *
 * munink rev A bring-up console. A standalone app for testing a new board,
 * step by step, before the product firmware supports rev A. Each command
 * maps to a test in docs/TESTING.md and prints PASS or FAIL where there's
 * a clear limit.
 *
 * Notes:
 * - Console on USB (the port esptool uses). Logs also go to UART0 (TP9).
 * - Nothing is written to flash. Flash the product firmware over it when
 *   done: it uses the same partition table.
 * - Register bit layouts for the BQ25180 that aren't certain are printed
 *   raw as well as decoded; check them against the datasheet.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_console.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_chip_info.h"
#include "esp_attr.h"
#include "esp_random.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"

#include "esp32_gpio.h"
#include "esp32_spi.h"
#include "ssd1680.h"

static const char *TAG = "bringup";

/* --- Rev A pins (hardware/pcb/design.py) --- */
#define PIN_ACC_INT1    0   /* LIS2DW12 INT1, deep-sleep wake */
#define PIN_CHG_INT     1   /* BQ25180 ~INT, open drain, R1 pull-up */
#define PIN_SENS_ALERT  2   /* MAX17048 ~ALRT and TMP1075 ALERT, R10 pull-up */
#define PIN_EPD_PWR     3   /* TPS22917 ON, high = panel powered, R11 pull-down */
#define PIN_BTN2        4   /* J8 spare button, R20 pull-up */
#define PIN_LED_B       15  /* headlight blue leg (board G line, see xiao board.h), low = on */
#define PIN_SDA         6
#define PIN_SCL         7
#define PIN_IO8         8   /* strap, R7 pull-up */
#define PIN_BOOT        9   /* SW1, R6 pull-up */
#define PIN_LED_R       14
#define PIN_LED_G       5
#define PIN_EPD_MOSI    18
#define PIN_EPD_SCK     19
#define PIN_EPD_CS      20
#define PIN_EPD_DC      21
#define PIN_EPD_RST     22
#define PIN_EPD_BUSY    23

/* --- I2C addresses --- */
#define ADDR_ACC    0x19    /* LIS2DW12, SA0 high */
#define ADDR_GAUGE  0x36    /* MAX17048 */
#define ADDR_TEMP   0x48    /* TMP1075, A2..A0 low */
#define ADDR_CHG    0x6A    /* BQ25180 */

#define PASS(cond) ((cond) ? "PASS" : "FAIL")

/* One machine-readable line per test, for scripts/bringup.py:
 *   RESULT <test id> <PASS|FAIL|INFO> <details> */
#define RESULT(id, ok, fmt, ...) printf("RESULT %s %s " fmt "\n", id, PASS(ok), ##__VA_ARGS__)
#define INFO(id, fmt, ...)       printf("RESULT %s INFO " fmt "\n", id, ##__VA_ARGS__)

/* Edge counters on the input lines, so a press or a plug-in that happens
 * while the host isn't looking (USB unplugged) still gets counted */
static const int s_edge_pins[] = { 0, 1, 2, 4, 9 };

/* Kept in RTC memory, which survives the reset the Mac's USB port causes
 * when a terminal opens it, but not a loss of power. power_token changes
 * only when the chip really lost power, so a script can tell "kept
 * running on the battery" from "rebooted". The edge counts survive the
 * same way. */
#define RTC_MAGIC 0x6D756E6BUL
static RTC_NOINIT_ATTR uint32_t s_rtc_magic;
static RTC_NOINIT_ATTR uint32_t s_power_token;
static RTC_NOINIT_ATTR volatile uint32_t s_edges[24];

static void IRAM_ATTR edge_isr(void *arg)
{
    s_edges[(int)arg]++;
}

/* ===================================================================== */
/* I2C                                                                   */
/* ===================================================================== */

static i2c_master_bus_handle_t s_bus;
static struct { uint8_t addr; i2c_master_dev_handle_t h; } s_devs[8];

static i2c_master_dev_handle_t dev(uint8_t addr)
{
    for (size_t i = 0; i < sizeof(s_devs) / sizeof(s_devs[0]); i++) {
        if (s_devs[i].h != NULL && s_devs[i].addr == addr) {
            return s_devs[i].h;
        }
    }
    for (size_t i = 0; i < sizeof(s_devs) / sizeof(s_devs[0]); i++) {
        if (s_devs[i].h == NULL) {
            i2c_device_config_t dc = {
                .dev_addr_length = I2C_ADDR_BIT_LEN_7,
                .device_address = addr,
                .scl_speed_hz = 400000,
            };
            if (i2c_master_bus_add_device(s_bus, &dc, &s_devs[i].h) != ESP_OK) {
                return NULL;
            }
            s_devs[i].addr = addr;
            return s_devs[i].h;
        }
    }
    return NULL;
}

static esp_err_t rd(uint8_t addr, uint8_t reg, uint8_t *buf, size_t n)
{
    i2c_master_dev_handle_t h = dev(addr);
    if (h == NULL) {
        return ESP_ERR_NO_MEM;
    }
    return i2c_master_transmit_receive(h, &reg, 1, buf, n, 50);
}

static esp_err_t wr(uint8_t addr, uint8_t reg, const uint8_t *data, size_t n)
{
    uint8_t buf[8];
    if (n + 1 > sizeof(buf)) {
        return ESP_ERR_INVALID_SIZE;
    }
    i2c_master_dev_handle_t h = dev(addr);
    if (h == NULL) {
        return ESP_ERR_NO_MEM;
    }
    buf[0] = reg;
    memcpy(&buf[1], data, n);
    return i2c_master_transmit(h, buf, n + 1, 50);
}

static esp_err_t rd8(uint8_t addr, uint8_t reg, uint8_t *v) { return rd(addr, reg, v, 1); }
static esp_err_t wr8(uint8_t addr, uint8_t reg, uint8_t v) { return wr(addr, reg, &v, 1); }

/* 16-bit registers, MSB first (MAX17048, TMP1075) */
static esp_err_t rd16(uint8_t addr, uint8_t reg, uint16_t *v)
{
    uint8_t b[2];
    esp_err_t err = rd(addr, reg, b, 2);
    *v = (uint16_t)((b[0] << 8) | b[1]);
    return err;
}
static esp_err_t wr16(uint8_t addr, uint8_t reg, uint16_t v)
{
    uint8_t b[2] = { (uint8_t)(v >> 8), (uint8_t)v };
    return wr(addr, reg, b, 2);
}

static void i2c_setup(void)
{
    i2c_master_bus_config_t bc = {
        .i2c_port = -1,
        .sda_io_num = PIN_SDA,
        .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = false,     /* R8, R9 on the board */
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bc, &s_bus));
}

/* ===================================================================== */
/* Commands: general                                                     */
/* ===================================================================== */

static int cmd_info(int argc, char **argv)
{
    esp_chip_info_t ci;
    esp_chip_info(&ci);
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    printf("chip rev v%d.%d, %d core\n", ci.revision / 100, ci.revision % 100, ci.cores);
    printf("wifi mac %02x:%02x:%02x:%02x:%02x:%02x\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    printf("reset reason %d, uptime %lld ms\n", esp_reset_reason(), esp_timer_get_time() / 1000);
    printf("INFOLINE mac=%02x:%02x:%02x:%02x:%02x:%02x reset=%d uptime_ms=%lld rev=%d token=%08lx\n",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], esp_reset_reason(),
           esp_timer_get_time() / 1000, ci.revision, (unsigned long)s_power_token);
    return 0;
}

/* U7, L6, I1, and the interrupt lines at rest */
static int cmd_pins(int argc, char **argv)
{
    static const struct { int pin; const char *id; const char *name; int want; } p[] = {
        { PIN_SDA,        "I1a", "IO6 SDA idle high",     1 },
        { PIN_SCL,        "I1b", "IO7 SCL idle high",     1 },
        { PIN_IO8,        "U7a", "IO8 strap pulled up",   1 },
        { PIN_BOOT,       "U7b", "IO9 BOOT pulled up",    1 },
        { PIN_BTN2,       "L6",  "IO4 BTN2 pulled up",    1 },
        { PIN_CHG_INT,    "C0",  "IO1 CHG_INT idle high", 1 },
        { PIN_SENS_ALERT, "S0",  "IO2 SENS_ALERT idle high", 1 },
    };
    for (size_t i = 0; i < sizeof(p) / sizeof(p[0]); i++) {
        int lv = gpio_get_level(p[i].pin);
        RESULT(p[i].id, lv == p[i].want, "%s: reads %d", p[i].name, lv);
    }
    INFO("PIN0", "IO0 ACC_INT1 %d, IO23 EPD_BUSY %d", gpio_get_level(PIN_ACC_INT1), gpio_get_level(PIN_EPD_BUSY));
    return 0;
}

/* Watch a pin for changes for a few seconds: interactive tests */
static int cmd_watch(int argc, char **argv)
{
    if (argc < 2) {
        printf("watch <gpio> [seconds]   e.g. watch 1 10 (CHG_INT), watch 9 (BOOT)\n");
        return 1;
    }
    int pin = atoi(argv[1]);
    int secs = (argc > 2) ? atoi(argv[2]) : 10;
    int last = gpio_get_level(pin);
    int edges = 0;
    printf("IO%d = %d, watching %d s...\n", pin, last, secs);
    int64_t start = esp_timer_get_time();
    int64_t end = start + (int64_t)secs * 1000000;
    while (esp_timer_get_time() < end) {
        int lv = gpio_get_level(pin);
        if (lv != last) {
            printf("  %lld ms: IO%d -> %d\n", (esp_timer_get_time() - start) / 1000, pin, lv);
            last = lv;
            edges++;
        }
        vTaskDelay(1);
    }
    printf("%d edges\n", edges);
    return 0;
}

/* ===================================================================== */
/* I2C commands                                                          */
/* ===================================================================== */

static int cmd_scan(int argc, char **argv)
{
    static const uint8_t want[] = { ADDR_ACC, ADDR_GAUGE, ADDR_TEMP, ADDR_CHG };
    int found = 0, extra = 0, missing = 0;
    for (int a = 0x08; a < 0x78; a++) {
        if (i2c_master_probe(s_bus, a, 20) == ESP_OK) {
            bool known = false;
            for (size_t i = 0; i < sizeof(want); i++) {
                known |= (want[i] == a);
            }
            printf("  0x%02x%s\n", a, known ? "" : "  (unexpected)");
            found++;
            extra += !known;
        }
    }
    for (size_t i = 0; i < sizeof(want); i++) {
        if (i2c_master_probe(s_bus, want[i], 20) != ESP_OK) {
            printf("  0x%02x missing\n", want[i]);
            missing++;
        }
    }
    RESULT("I2", missing == 0 && extra == 0, "scan: %d found, %d missing, %d unexpected", found, missing, extra);
    return 0;
}

/* i2c rd <addr> <reg> [n] / i2c wr <addr> <reg> <byte>... (hex) */
static int cmd_i2cstress(int argc, char **argv);

static int cmd_i2c(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "stress") == 0) {
        return cmd_i2cstress(argc, argv);
    }
    if (argc >= 4 && strcmp(argv[1], "read") == 0) {
        uint8_t a = strtoul(argv[2], NULL, 16), r = strtoul(argv[3], NULL, 16);
        int n = (argc > 4) ? atoi(argv[4]) : 1;
        uint8_t buf[32];
        if (n < 1 || n > 32) {
            n = 1;
        }
        esp_err_t err = rd(a, r, buf, n);
        if (err != ESP_OK) {
            printf("%s\n", esp_err_to_name(err));
            return 1;
        }
        printf("0x%02x[0x%02x]:", a, r);
        for (int i = 0; i < n; i++) {
            printf(" %02x", buf[i]);
        }
        printf("\n");
        return 0;
    }
    if (argc >= 5 && strcmp(argv[1], "write") == 0) {
        uint8_t a = strtoul(argv[2], NULL, 16), r = strtoul(argv[3], NULL, 16);
        uint8_t buf[6];
        int n = 0;
        for (int i = 4; i < argc && n < 6; i++) {
            buf[n++] = strtoul(argv[i], NULL, 16);
        }
        esp_err_t err = wr(a, r, buf, n);
        printf("%s\n", esp_err_to_name(err));
        return err != ESP_OK;
    }
    printf("i2c read <addr> <reg> [n] | i2c write <addr> <reg> <byte>... (hex) | i2c stress\n");
    return 1;
}

/* I3: identity registers */
static int cmd_ids(int argc, char **argv)
{
    uint8_t v8 = 0;
    uint16_t v16 = 0;
    esp_err_t e;

    e = rd8(ADDR_ACC, 0x0F, &v8);
    RESULT("I3a", e == ESP_OK && v8 == 0x44, "LIS2DW12 WHO_AM_I 0x%02x (want 0x44)", v8);
    e = rd16(ADDR_GAUGE, 0x08, &v16);
    RESULT("I3b", e == ESP_OK && (v16 & 0xFFF0) == 0x0010, "MAX17048 VERSION 0x%04x (want 0x001x)", v16);
    e = rd16(ADDR_TEMP, 0x0F, &v16);
    RESULT("I3c", e == ESP_OK && v16 == 0x7500, "TMP1075 DIE_ID 0x%04x (want 0x7500)", v16);
    e = rd8(ADDR_CHG, 0x0C, &v8);
    RESULT("I3d", e == ESP_OK, "BQ25180 MASK_ID 0x%02x (reference: board 1)", v8);
    return 0;
}

/* I4: back-to-back reads at 400 kHz */
static int cmd_i2cstress(int argc, char **argv)
{
    int fails = 0;
    for (int i = 0; i < 1000; i++) {
        uint8_t v;
        fails += (rd8(ADDR_ACC, 0x0F, &v) != ESP_OK || v != 0x44);
        fails += (rd8(ADDR_CHG, 0x0C, &v) != ESP_OK);
    }
    RESULT("I4", fails == 0, "2000 reads at 400 kHz, %d failed", fails);
    return 0;
}

/* ===================================================================== */
/* Charger (BQ25180)                                                     */
/* ===================================================================== */

/* Register map: STAT0 0x00, STAT1 0x01, FLAG0 0x02, VBAT_CTRL 0x03,
 * ICHG_CTRL 0x04, CHARGECTRL0 0x05, CHARGECTRL1 0x06, IC_CTRL 0x07,
 * TMR_ILIM 0x08, SHIP_RST 0x09, SYS_REG 0x0A, TS_CONTROL 0x0B, MASK_ID 0x0C */

static int ichg_ma(uint8_t code)
{
    code &= 0x7F;
    return (code <= 31) ? code + 5 : 40 + (code - 31) * 10;
}

static int chg_status(void)
{
    uint8_t r[0x0D];
    esp_err_t e = rd(ADDR_CHG, 0x00, r, sizeof(r));
    if (e != ESP_OK) {
        printf("BQ25180: %s\n", esp_err_to_name(e));
        return 1;
    }
    static const char *chg[] = { "not charging", "constant current", "constant voltage", "done" };
    printf("STAT0 0x%02x: %s, input %s\n", r[0], chg[(r[0] >> 5) & 3], (r[0] & 1) ? "good" : "not good");
    printf("STAT1 0x%02x  FLAG0 0x%02x (raw; check bits in the datasheet)\n", r[1], r[2]);
    printf("ICHG_CTRL 0x%02x: %d mA%s\n", r[4], ichg_ma(r[4]), (r[4] & 0x80) ? ", charging DISABLED" : "");
    printf("IC_CTRL 0x%02x: watchdog %s\n", r[7], ((r[7] & 3) == 3) ? "off" : "on");
    printf("all:");
    for (size_t i = 0; i < sizeof(r); i++) {
        printf(" %02x", r[i]);
    }
    printf("\n");
    printf("CHGLINE chg=%d pg=%d ichg_ma=%d dis=%d wd_off=%d stat1=0x%02x flag0=0x%02x\n",
           (r[0] >> 5) & 3, r[0] & 1, ichg_ma(r[4]), (r[4] >> 7) & 1, (r[7] & 3) == 3, r[1], r[2]);
    return 0;
}

/* chg: status (C1). chg wdoff. chg ichg <mA> (C3). chg on | off. */
static int cmd_chg(int argc, char **argv)
{
    if (argc == 1) {
        return chg_status();
    }
    uint8_t v;
    if (strcmp(argv[1], "watchdog") == 0 && argc == 3 && strcmp(argv[2], "off") == 0) {
        if (rd8(ADDR_CHG, 0x07, &v) != ESP_OK) {
            printf("read failed\n");
            return 1;
        }
        esp_err_t e = wr8(ADDR_CHG, 0x07, v | 0x03);     /* WATCHDOG_SEL = 11: off */
        printf("IC_CTRL 0x%02x -> 0x%02x: %s\n", v, v | 0x03, esp_err_to_name(e));
        return 0;
    }
    if (strcmp(argv[1], "current") == 0 && argc == 3) {
        int ma = atoi(argv[2]);
        uint8_t code;
        if (ma < 5 || ma > 1000) {
            printf("5 to 1000 mA\n");
            return 1;
        }
        code = (ma <= 35) ? (uint8_t)(ma - 5) : (uint8_t)(31 + (ma - 40 + 5) / 10);
        rd8(ADDR_CHG, 0x04, &v);
        esp_err_t e = wr8(ADDR_CHG, 0x04, (v & 0x80) | code);
        printf("ICHG code %u = %d mA: %s\n", code, ichg_ma(code), esp_err_to_name(e));
        return 0;
    }
    if (strcmp(argv[1], "on") == 0 || strcmp(argv[1], "off") == 0) {
        bool off = (strcmp(argv[1], "off") == 0);
        rd8(ADDR_CHG, 0x04, &v);
        v = off ? (v | 0x80) : (v & 0x7F);
        printf("charging %s: %s\n", off ? "disabled" : "enabled", esp_err_to_name(wr8(ADDR_CHG, 0x04, v)));
        return 0;
    }
    printf("charger | charger watchdog off | charger current <mA> | charger on | charger off\n");
    return 1;
}

/* ===================================================================== */
/* Fuel gauge (MAX17048)                                                 */
/* ===================================================================== */

static int gauge_mv(uint16_t *mv)
{
    uint16_t raw;
    esp_err_t e = rd16(ADDR_GAUGE, 0x02, &raw);
    *mv = (uint16_t)((raw * 78125UL) / 1000000UL);      /* 78.125 uV/LSB */
    return e == ESP_OK ? 0 : 1;
}

/* gauge (B1, B2). gauge qs. gauge valrt <min mV> (B3). gauge clear. */
static int cmd_gauge(int argc, char **argv)
{
    if (argc == 1) {
        uint16_t mv, soc, st, cfg, valrt;
        if (gauge_mv(&mv) != 0) {
            printf("MAX17048 not answering\n");
            return 1;
        }
        rd16(ADDR_GAUGE, 0x04, &soc);
        rd16(ADDR_GAUGE, 0x1A, &st);
        rd16(ADDR_GAUGE, 0x0C, &cfg);
        rd16(ADDR_GAUGE, 0x14, &valrt);
        printf("VCELL %u mV (compare with a meter on TP3: within 20 mV)\n", mv);
        printf("SOC %u.%02u %%\n", soc >> 8, ((soc & 0xFF) * 100) / 256);
        printf("STATUS 0x%04x  CONFIG 0x%04x (alert %s)  VALRT min %u mV max %u mV\n",
               st, cfg, (cfg & 0x20) ? "SET" : "clear", (valrt >> 8) * 20, (valrt & 0xFF) * 20);
        printf("ALRT pin (IO2) %d\n", gpio_get_level(PIN_SENS_ALERT));
        printf("GAUGELINE mv=%u soc=%u\n", mv, soc >> 8);
        return 0;
    }
    if (strcmp(argv[1], "quickstart") == 0) {
        printf("quick start: %s\n", esp_err_to_name(wr16(ADDR_GAUGE, 0x06, 0x4000)));
        return 0;
    }
    if (strcmp(argv[1], "alert") == 0 && argc == 3) {
        int mv = atoi(argv[2]);
        uint16_t valrt = (uint16_t)(((mv / 20) & 0xFF) << 8) | 0xFF;
        printf("VALRT min %d mV: %s\n", (valrt >> 8) * 20, esp_err_to_name(wr16(ADDR_GAUGE, 0x14, valrt)));
        vTaskDelay(pdMS_TO_TICKS(1200));   /* the gauge samples about once a second */
        RESULT("B3", gpio_get_level(PIN_SENS_ALERT) == 0, "gauge alert pulls IO2 low: reads %d",
               gpio_get_level(PIN_SENS_ALERT));
        return 0;
    }
    if (strcmp(argv[1], "clear") == 0) {
        uint16_t st, cfg;
        wr16(ADDR_GAUGE, 0x14, 0x00FF);                 /* VALRT back to default */
        rd16(ADDR_GAUGE, 0x1A, &st);
        wr16(ADDR_GAUGE, 0x1A, st & (uint16_t)~0x3E00);  /* clear VH VL VR HD SC */
        rd16(ADDR_GAUGE, 0x0C, &cfg);
        wr16(ADDR_GAUGE, 0x0C, cfg & (uint16_t)~0x0020); /* clear ALRT */
        vTaskDelay(pdMS_TO_TICKS(50));
        RESULT("B3c", gpio_get_level(PIN_SENS_ALERT) == 1, "gauge alert cleared: IO2 reads %d",
               gpio_get_level(PIN_SENS_ALERT));
        return 0;
    }
    printf("gauge | gauge quickstart | gauge alert <min mV> | gauge clear\n");
    return 1;
}

/* ===================================================================== */
/* Temperature (TMP1075)                                                 */
/* ===================================================================== */

static esp_err_t temp_c(float *c)
{
    uint16_t raw;
    esp_err_t e = rd16(ADDR_TEMP, 0x00, &raw);
    *c = (float)((int16_t)raw >> 4) * 0.0625f;
    return e;
}

static uint16_t temp_raw(float c)
{
    return (uint16_t)(((int16_t)(c / 0.0625f)) << 4);
}

/* temp (S4). temp alert (S5). temp restore. */
static int cmd_temp(int argc, char **argv)
{
    float c;
    if (temp_c(&c) != ESP_OK) {
        printf("TMP1075 not answering\n");
        return 1;
    }
    if (argc == 1) {
        RESULT("S4", c > 15 && c < 35, "temperature %.2f C (15 to 35)", c);
        return 0;
    }
    if (strcmp(argv[1], "alert") == 0) {
        wr16(ADDR_TEMP, 0x02, temp_raw(c - 3));     /* LLIM */
        wr16(ADDR_TEMP, 0x03, temp_raw(c - 2));     /* HLIM below now: comparator trips */
        vTaskDelay(pdMS_TO_TICKS(200));
        int lv = gpio_get_level(PIN_SENS_ALERT);
        RESULT("S5", lv == 0, "temperature alert (limit %.1f C) pulls IO2 low: reads %d", c - 2, lv);
        return 0;
    }
    if (strcmp(argv[1], "restore") == 0) {
        wr16(ADDR_TEMP, 0x02, temp_raw(75));
        wr16(ADDR_TEMP, 0x03, temp_raw(80));
        vTaskDelay(pdMS_TO_TICKS(200));
        RESULT("S5c", gpio_get_level(PIN_SENS_ALERT) == 1, "temperature alert cleared: IO2 reads %d",
               gpio_get_level(PIN_SENS_ALERT));
        return 0;
    }
    printf("temperature | temperature alert | temperature restore\n");
    return 1;
}

/* ===================================================================== */
/* Accelerometer (LIS2DW12)                                              */
/* ===================================================================== */

/* +-4 g, high-performance 14-bit: 0.488 mg/LSB */
static esp_err_t acc_read_mg(float mg[3])
{
    uint8_t b[6];
    esp_err_t e = rd(ADDR_ACC, 0x28, b, 6);
    for (int i = 0; i < 3; i++) {
        int16_t raw = (int16_t)((b[2 * i + 1] << 8) | b[2 * i]);
        mg[i] = (float)(raw >> 2) * 0.488f;
    }
    return e;
}

static void acc_setup(void)
{
    wr8(ADDR_ACC, 0x21, 0x0C);      /* CTRL2: BDU, address auto-increment */
    wr8(ADDR_ACC, 0x25, 0x10);      /* CTRL6: +-4 g */
    wr8(ADDR_ACC, 0x22, 0x00);      /* CTRL3: self-test off */
    wr8(ADDR_ACC, 0x20, 0x44);      /* CTRL1: 50 Hz, high-performance */
    vTaskDelay(pdMS_TO_TICKS(100));
}

static void acc_avg(float out[3], int n)
{
    float s[3] = { 0 }, v[3];
    acc_read_mg(v);                 /* discard one */
    for (int k = 0; k < n; k++) {
        vTaskDelay(pdMS_TO_TICKS(25));
        acc_read_mg(v);
        for (int i = 0; i < 3; i++) {
            s[i] += v[i];
        }
    }
    for (int i = 0; i < 3; i++) {
        out[i] = s[i] / n;
    }
}

/* accel (S1). accel st (S2). */
static int cmd_accel(int argc, char **argv)
{
    uint8_t who;
    if (rd8(ADDR_ACC, 0x0F, &who) != ESP_OK || who != 0x44) {
        RESULT("S1", false, "LIS2DW12 not answering");
        return 1;
    }
    acc_setup();
    if (argc == 1) {
        float v[3];
        acc_avg(v, 5);
        float mag = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        RESULT("S1", mag > 900 && mag < 1100, "x %.0f y %.0f z %.0f mg, |g| %.0f mg (900 to 1100)",
               v[0], v[1], v[2], mag);
        return 0;
    }
    if (strcmp(argv[1], "selftest") == 0) {
        float off[3], on[3];
        acc_avg(off, 5);
        wr8(ADDR_ACC, 0x22, 0x40);          /* CTRL3: positive self-test */
        vTaskDelay(pdMS_TO_TICKS(100));
        acc_avg(on, 5);
        wr8(ADDR_ACC, 0x22, 0x00);
        bool ok = true;
        for (int i = 0; i < 3; i++) {
            float d = fabsf(on[i] - off[i]);
            bool axis = (d >= 70 && d <= 1500);
            ok &= axis;
            printf("%c: %.0f mg  %s\n", 'x' + i, d, PASS(axis));
        }
        RESULT("S2", ok, "accelerometer self-test, 70 to 1500 mg per axis");
        return 0;
    }
    printf("accelerometer | accelerometer selftest\n");
    return 1;
}

/* ===================================================================== */
/* E-paper                                                               */
/* ===================================================================== */

static esp32_spi_s  s_epd_spi;
static esp32_gpio_s s_epd_dc, s_epd_rst, s_epd_busy;
static ssd1680_s    s_epd;
static bool         s_epd_ready;
static uint8_t      s_frame[SSD1680_FRAME_BYTES];

/* Rev A browns out if the panel supply turns on with no usable battery
 * (USB alone can't cover the load switch's inrush). Refuse unless the
 * cell is there and above 3.3 V, or the caller forces it. */
static bool battery_ok(void)
{
    uint16_t raw = 0;
    if (rd16(ADDR_GAUGE, 0x02, &raw) != ESP_OK) {
        return false;
    }
    return (raw * 78125UL) / 1000000UL >= 3300;
}

static bool s_force;

static void epd_teardown(void);

/* Off: release the SPI bus and hold every panel line low first, so the
 * ESP32's pins can't back-power the panel through its protection diodes
 * (07-epaper.md, power-up sequence). */
static void epd_power(bool on)
{
    if (!on) {
        epd_teardown();
    }
    gpio_set_level(PIN_EPD_PWR, on);
    if (on) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

static esp_err_t epd_setup(void)
{
    if (s_epd_ready) {
        return ESP_OK;
    }
    spi_bus_config_t bus = {
        .sclk_io_num = PIN_EPD_SCK,
        .mosi_io_num = PIN_EPD_MOSI,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = SSD1680_FRAME_BYTES,
    };
    esp_err_t e = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (e == ESP_OK) e = esp32_gpio_init_output(&s_epd_dc, PIN_EPD_DC, false);
    if (e == ESP_OK) e = esp32_gpio_init_output(&s_epd_rst, PIN_EPD_RST, true);
    if (e == ESP_OK) e = esp32_gpio_init_input(&s_epd_busy, PIN_EPD_BUSY);
    if (e == ESP_OK) e = gpio_pulldown_en(PIN_EPD_BUSY);   /* absent panel reads not-busy */
    if (e == ESP_OK) e = esp32_spi_init(&s_epd_spi, SPI2_HOST, PIN_EPD_CS, 4000000, SSD1680_FRAME_BYTES);
    if (e == ESP_OK && ssd1680_init(&s_epd, esp32_spi_hal(&s_epd_spi), esp32_gpio_hal(&s_epd_dc),
                                    esp32_gpio_hal(&s_epd_rst), esp32_gpio_hal(&s_epd_busy)) != 0) {
        e = ESP_FAIL;
    }
    s_epd_ready = (e == ESP_OK);
    return e;
}

static void epd_teardown(void)
{
    if (s_epd_ready) {
        spi_bus_remove_device(s_epd_spi.dev);
        spi_bus_free(SPI2_HOST);
        s_epd_ready = false;
    }
    static const int pins[] = { PIN_EPD_MOSI, PIN_EPD_SCK, PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST };
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); i++) {
        gpio_reset_pin(pins[i]);
        gpio_set_direction(pins[i], GPIO_MODE_OUTPUT);
        gpio_set_level(pins[i], 0);
    }
}

static void fill(const char *pat)
{
    for (int y = 0; y < SSD1680_HEIGHT; y++) {
        for (int xb = 0; xb < SSD1680_STRIDE; xb++) {
            uint8_t v = 0xFF;                               /* white */
            if (strcmp(pat, "black") == 0) {
                v = 0x00;
            } else if (strcmp(pat, "checker") == 0) {
                v = ((y / 8 + xb) & 1) ? 0x00 : 0xFF;
            } else if (strcmp(pat, "stripes") == 0) {
                v = (y & 1) ? 0x00 : 0xFF;
            } else if (strcmp(pat, "border") == 0) {
                if (y == 0 || y == SSD1680_HEIGHT - 1) {
                    v = 0x00;
                } else if (xb == 0) {
                    v = 0x7F;
                } else if (xb == SSD1680_STRIDE - 1) {
                    v = 0xFE;
                }
            }
            s_frame[y * SSD1680_STRIDE + xb] = v;
        }
    }
}

/* epd pwr on|off (P7, E8). epd test (E1/E2). epd fill <pattern> (E3, E4). */
static int cmd_epd(int argc, char **argv)
{
    s_force = (argc > 1 && strcmp(argv[argc - 1], "force") == 0);
    if (s_force) {
        argc--;
    }
    bool wants_power = (argc >= 3 && strcmp(argv[1], "power") == 0 && strcmp(argv[2], "on") == 0) ||
                       (argc >= 2 && (strcmp(argv[1], "test") == 0 || strcmp(argv[1], "fill") == 0));
    if (wants_power && !s_force && !battery_ok()) {
        printf("no battery above 3.3 V: turning the panel on from USB alone browns out rev A.\n"
               "Plug in the cell, or add 'force' to try anyway.\n");
        RESULT("EB", false, "panel power refused: no battery");
        return 1;
    }
    if (argc >= 3 && strcmp(argv[1], "power") == 0) {
        bool on = (strcmp(argv[2], "on") == 0);
        epd_power(on);
        printf("panel power %s: TP5 should read %s\n", on ? "on" : "off", on ? "3.3 V" : "0 V");
        return 0;
    }
    if (argc >= 2 && (strcmp(argv[1], "test") == 0 || strcmp(argv[1], "fill") == 0)) {
        epd_power(true);                        /* power first, then drive the lines */
        if (epd_setup() != ESP_OK) {
            printf("SPI setup failed\n");
            epd_power(false);
            return 1;
        }
    }
    if (argc >= 2 && strcmp(argv[1], "test") == 0) {
        int64_t t0 = esp_timer_get_time();
        int32_t rc = ssd1680_power_on(&s_epd);             /* reset, init, waits on BUSY */
        int64_t ms = (esp_timer_get_time() - t0) / 1000;
        INFO("E1", "reset and init %s in %lld ms, BUSY now %d", rc == 0 ? "ok" : "BUSY never dropped",
             ms, gpio_get_level(PIN_EPD_BUSY));
        ssd1680_sleep(&s_epd);
        epd_power(false);
        return 0;
    }
    if (argc >= 3 && strcmp(argv[1], "fill") == 0) {
        fill(argv[2]);
        int32_t rc = ssd1680_power_on(&s_epd);
        if (rc == 0) rc = ssd1680_write_frame(&s_epd, s_frame);
        int64_t t0 = esp_timer_get_time();
        if (rc == 0) rc = ssd1680_refresh_full(&s_epd);
        int64_t ms = (esp_timer_get_time() - t0) / 1000;
        RESULT("E3", rc == 0 && ms >= 1000 && ms <= 4000, "full refresh (%s) %s in %lld ms (1000 to 4000)",
               argv[2], rc == 0 ? "ok" : "failed", ms);
        ssd1680_sleep(&s_epd);
        epd_power(false);
        return 0;
    }
    printf("panel power on|off | panel test | panel fill white|black|checker|stripes|border\n");
    return 1;
}

/* ===================================================================== */
/* LEDs                                                                  */
/* ===================================================================== */

/* led red|green|blue|white|off|cycle (L1, L2). Low = on. */
static int cmd_led(int argc, char **argv)
{
    static const struct { const char *name; bool r, g, b; } col[] = {
        { "red", 1, 0, 0 }, { "green", 0, 1, 0 }, { "blue", 0, 0, 1 },
        { "white", 1, 1, 1 }, { "off", 0, 0, 0 },
    };
    if (argc == 2 && strcmp(argv[1], "cycle") == 0) {
        for (size_t i = 0; i < sizeof(col) / sizeof(col[0]); i++) {
            char *a[] = { "led", (char *)col[i].name };
            printf("%s\n", col[i].name);
            cmd_led(2, a);
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        return 0;
    }
    for (size_t i = 0; argc == 2 && i < sizeof(col) / sizeof(col[0]); i++) {
        if (strcmp(argv[1], col[i].name) == 0) {
            gpio_set_level(PIN_LED_R, !col[i].r);
            gpio_set_level(PIN_LED_G, !col[i].g);
            gpio_set_level(PIN_LED_B, !col[i].b);
            return 0;
        }
    }
    printf("led red | green | blue | white | off | cycle\n");
    return 1;
}

/* ===================================================================== */
/* Edge counters and UART                                                */
/* ===================================================================== */

/* edges: counts since the last 'edges clear' on IO0, IO1, IO2, IO4, IO9 */
static int cmd_edges(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "clear") == 0) {
        for (size_t i = 0; i < sizeof(s_edges) / sizeof(s_edges[0]); i++) {
            s_edges[i] = 0;
        }
        printf("cleared\n");
        return 0;
    }
    printf("EDGELINE io0=%lu io1=%lu io2=%lu io4=%lu io9=%lu\n",
           (unsigned long)s_edges[0], (unsigned long)s_edges[1], (unsigned long)s_edges[2],
           (unsigned long)s_edges[4], (unsigned long)s_edges[9]);
    return 0;
}

/* uart tx: send a line on UART0 (TP9). uart rx: print what arrived on TP10. (U4) */
static int cmd_uart(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "send") == 0) {
        const char *msg = "munink-uart-ok\r\n";
        uart_write_bytes(UART_NUM_0, msg, strlen(msg));
        uart_wait_tx_done(UART_NUM_0, pdMS_TO_TICKS(100));
        printf("sent munink-uart-ok on TP9 at 115200\n");
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "receive") == 0) {
        uint8_t buf[64];
        int n = uart_read_bytes(UART_NUM_0, buf, sizeof(buf) - 1, pdMS_TO_TICKS(200));
        buf[n < 0 ? 0 : n] = 0;
        printf("UARTLINE rx=%s\n", (char *)buf);
        return 0;
    }
    printf("uart send | uart receive\n");
    return 1;
}

/* ===================================================================== */
/* Sleep current (Z1)                                                    */
/* ===================================================================== */

static int cmd_sleep(int argc, char **argv)
{
    int secs = (argc > 1) ? atoi(argv[1]) : 60;
    printf("low power: charger watchdog off, gauge hibernate, temperature sensor shutdown,\n"
           "accelerometer power-down, panel off, LEDs off. Deep sleep %d s (USB drops until it wakes).\n", secs);
    uint8_t v;
    if (rd8(ADDR_CHG, 0x07, &v) == ESP_OK) {
        wr8(ADDR_CHG, 0x07, v | 0x03);
    }
    wr16(ADDR_GAUGE, 0x0A, 0xFFFF);             /* HIBRT: force hibernate */
    wr16(ADDR_TEMP, 0x01, 0x01FF);              /* CFGR: SD (shutdown) */
    wr8(ADDR_ACC, 0x20, 0x00);                  /* CTRL1: power-down */
    epd_power(false);
    /* LED pins to inputs: nothing sinks the cathodes, so no current */
    gpio_set_direction(PIN_LED_R, GPIO_MODE_INPUT);
    gpio_set_direction(PIN_LED_G, GPIO_MODE_INPUT);
    gpio_set_direction(PIN_LED_B, GPIO_MODE_INPUT);
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_sleep_enable_timer_wakeup((uint64_t)secs * 1000000ULL);
    esp_deep_sleep_start();
    return 0;
}

/* ===================================================================== */

static void reg(const char *name, const char *help, esp_console_cmd_func_t fn)
{
    const esp_console_cmd_t c = { .command = name, .help = help, .func = fn };
    ESP_ERROR_CHECK(esp_console_cmd_register(&c));
}

void app_main(void)
{
    ESP_LOGI(TAG, "munink rev A bring-up");

    esp_reset_reason_t rr = esp_reset_reason();
    if (s_rtc_magic != RTC_MAGIC || rr == ESP_RST_POWERON || rr == ESP_RST_BROWNOUT) {
        s_rtc_magic = RTC_MAGIC;
        s_power_token = esp_random();
        for (size_t i = 0; i < sizeof(s_edges) / sizeof(s_edges[0]); i++) {
            s_edges[i] = 0;
        }
    }

    /* Outputs first, so nothing glitches on */
    gpio_config_t out = {
        .pin_bit_mask = (1ULL << PIN_EPD_PWR) | (1ULL << PIN_LED_R) | (1ULL << PIN_LED_G) | (1ULL << PIN_LED_B),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_set_level(PIN_EPD_PWR, 0);
    gpio_set_level(PIN_LED_R, 1);
    gpio_set_level(PIN_LED_G, 1);
    gpio_set_level(PIN_LED_B, 1);
    ESP_ERROR_CHECK(gpio_config(&out));

    gpio_config_t in = {
        .pin_bit_mask = (1ULL << PIN_ACC_INT1) | (1ULL << PIN_CHG_INT) | (1ULL << PIN_SENS_ALERT) |
                        (1ULL << PIN_BTN2) | (1ULL << PIN_IO8) | (1ULL << PIN_BOOT) | (1ULL << PIN_EPD_BUSY),
        .mode = GPIO_MODE_INPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&in));
    epd_teardown();                     /* panel lines low while it's unpowered */

    i2c_setup();

    /* Edge counters */
    gpio_install_isr_service(0);
    for (size_t i = 0; i < sizeof(s_edge_pins) / sizeof(s_edge_pins[0]); i++) {
        int p = s_edge_pins[i];
        gpio_set_intr_type(p, GPIO_INTR_ANYEDGE);
        gpio_isr_handler_add(p, edge_isr, (void *)p);
    }

    /* UART0 on TP9 (TX) / TP10 (RX) for test U4 */
    uart_config_t uc = { .baud_rate = 115200, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
                         .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
                         .source_clk = UART_SCLK_DEFAULT };
    uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0);
    uart_param_config(UART_NUM_0, &uc);

    /* Console on USB: plain line reads, no line editing, so a script can
     * drive it. Each command ends with "@@END <ret>". */
    usb_serial_jtag_driver_config_t uj = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&uj));
    usb_serial_jtag_vfs_use_driver();        /* stdout through the driver too */
    setvbuf(stdout, NULL, _IONBF, 0);

    esp_console_config_t cc = ESP_CONSOLE_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_init(&cc));
    esp_console_register_help_command();

    reg("info",   "chip, MAC, reset reason", cmd_info);
    reg("pins",   "GPIO inputs at rest (I1, U7, L6)", cmd_pins);
    reg("watch",  "watch <gpio> [seconds]: print changes (C4, C5, L5)", cmd_watch);
    reg("scan",   "I2C scan (I2)", cmd_scan);
    reg("identity", "identity registers of the four I2C parts (I3)", cmd_ids);
    reg("i2c",    "i2c read <addr> <reg> [n] | i2c write <addr> <reg> <bytes> (hex) | i2c stress (I4)", cmd_i2c);
    reg("charger", "charger: status | watchdog off | current <mA> | on | off (C1, C3)", cmd_chg);
    reg("gauge",  "fuel gauge: status | quickstart | alert <mV> | clear (B1 to B3)", cmd_gauge);
    reg("temperature", "temperature: read | alert | restore (S4, S5)", cmd_temp);
    reg("accelerometer", "accelerometer: read | selftest (S1, S2)", cmd_accel);
    reg("panel",  "e-paper panel: power on|off | test | fill <pattern> (P7, E2 to E4)", cmd_epd);
    reg("led",    "headlights: red | green | blue | white | off | cycle (L1, L2)", cmd_led);
    reg("sleep",  "sleep [seconds]: everything low power, deep sleep (Z1)", cmd_sleep);
    reg("edges",  "edges [clear]: edge counts on IO0 IO1 IO2 IO4 IO9", cmd_edges);
    reg("uart",   "uart send | receive: test UART0 on TP9 / TP10 (U4)", cmd_uart);

    printf("\nmunink rev A bring-up. 'help' lists commands.\nrevA> ");
    char line[160];
    for (;;) {
        /* Read a line: CR, LF or CRLF ends it, so any terminal works.
         * Typed characters are echoed. */
        size_t n = 0;
        static char prev;
        for (;;) {
            char ch;
            if (usb_serial_jtag_read_bytes(&ch, 1, portMAX_DELAY) != 1) {
                continue;
            }
            if (ch == '\n' && prev == '\r') {     /* second half of CRLF */
                prev = ch;
                continue;
            }
            prev = ch;
            if (ch == '\r' || ch == '\n') {
                printf("\n");
                break;
            }
            if ((ch == 0x08 || ch == 0x7F) && n > 0) {      /* backspace */
                n--;
                printf("\b \b");
                continue;
            }
            if (n < sizeof(line) - 1 && ch >= 0x20) {
                line[n++] = ch;
                putchar(ch);
            }
        }
        line[n] = 0;
        if (line[0] == 0) {
            printf("@@END 0\nrevA> ");
            continue;
        }
        int ret = 0;
        esp_err_t e = esp_console_run(line, &ret);
        if (e == ESP_ERR_NOT_FOUND) {
            printf("unknown command (try help)\n");
            ret = -1;
        }
        printf("@@END %d\nrevA> ", ret);
    }
}
