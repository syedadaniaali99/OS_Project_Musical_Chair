/*
 * game.h - the Musical Chairs engine
 *
 * Every player is a real POSIX thread. The thread that calls game_run()
 * is the emcee: it plays the music, stops it, checks the chairs and
 * sends the loser home.
 */
#ifndef GAME_H
#define GAME_H

#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <sys/types.h>

#define MIN_PLAYERS 2
#define MAX_PLAYERS 32
#define MAX_BROKEN_ROUNDS 3   /* the no-locks game gives up after this many */
#define EMPTY (-1)

typedef enum {
    MODE_SAFE,                /* semaphore + mutex protect the chairs     */
    MODE_RACE                 /* the same steps with the protection removed */
} Mode;

typedef struct {
    int    players;
    Mode   mode;
    double speed;             /* delay multiplier: 1 = watchable, 0.01 = fast */
} GameConfig;

typedef struct {
    int winner;               /* player id, or -1 if there is no fair winner */
    int rounds;
    int broken_rounds;        /* rounds where one chair held 2+ players      */
} GameResult;

/* One chair. `lock` protects `occupant`. */
typedef struct {
    pthread_mutex_t lock;
    atomic_int      occupant; /* player id or EMPTY                         */
    atomic_int      sitters;  /* counted only so the emcee can audit a round */
} Chair;

typedef enum { PHASE_IDLE, PHASE_MUSIC, PHASE_GRAB } Phase;

typedef struct Game Game;

typedef struct {
    int          id;
    pthread_t    thread;
    bool         alive;       /* protected by Game.lock */
    bool         counted;     /* the emcee has already removed this player */
    unsigned int seed;        /* private random state, so rand_r() is safe */
    Game        *game;
} Player;

struct Game {
    GameConfig      cfg;

    /* Monitor: `lock` protects every field in this block. */
    pthread_mutex_t lock;
    pthread_cond_t  phase_changed;   /* emcee   -> players               */
    pthread_cond_t  all_reported;    /* players -> emcee (round barrier) */
    pthread_cond_t  stop_request;    /* audience button -> emcee         */
    Phase           phase;
    int             round;
    int             alive;
    int             reported;
    bool            stop_now;
    bool            over;
    bool            abort;

    sem_t           free_chairs;     /* counting semaphore = empty chairs */
    int             chair_count;
    Chair           chairs[MAX_PLAYERS];
    Player          players[MAX_PLAYERS];
};

/* Set up, play and clean up one complete game. Blocks until it ends. */
int  game_init(Game *g, GameConfig cfg);
void game_run(Game *g, GameResult *result);
void game_destroy(Game *g);

/* Safe to call from another thread while game_run() is working. */
void game_stop_music(Game *g);
void game_abort(Game *g);

/* The unique function of this project: returns the chair number, or -1. */
int  claim_chair(Player *p);

const char *player_name(int id);

#endif
