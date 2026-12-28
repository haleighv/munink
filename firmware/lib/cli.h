/*
 * cli.h
 *
 * Small command line: line editing, argv splitting, and dispatch through a
 * command table. Portable (no HAL, no RTOS) so it's built on the host for
 * unit tests. The board side feeds it bytes and gives it a write function.
 *
 * Notes:
 * - Feed every received byte to cli_input(). Enter (CR, LF, or CRLF) runs
 *   the line.
 * - Editing: backspace/delete, Ctrl-C clears the line. Up/down arrows step
 *   through the last CLI_HISTORY_DEPTH lines. Other escape sequences are
 *   ignored. No quoting: args split on spaces/tabs.
 * - Commands live in tables. A row can carry a sub-table, so commands
 *   group by module ("flash coredump erase"), like a Zephyr shell. A group
 *   row may also have its own handler, which runs when no sub-command
 *   matches ("bus" shows, "bus fetch" fetches).
 * - Every row has a level. The CLI runs at one level at a time and only
 *   sees rows at or below it; the rest behave as unknown commands, so a
 *   locked console doesn't reveal what's hidden.
 * - "?" is built in and lists what's visible, alphabetically, with groups
 *   marked " >". "? <cmd> [sub...]" shows a command's usage or a group's
 *   sub-commands.
 * - Not thread-safe. One cli_s per input stream, used from one task.
 *
 * Author: Haleigh (haleighv)
 * Copyright (c) 2026 haleighv
 * SPDX-License-Identifier: MIT
 */
#ifndef CLI_H
#define CLI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CLI_LINE_MAX    128     /* chars per line, extra input is ignored (fits a Wi-Fi password) */
#define CLI_ARGV_MAX    8       /* args per line, including the command */
#define CLI_PRINTF_MAX  128     /* longest single cli_printf() output */
#define CLI_HISTORY_DEPTH 2     /* lines kept for up/down arrows */

/* Command return codes. Commands return CLI_OK or CLI_ERR_ARGS. */
typedef enum {
    CLI_OK          =  0,
    CLI_ERR_ARGS    = -1,       /* bad args: cli prints the usage line */
    CLI_ERR_UNKNOWN = -2,       /* no such command */
    CLI_ERR_TOO_MANY = -3,      /* more than CLI_ARGV_MAX args */
    CLI_EMPTY       = -4        /* blank line, nothing run */
} cli_status_t;

/* Who can run a row. The CLI starts at one of these (cli_init) and
 * cli_set_level() moves it, for example after "unlock". */
typedef enum {
    CLI_LEVEL_USER = 0,         /* a locked device: status and setup only */
    CLI_LEVEL_DIAG,             /* diagnostics: logs, core dumps, sensors */
    CLI_LEVEL_DEV,              /* everything, on dev builds */
    CLI_LEVEL_COUNT
} cli_level_t;

typedef struct cli cli_s;
typedef struct cli_table cli_table_s;

typedef cli_status_t (*cli_cmd_fn_t)(cli_s *cli, int argc, char **argv);
typedef void (*cli_write_fn_t)(const char *s, size_t len);

/* One row. A handler gets argv starting at its own name, so in
 * "flash coredump erase" the coredump handler sees argv[0] "coredump". */
typedef struct {
    const char        *name;    /* what you type */
    const char        *usage;   /* full path, e.g. "flash coredump [erase]" */
    const char        *help;    /* one line for "?" */
    cli_cmd_fn_t       fn;      /* NULL for a group that only lists its rows */
    const cli_table_s *sub;     /* NULL for a plain command */
    cli_level_t        level;   /* lowest level that sees this row */
} cli_cmd_s;

struct cli_table {
    const cli_cmd_s *cmds;
    size_t           count;
};

/* Rows, aligned like a table:
 *   CLI_CMD("reset", "sys reset", "software reset", cmd_reset, CLI_LEVEL_USER),
 *   CLI_GROUP("sys", "system info and control", &sys_table, NULL, CLI_LEVEL_USER),
 * and a table from an array of rows: CLI_TABLE(sys_cmds). */
#define CLI_CMD(name, usage, help, fn, level)   { (name), (usage), (help), (fn), NULL, (level) }
#define CLI_GROUP(name, help, sub, fn, level)   { name, name " <cmd>", (help), (fn), (sub), (level) }
#define CLI_TABLE(rows)                         { (rows), sizeof(rows) / sizeof((rows)[0]) }

/* State, set up by cli_init(). Fields are private. */
struct cli {
    const cli_table_s *root;
    cli_level_t      level;
    cli_write_fn_t   write;
    const char      *prompt;
    char             line[CLI_LINE_MAX + 1];
    size_t           len;
    uint8_t          esc;       /* escape sequence state */
    bool             last_cr;   /* swallow the LF of a CRLF */

    /* History: [0] is the newest. hist_pos -1 means editing a new line;
     * saved holds that line while browsing so down-arrow can return to it. */
    char             history[CLI_HISTORY_DEPTH][CLI_LINE_MAX + 1];
    uint8_t          hist_count;
    int8_t           hist_pos;
    char             saved[CLI_LINE_MAX + 1];
};

/* root (and every table under it) must stay valid (static). prompt may
 * be NULL for none. */
void cli_init(cli_s *cli, const cli_table_s *root, cli_level_t level,
              cli_write_fn_t write, const char *prompt);

/* Current level, and change it */
cli_level_t cli_get_level(const cli_s *cli);
void        cli_set_level(cli_s *cli, cli_level_t level);

/* "user", "diag", "dev" */
const char *cli_level_name(cli_level_t level);

/* Feed one received byte. Echoes, edits, and runs the line on Enter. */
void cli_input(cli_s *cli, char c);

/* Split and run one line. line is modified (split in place). Used by
 * cli_input(); also handy for tests and for running commands from code. */
cli_status_t cli_execute(cli_s *cli, char *line);

/* Print the prompt */
void cli_prompt(cli_s *cli);

/* Output for command handlers. Truncated at CLI_PRINTF_MAX. */
void cli_printf(cli_s *cli, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));

#ifdef __cplusplus
}
#endif

#endif /* CLI_H */
