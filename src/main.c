/* main.c - command line options */
#define _GNU_SOURCE
#include "events.h"
#include "game.h"
#include "server.h"

#include <errno.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char *prog)
{
    printf("Usage:\n"
           "  %s --web [--port 8080]            open the game in a browser\n"
           "  %s [-n players] [-m safe|race]    play in the terminal\n"
           "  %s --compare [games]              safe vs race, many fast games\n\n"
           "Options:\n"
           "  -n, --players N    %d to %d (default 5)\n"
           "  -m, --mode MODE    safe = semaphore + mutex, race = no locks\n"
           "  -s, --speed X      delay multiplier, 0.1 = ten times faster\n"
           "  -h, --help         show this text\n",
           prog, prog, prog, MIN_PLAYERS, MAX_PLAYERS);
}

static long parse_int(const char *text, long low, long high, const char *what)
{
    char *end;
    errno = 0;
    long v = strtol(text, &end, 10);
    if (errno || *end || end == text || v < low || v > high) {
        fprintf(stderr, "%s must be a number from %ld to %ld\n", what, low, high);
        exit(EXIT_FAILURE);
    }
    return v;
}

static void compare(int games, int players)
{
    events_init(SINK_NONE);
    printf("%d games with %d players in each mode\n\n", games, players);
    printf("%-22s %8s %14s %14s\n", "Mode", "Rounds", "Broken rounds", "Fair winners");
    for (int m = MODE_SAFE; m <= MODE_RACE; m++) {
        int rounds = 0, broken = 0, winners = 0;
        for (int i = 0; i < games; i++) {
            Game g;
            GameResult r;
            game_init(&g, (GameConfig){ players, (Mode)m, 0.002 });
            game_run(&g, &r);
            game_destroy(&g);
            rounds += r.rounds;
            broken += r.broken_rounds;
            winners += r.winner >= 0;
        }
        printf("%-22s %8d %14d %10d/%d\n",
               m == MODE_SAFE ? "semaphore + mutex" : "no locks",
               rounds, broken, winners, games);
        fflush(stdout);
    }
}

int main(int argc, char **argv)
{
    GameConfig cfg = { .players = 5, .mode = MODE_SAFE, .speed = 1.0 };
    int web = 0, port = 8080, games = 0;

    static const struct option opts[] = {
        { "players", required_argument, 0, 'n' },
        { "mode",    required_argument, 0, 'm' },
        { "speed",   required_argument, 0, 's' },
        { "web",     no_argument,       0, 'w' },
        { "port",    required_argument, 0, 'p' },
        { "compare", optional_argument, 0, 'c' },
        { "help",    no_argument,       0, 'h' },
        { 0, 0, 0, 0 }
    };
    int c;
    while ((c = getopt_long(argc, argv, "n:m:s:wp:h", opts, NULL)) != -1) {
        switch (c) {
        case 'n': cfg.players = (int)parse_int(optarg, MIN_PLAYERS, MAX_PLAYERS, "players"); break;
        case 'p': port = (int)parse_int(optarg, 1, 65535, "port"); break;
        case 'w': web = 1; break;
        case 'c': games = 100; break;
        case 's':
            cfg.speed = atof(optarg);
            if (!(cfg.speed > 0 && cfg.speed <= 10)) {
                fprintf(stderr, "speed must be above 0 and at most 10\n");
                return EXIT_FAILURE;
            }
            break;
        case 'm':
            if (strcmp(optarg, "safe") == 0)      cfg.mode = MODE_SAFE;
            else if (strcmp(optarg, "race") == 0) cfg.mode = MODE_RACE;
            else { fprintf(stderr, "mode must be safe or race\n"); return EXIT_FAILURE; }
            break;
        case 'h': usage(argv[0]); return EXIT_SUCCESS;
        default:  usage(argv[0]); return EXIT_FAILURE;
        }
    }
    if (games && optind < argc)
        games = (int)parse_int(argv[optind], 1, 100000, "games");

    if (web) {
        events_init(SINK_LOG);
        return server_run(port);
    }
    if (games) {
        compare(games, cfg.players);
        return EXIT_SUCCESS;
    }

    Game g;
    GameResult r;
    events_init(SINK_TERMINAL);
    if (game_init(&g, cfg) != 0)
        return EXIT_FAILURE;
    game_run(&g, &r);
    game_destroy(&g);
    return EXIT_SUCCESS;
}
