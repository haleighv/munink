/*
 * cli.c
 *
 * Command line core. See cli.h.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#include "cli.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define KEY_CTRL_C  0x03
#define KEY_BS      0x08
#define KEY_ESC     0x1b
#define KEY_DEL     0x7f

/* Escape sequence states: ESC, then '[' (CSI), then a final byte 0x40-0x7e */
enum { ESC_NONE = 0, ESC_START, ESC_CSI };

static void out(cli_s *cli, const char *s)
{
    cli->write(s, strlen(s));
}

void cli_init(cli_s *cli, const cli_table_s *root, cli_level_t level,
              cli_write_fn_t write, const char *prompt)
{
    memset(cli, 0, sizeof(*cli));
    cli->root = root;
    cli->level = level;
    cli->write = write;
    cli->prompt = prompt;
    cli->hist_pos = -1;
}

cli_level_t cli_get_level(const cli_s *cli)
{
    return cli->level;
}

void cli_set_level(cli_s *cli, cli_level_t level)
{
    if (level < CLI_LEVEL_COUNT) {
        cli->level = level;
    }
}

const char *cli_level_name(cli_level_t level)
{
    static const char *const names[CLI_LEVEL_COUNT] = {
        [CLI_LEVEL_USER] = "user",
        [CLI_LEVEL_DIAG] = "diag",
        [CLI_LEVEL_DEV]  = "dev",
    };
    return (level < CLI_LEVEL_COUNT) ? names[level] : "?";
}

void cli_prompt(cli_s *cli)
{
    if (cli->prompt != NULL) {
        out(cli, cli->prompt);
    }
}

void cli_printf(cli_s *cli, const char *fmt, ...)
{
    char buf[CLI_PRINTF_MAX];
    va_list ap;

    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    if (n > 0) {
        size_t len = ((size_t)n < sizeof(buf)) ? (size_t)n : sizeof(buf) - 1;
        cli->write(buf, len);
    }
}

/* A row in table that the current level can see, or NULL */
static const cli_cmd_s *find_cmd(const cli_s *cli, const cli_table_s *table, const char *name)
{
    if (table == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < table->count; i++) {
        const cli_cmd_s *c = &table->cmds[i];
        if (c->level <= cli->level && strcmp(c->name, name) == 0) {
            return c;
        }
    }
    return NULL;
}

#define HELP_NAME   "?"
#define HELP_TEXT   "list commands, or '? <cmd>'"

/* Prints a table's visible rows alphabetically without sorting it: each
 * pass prints the smallest name that's bigger than the last one printed.
 * O(n^2), fine for tables of a few dozen rows. At the root "?" takes part
 * in the ordering like any other command. Groups get a " >" mark. */
static void list_table(cli_s *cli, const cli_table_s *table, bool with_help)
{
    const char *prev = NULL;

    for (;;) {
        const cli_cmd_s *pick = NULL;
        const char *name = NULL;

        if (with_help && (prev == NULL || strcmp(HELP_NAME, prev) > 0)) {
            name = HELP_NAME;
        }
        for (size_t i = 0; i < table->count; i++) {
            const cli_cmd_s *c = &table->cmds[i];
            if (c->level > cli->level) {
                continue;
            }
            if ((prev == NULL || strcmp(c->name, prev) > 0) &&
                (name == NULL || strcmp(c->name, name) < 0)) {
                name = c->name;
                pick = c;
            }
        }
        if (name == NULL) {
            break;
        }
        if (pick == NULL) {
            cli_printf(cli, "  %-12s %s\r\n", HELP_NAME, HELP_TEXT);
        } else {
            char label[24];
            snprintf(label, sizeof(label), "%s%s", pick->name, (pick->sub != NULL) ? " >" : "");
            cli_printf(cli, "  %-12s %s\r\n", label, pick->help);
        }
        prev = name;
    }
}

/* "?" lists the root. "? a b" walks the tables: a group lists its rows, a
 * command prints its usage. */
static cli_status_t cmd_help(cli_s *cli, int argc, char **argv)
{
    if (argc < 2) {
        list_table(cli, cli->root, true);
        return CLI_OK;
    }

    const cli_table_s *table = cli->root;
    const cli_cmd_s *cmd = NULL;
    for (int i = 1; i < argc; i++) {
        cmd = find_cmd(cli, table, argv[i]);
        if (cmd == NULL) {
            cli_printf(cli, "unknown command: %s\r\n", argv[i]);
            return CLI_ERR_UNKNOWN;
        }
        table = cmd->sub;
        if (table == NULL && i + 1 < argc) {
            cli_printf(cli, "%s has no sub-commands\r\n", cmd->name);
            return CLI_ERR_UNKNOWN;
        }
    }

    cli_printf(cli, "usage: %s\r\n  %s\r\n", cmd->usage, cmd->help);
    if (cmd->sub != NULL) {
        list_table(cli, cmd->sub, false);
    }
    return CLI_OK;
}

/* Find the deepest row that argv names and run it. argv[0] is in table. */
static cli_status_t dispatch(cli_s *cli, const cli_table_s *table, int argc, char **argv)
{
    const cli_cmd_s *cmd = find_cmd(cli, table, argv[0]);
    if (cmd == NULL) {
        cli_printf(cli, "unknown command: %s (try '?')\r\n", argv[0]);
        return CLI_ERR_UNKNOWN;
    }

    /* A sub-command match goes deeper; otherwise this row handles it */
    if (cmd->sub != NULL && argc >= 2 && find_cmd(cli, cmd->sub, argv[1]) != NULL) {
        return dispatch(cli, cmd->sub, argc - 1, argv + 1);
    }

    if (cmd->fn == NULL) {
        /* A group with no handler of its own: say what's in it */
        if (argc >= 2) {
            cli_printf(cli, "unknown command: %s %s\r\n", cmd->name, argv[1]);
        }
        cli_printf(cli, "usage: %s\r\n", cmd->usage);
        list_table(cli, cmd->sub, false);
        return (argc >= 2) ? CLI_ERR_UNKNOWN : CLI_OK;
    }

    cli_status_t rc = cmd->fn(cli, argc, argv);
    if (rc == CLI_ERR_ARGS) {
        cli_printf(cli, "usage: %s\r\n", cmd->usage);
    }
    return rc;
}

cli_status_t cli_execute(cli_s *cli, char *line)
{
    char *argv[CLI_ARGV_MAX];
    int argc = 0;
    char *p = line;

    /* Split on spaces/tabs in place */
    for (;;) {
        while (*p == ' ' || *p == '\t') {
            *p++ = '\0';
        }
        if (*p == '\0') {
            break;
        }
        if (argc == CLI_ARGV_MAX) {
            out(cli, "too many arguments\r\n");
            return CLI_ERR_TOO_MANY;
        }
        argv[argc++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t') {
            p++;
        }
    }

    if (argc == 0) {
        return CLI_EMPTY;
    }

    if (strcmp(argv[0], HELP_NAME) == 0) {
        return cmd_help(cli, argc, argv);
    }
    return dispatch(cli, cli->root, argc, argv);
}

/* --- History --- */

/* Save a finished line as the newest entry. Skips blanks and repeats. */
static void history_add(cli_s *cli, const char *line)
{
    if (line[strspn(line, " \t")] == '\0') {
        return;     /* blank or only spaces */
    }
    if (cli->hist_count > 0 && strcmp(cli->history[0], line) == 0) {
        return;
    }
    for (int i = CLI_HISTORY_DEPTH - 1; i > 0; i--) {
        memcpy(cli->history[i], cli->history[i - 1], sizeof(cli->history[i]));
    }
    strncpy(cli->history[0], line, CLI_LINE_MAX);
    cli->history[0][CLI_LINE_MAX] = '\0';
    if (cli->hist_count < CLI_HISTORY_DEPTH) {
        cli->hist_count++;
    }
}

/* Replace the line being edited and redraw it. One write: return to
 * column 0, clear to end of line (ANSI ESC [K), prompt, line. */
static void line_replace(cli_s *cli, const char *text)
{
    strncpy(cli->line, text, CLI_LINE_MAX);
    cli->line[CLI_LINE_MAX] = '\0';
    cli->len = strlen(cli->line);
    cli_printf(cli, "\r\x1b[K%s%s", (cli->prompt != NULL) ? cli->prompt : "", cli->line);
}

static void history_up(cli_s *cli)
{
    if (cli->hist_pos + 1 >= cli->hist_count) {
        return;     /* already at the oldest */
    }
    if (cli->hist_pos < 0) {
        cli->line[cli->len] = '\0';
        memcpy(cli->saved, cli->line, sizeof(cli->saved));
    }
    cli->hist_pos++;
    line_replace(cli, cli->history[cli->hist_pos]);
}

static void history_down(cli_s *cli)
{
    if (cli->hist_pos < 0) {
        return;     /* not browsing */
    }
    cli->hist_pos--;
    line_replace(cli, (cli->hist_pos < 0) ? cli->saved : cli->history[cli->hist_pos]);
}

/* --- Input --- */

void cli_input(cli_s *cli, char c)
{
    /* Escape sequences: up/down arrows (ESC [ A / ESC [ B) browse history,
     * everything else is swallowed */
    if (cli->esc == ESC_START) {
        cli->esc = (c == '[') ? ESC_CSI : ESC_NONE;
        return;
    }
    if (cli->esc == ESC_CSI) {
        if (c >= 0x40 && c <= 0x7e) {
            cli->esc = ESC_NONE;
            if (c == 'A') {
                history_up(cli);
            } else if (c == 'B') {
                history_down(cli);
            }
        }
        return;
    }

    /* LF right after CR is the second half of CRLF */
    if (c == '\n' && cli->last_cr) {
        cli->last_cr = false;
        return;
    }
    cli->last_cr = (c == '\r');

    switch (c) {
    case '\r':
    case '\n':
        out(cli, "\r\n");
        cli->line[cli->len] = '\0';
        history_add(cli, cli->line);        /* before execute splits the line */
        (void)cli_execute(cli, cli->line);
        cli->len = 0;
        cli->hist_pos = -1;
        cli_prompt(cli);
        break;

    case KEY_BS:
    case KEY_DEL:
        if (cli->len > 0) {
            cli->len--;
            out(cli, "\b \b");
        }
        break;

    case KEY_CTRL_C:
        cli->len = 0;
        cli->hist_pos = -1;
        out(cli, "^C\r\n");
        cli_prompt(cli);
        break;

    case KEY_ESC:
        cli->esc = ESC_START;
        break;

    default:
        /* Printable only; the rest of the line is ignored once full */
        if (c >= 0x20 && c < 0x7f && cli->len < CLI_LINE_MAX) {
            cli->line[cli->len++] = c;
            cli->write(&c, 1);
        }
        break;
    }
}
