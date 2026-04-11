#pragma once
#include <stdio.h>
#include <string.h>

/*
 * Extensible subcommand dispatch table.
 *
 * Usage:
 *   static const subcmd_t my_subcmds[] = {
 *       { "stats",  cmd_stats,  "Show statistics" },
 *       { "send",   cmd_send,   "Send a frame: send <id_hex> <data_hex>" },
 *       { NULL, NULL, NULL }   // sentinel
 *   };
 *
 *   static int cmd_my_top(int argc, char **argv) {
 *       return subcmd_dispatch(my_subcmds, "mytop", argc, argv);
 *   }
 *
 * Adding a new subcommand = one table row, zero existing code touched.
 */

typedef struct {
    const char *name;
    int (*fn)(int argc, char **argv);
    const char *help;
} subcmd_t;

static inline void subcmd_print_help(const subcmd_t *table, const char *top)
{
    printf("Usage: %s <subcommand> [args]\nSubcommands:\n", top);
    for (const subcmd_t *s = table; s->name; s++) {
        printf("  %-16s %s\n", s->name, s->help ? s->help : "");
    }
}

static inline int subcmd_dispatch(const subcmd_t *table, const char *top,
                                   int argc, char **argv)
{
    if (argc < 2 ||
        strcmp(argv[1], "?")    == 0 ||
        strcmp(argv[1], "help") == 0)
    {
        subcmd_print_help(table, top);
        return 0;
    }

    for (const subcmd_t *s = table; s->name; s++) {
        if (strcmp(argv[1], s->name) == 0) {
            /* shift argv so the subcommand becomes argv[0] */
            return s->fn(argc - 1, argv + 1);
        }
    }

    printf("%s: unknown subcommand '%s'\n", top, argv[1]);
    printf("Try '%s ?' for list\n", top);
    return 1;
}
