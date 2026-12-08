/*
 * task_setup.c
 *
 * Setup mode, see task_setup.h.
 *
 * Captive portal: phones check for internet by fetching a known URL
 * (Android /generate_204, Apple /hotspot-detect.html, Windows
 * /connecttest.txt). Our DNS sends every name to us, and the web server
 * answers anything it doesn't know with a redirect to the form, so the
 * phone decides it's behind a login page and opens it.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#define LOG_TAG "setup"
#include "task_setup.h"
#include "config.h"
#include "form.h"
#include "log.h"
#include "mode.h"
#include "settings.h"
#include "task_led.h"
#include "task_utilities.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "lwip/sockets.h"

#define AP_CHANNEL          6
#define AP_MAX_CLIENTS      2
#define SCAN_MAX            12          /* networks offered in the form */
#define PAGE_MAX            6144
#define BODY_MAX            1024        /* POST body; the fields fit in ~600 */
#define RESTART_DELAY_US    (3 * 1000 * 1000)
#define LED_SETUP_MS        1000        /* slow blink: waiting for setup */

#define DNS_PORT            53
#define DNS_HEADER_LEN      12
#define DNS_PACKET_MAX      512
#define DNS_TTL_S           60

static char            scan_ssids[SCAN_MAX][CONFIG_SSID_MAX + 1];
static int             scan_count;
static esp_timer_handle_t restart_timer;

/* --- Access point --- */

void setup_ap_ssid(char *out, size_t cap)
{
    uint8_t mac[6] = { 0 };
    (void)esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(out, cap, "munink-%02X%02X", mac[4], mac[5]);
}

/* Remember nearby networks for the form's drop-down, strongest first
 * (the scan returns them sorted), without duplicates */
static void scan_networks(void)
{
    if (esp_wifi_scan_start(NULL, true) != ESP_OK) {
        LOG_W("scan failed");
        return;
    }
    uint16_t n = SCAN_MAX * 2;
    wifi_ap_record_t *recs = calloc(n, sizeof(*recs));
    if (recs == NULL) {
        esp_wifi_clear_ap_list();
        return;
    }
    esp_wifi_scan_get_ap_records(&n, recs);

    scan_count = 0;
    for (int i = 0; i < n && scan_count < SCAN_MAX; i++) {
        const char *ssid = (const char *)recs[i].ssid;
        bool dup = (ssid[0] == '\0');                       /* hidden network */
        for (int j = 0; j < scan_count && !dup; j++) {
            dup = (strcmp(scan_ssids[j], ssid) == 0);
        }
        if (!dup) {
            snprintf(scan_ssids[scan_count++], CONFIG_SSID_MAX + 1, "%s", ssid);
        }
    }
    free(recs);
    LOG_I("%d networks nearby", scan_count);
}

static void wifi_start(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    esp_netif_create_default_wifi_sta();       /* needed to scan */

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));

    wifi_config_t ap = {
        .ap = {
            .channel        = AP_CHANNEL,
            .max_connection = AP_MAX_CLIENTS,
            .authmode       = WIFI_AUTH_OPEN,
        },
    };
    setup_ap_ssid((char *)ap.ap.ssid, sizeof(ap.ap.ssid));
    ap.ap.ssid_len = (uint8_t)strlen((char *)ap.ap.ssid);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());
    LOG_I("access point %s up, http://" SETUP_HOST "/", (char *)ap.ap.ssid);

    scan_networks();        /* before anyone joins: a scan pauses the AP briefly */
}

/* --- Page --- */

typedef struct {
    char  *buf;
    size_t len;
    bool   full;
} page_s;

static void put(page_s *p, const char *fmt, ...)
{
    if (p->full) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(p->buf + p->len, PAGE_MAX - p->len, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= PAGE_MAX - p->len) {
        p->full = true;
        return;
    }
    p->len += (size_t)n;
}

/* Escaped copy of s for HTML. Returns a static buffer, valid until the
 * next call with the same slot. */
static const char *esc(int slot, const char *s)
{
    static char out[3][CONFIG_SSID_MAX * 6 + 1];
    if (!form_html_escape(s, out[slot], sizeof(out[slot]))) {
        out[slot][0] = '\0';
    }
    return out[slot];
}

static const char *STYLE =
    "<style>"
    "body{font-family:-apple-system,system-ui,sans-serif;max-width:28em;margin:1.5em auto;padding:0 1em;color:#222}"
    "h1{font-size:1.4em}label{display:block;margin-top:1em;font-weight:600}"
    "input{width:100%;box-sizing:border-box;font-size:1.1em;padding:.5em;margin-top:.3em;border:1px solid #999;border-radius:6px}"
    "small{color:#666}button{margin-top:1.5em;width:100%;font-size:1.1em;padding:.7em;border:0;border-radius:6px;background:#222;color:#fff}"
    ".err{background:#fdecea;color:#8a1c12;padding:.7em;border-radius:6px}"
    "</style>";

/* The form. ssid and stop prefill the fields; err is shown at the top. */
static void render_form(page_s *p, const char *ssid, const char *stop, const char *err)
{
    config_s cur;
    settings_get(&cur);

    put(p, "<!DOCTYPE html><html><head><meta charset=utf-8>"
           "<meta name=viewport content='width=device-width,initial-scale=1'>"
           "<title>munink setup</title>%s</head><body><h1>Set up munink</h1>", STYLE);
    if (err != NULL) {
        put(p, "<p class=err>%s</p>", esc(0, err));
    }
    put(p, "<form method=post action=/save>");

    put(p, "<label>Wi-Fi network<input name=ssid list=nets maxlength=32 required value=\"%s\" "
           "autocomplete=off autocapitalize=none></label><datalist id=nets>", esc(0, ssid));
    for (int i = 0; i < scan_count; i++) {
        put(p, "<option value=\"%s\">", esc(1, scan_ssids[i]));
    }
    put(p, "</datalist>");

    put(p, "<label>Wi-Fi password<input name=pass type=password maxlength=64 placeholder=\"%s\"></label>",
        (cur.wifi_pass[0] != '\0') ? "Saved. Leave blank to keep it" : "Blank for an open network");

    put(p, "<label>511 API key<input name=api_key maxlength=64 autocomplete=off autocapitalize=none "
           "placeholder=\"%s\"></label><small>Free from 511.org/open-data/token</small>",
        (cur.api_key[0] != '\0') ? "Saved. Leave blank to keep it" : "Paste your token");

    put(p, "<label>Bus stop code<input name=stop inputmode=numeric maxlength=8 required value=\"%s\"></label>"
           "<small>The 5-digit number on the stop's sign, like 12345</small>", esc(2, stop));

    put(p, "<button>Save</button></form><p><small>Serial %s</small></p></body></html>", esc(0, cur.serial));
}

static esp_err_t send_page(httpd_req_t *req, page_s *p)
{
    if (p->full) {
        LOG_E("page too big");
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "page too big");
    }
    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, p->buf, (ssize_t)p->len);
}

/* --- Handlers --- */

static esp_err_t get_root(httpd_req_t *req)
{
    page_s p = { .buf = malloc(PAGE_MAX) };
    if (p.buf == NULL) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no memory");
    }
    config_s cur;
    settings_get(&cur);
    render_form(&p, cur.wifi_ssid, cur.stop_code, NULL);
    esp_err_t err = send_page(req, &p);
    free(p.buf);
    return err;
}

static void restart_cb(void *arg)
{
    (void)arg;
    mode_restart();
}

/* Read the whole POST body into buf. False if it's missing or too big. */
static bool read_body(httpd_req_t *req, char *buf, size_t cap)
{
    if (req->content_len == 0 || req->content_len >= cap) {
        return false;
    }
    size_t got = 0;
    while (got < req->content_len) {
        int n = httpd_req_recv(req, buf + got, req->content_len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (n <= 0) {
            return false;
        }
        got += (size_t)n;
    }
    buf[got] = '\0';
    return true;
}

static esp_err_t post_save(httpd_req_t *req)
{
    char *body = malloc(BODY_MAX);
    page_s p = { .buf = malloc(PAGE_MAX) };
    if (body == NULL || p.buf == NULL) {
        free(body);
        free(p.buf);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no memory");
    }

    char ssid[CONFIG_SSID_MAX + 1] = "";
    char pass[CONFIG_PASS_MAX + 1] = "";
    char key[CONFIG_API_KEY_MAX + 1] = "";
    char stop[CONFIG_STOP_CODE_MAX + 1] = "";
    const char *err = NULL;

    if (!read_body(req, body, BODY_MAX)) {
        err = "The form didn't come through. Try again.";
    } else if (!form_get(body, "ssid", ssid, sizeof(ssid))) {
        err = "Wi-Fi name is longer than 32 bytes";
    } else if (!form_get(body, "pass", pass, sizeof(pass))) {
        err = "Wi-Fi password is longer than 64 characters";
    } else if (!form_get(body, "api_key", key, sizeof(key))) {
        err = "511 API key is longer than 64 characters";
    } else if (!form_get(body, "stop", stop, sizeof(stop))) {
        err = "Stop code should be digits, like 12345";
    }

    /* Blank secret fields keep what's saved (the page never shows them).
     * A blank password on a new network means an open network. */
    config_s cur;
    settings_get(&cur);
    if (err == NULL) {
        if (pass[0] == '\0' && strcmp(ssid, cur.wifi_ssid) == 0) {
            snprintf(pass, sizeof(pass), "%s", cur.wifi_pass);
        }
        if (key[0] == '\0') {
            snprintf(key, sizeof(key), "%s", cur.api_key);
        }
    }

    /* Check everything before storing anything */
    const struct {
        config_key_t key;
        const char  *value;
    } fields[] = {
        { CONFIG_WIFI_SSID, ssid }, { CONFIG_WIFI_PASS, pass },
        { CONFIG_API_KEY, key },    { CONFIG_STOP_CODE, stop },
    };
    for (size_t i = 0; err == NULL && i < sizeof(fields) / sizeof(fields[0]); i++) {
        err = config_check(fields[i].key, fields[i].value);
    }
    for (size_t i = 0; err == NULL && i < sizeof(fields) / sizeof(fields[0]); i++) {
        (void)settings_set(fields[i].key, fields[i].value, &err);
    }

    if (err != NULL) {
        LOG_W("form rejected: %s", err);
        render_form(&p, ssid, stop, err);
    } else {
        LOG_I("saved: network %s, stop %s", ssid, stop);
        put(&p, "<!DOCTYPE html><html><head><meta charset=utf-8>"
                "<meta name=viewport content='width=device-width,initial-scale=1'>"
                "<title>munink setup</title>%s</head><body><h1>Saved</h1>"
                "<p>munink is restarting and will join <b>%s</b>. "
                "In a minute the next bus shows up on its screen.</p>"
                "<p>You can close this page and rejoin your usual Wi-Fi.</p></body></html>",
            STYLE, esc(0, ssid));
        esp_timer_start_once(restart_timer, RESTART_DELAY_US);
    }

    esp_err_t rc = send_page(req, &p);
    free(body);
    free(p.buf);
    return rc;
}

/* Anything we don't serve: send the phone to the form */
static esp_err_t redirect_404(httpd_req_t *req, httpd_err_code_t code)
{
    (void)code;
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://" SETUP_HOST "/");
    return httpd_resp_send(req, NULL, 0);
}

static void http_start(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_open_sockets = 4;           /* leaves lwIP sockets for DNS */
    cfg.lru_purge_enable = true;
    ESP_ERROR_CHECK(httpd_start(&server, &cfg));

    const httpd_uri_t root = { .uri = "/",     .method = HTTP_GET,  .handler = get_root };
    const httpd_uri_t save = { .uri = "/save", .method = HTTP_POST, .handler = post_save };
    httpd_register_uri_handler(server, &root);
    httpd_register_uri_handler(server, &save);
    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, redirect_404);
}

/* --- DNS: every A query gets our address --- */

/* Answer the query in pkt (len bytes) in place. Returns the reply length,
 * or 0 to ignore the packet. */
static size_t dns_answer(uint8_t *pkt, size_t len, uint32_t ip_be)
{
    if (len < DNS_HEADER_LEN || (pkt[2] & 0x80) != 0) {
        return 0;                                   /* short, or a response */
    }
    if (pkt[4] != 0 || pkt[5] != 1) {
        return 0;                                   /* want exactly one question */
    }

    /* Walk the name: length-prefixed labels ending in a zero byte */
    size_t i = DNS_HEADER_LEN;
    while (i < len && pkt[i] != 0) {
        if ((pkt[i] & 0xC0) != 0) {
            return 0;                               /* no compression in queries */
        }
        i += pkt[i] + 1;
    }
    if (i + 5 > len) {
        return 0;
    }
    uint16_t qtype  = (uint16_t)(pkt[i + 1] << 8 | pkt[i + 2]);
    uint16_t qclass = (uint16_t)(pkt[i + 3] << 8 | pkt[i + 4]);
    size_t end = i + 5;                             /* drop anything after the question */

    pkt[2] = 0x84 | (pkt[2] & 0x01);                /* response, authoritative, keep RD */
    pkt[3] = 0x00;                                  /* no error */
    pkt[6] = pkt[7] = 0;                            /* answers, set below */
    pkt[8] = pkt[9] = pkt[10] = pkt[11] = 0;        /* no authority or extra records */

    if (qtype != 1 || qclass != 1 || end + 16 > DNS_PACKET_MAX) {
        return end;                                 /* not IPv4: empty answer */
    }
    pkt[7] = 1;
    const uint8_t rr[] = {
        0xC0, 0x0C,                                 /* name: pointer to the question */
        0x00, 0x01, 0x00, 0x01,                     /* A, IN */
        0x00, 0x00, 0x00, DNS_TTL_S,
        0x00, 0x04,
    };
    memcpy(pkt + end, rr, sizeof(rr));
    memcpy(pkt + end + sizeof(rr), &ip_be, 4);
    return end + sizeof(rr) + 4;
}

static void dns_serve(void)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        LOG_E("dns socket failed");
        return;
    }
    struct sockaddr_in addr = {
        .sin_family      = AF_INET,
        .sin_port        = htons(DNS_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        LOG_E("dns bind failed");
        close(sock);
        return;
    }

    uint32_t ip_be = inet_addr(SETUP_HOST);
    static uint8_t pkt[DNS_PACKET_MAX];
    for (;;) {
        struct sockaddr_in from;
        socklen_t from_len = sizeof(from);
        int n = recvfrom(sock, pkt, sizeof(pkt), 0, (struct sockaddr *)&from, &from_len);
        if (n <= 0) {
            continue;
        }
        size_t reply = dns_answer(pkt, (size_t)n, ip_be);
        if (reply > 0) {
            sendto(sock, pkt, reply, 0, (struct sockaddr *)&from, from_len);
        }
    }
}

/* --- Task --- */

static void initialize(void)
{
    const esp_timer_create_args_t args = { .callback = restart_cb, .name = "setup_restart" };
    ESP_ERROR_CHECK(esp_timer_create(&args, &restart_timer));
}

void task_setup(void *arg)
{
    (void)arg;

    initialize();
    task_sync();

    led_blink(LED_SETUP_MS);
    wifi_start();
    http_start();
    dns_serve();                        /* runs forever; saving restarts the chip */

    vTaskDelete(NULL);
}
