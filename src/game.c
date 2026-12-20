/* game.c - player threads, the emcee, and claim_chair() */
#define _GNU_SOURCE
#include "game.h"
#include "events.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <time.h>
#include <unistd.h>

static const char *NAMES[] = {
    "Bunny", "Bear", "Kitty", "Froggy", "Chick", "Piggy", "Panda", "Koala"
};

const char *player_name(int id)
{
    static _Thread_local char extra[32];
    if (id < (int)(sizeof NAMES / sizeof *NAMES))
        return NAMES[id];
    snprintf(extra, sizeof extra, "Player%d", id + 1);
    return extra;
}

/* ---------- small helpers ---------- */

static void nap(const Game *g, int ms)
{
    long ns = (long)(ms * g->cfg.speed * 1e6);
    struct timespec t = { ns / 1000000000L, ns % 1000000000L };
    nanosleep(&t, NULL);
}

static int random_between(Player *p, int low, int high)
{
    return low + rand_r(&p->seed) % (high - low + 1);
}

/* ---------- claiming a chair ---------- */

/* The gap between "this chair looks empty" and "I am sitting on it".
 * It is the same in both modes, so the locks are the only difference. */
#define GAP_MS 420

static void sit_down(Player *p, Chair *c)
{
    atomic_store(&c->occupant, p->id);
    atomic_fetch_add(&c->sitters, 1);
}

static int claim_with_locks(Player *p)
{
    Game *g = p->game;
    int n = g->chair_count;

    /* Step 1: the semaphore counts empty chairs. If it is 0, this player
     * lost. sem_trywait() returns at once; sem_wait() would sleep forever. */
    if (sem_trywait(&g->free_chairs) != 0) {
        emit(EV_SEM_FAIL, p->id, -1, 0, 0);
        return -1;
    }
    emit(EV_SEM_TAKE, p->id, -1, 0, 0);

    /* Step 2: there is a chair for us. Find it, one mutex at a time. */
    int start = random_between(p, 0, n - 1);
    for (int k = 0; k < n; k++) {
        int i = (start + k) % n;
        Chair *c = &g->chairs[i];

        if (pthread_mutex_trylock(&c->lock) != 0) {
            emit(EV_BLOCKED, p->id, i, 0, 0);
            pthread_mutex_lock(&c->lock);
        }
        /* ---- critical section: check and sit are one step ---- */
        emit(EV_LOCK, p->id, i, 0, 0);
        bool mine = atomic_load(&c->occupant) == EMPTY;
        if (mine) {
            nap(g, GAP_MS);
            sit_down(p, c);
            emit(EV_SIT, p->id, i, 0, 0);
        } else {
            emit(EV_TAKEN, p->id, i, 0, 0);
        }
        pthread_mutex_unlock(&c->lock);
        /* ---- end of critical section ---- */

        if (mine)
            return i;
        nap(g, 160);
    }
    return -1;   /* impossible: permits never exceed empty chairs */
}

static int claim_without_locks(Player *p)
{
    Game *g = p->game;
    int n = g->chair_count;
    int start = random_between(p, 0, n - 1);

    for (int k = 0; k < n; k++) {
        int i = (start + k) % n;
        Chair *c = &g->chairs[i];

        emit(EV_LOOK, p->id, i, 0, 0);
        if (atomic_load(&c->occupant) == EMPTY) {
            nap(g, GAP_MS);          /* another player can look here now */
            sit_down(p, c);          /* BUG: the chair may be taken by now */
            emit(EV_SIT, p->id, i, 0, 0);
            return i;
        }
        emit(EV_TAKEN, p->id, i, 0, 0);
        nap(g, 160);
    }
    return -1;
}

int claim_chair(Player *p)
{
    return p->game->cfg.mode == MODE_SAFE ? claim_with_locks(p)
                                          : claim_without_locks(p);
}

/* ---------- player thread ---------- */

static void *player_main(void *arg)
{
    Player *p = arg;
    Game *g = p->game;
    int my_round = 0;

    emit(EV_THREAD_START, p->id, -1, 0, 0);

    for (;;) {
        /* Sleep until the emcee starts a round we have not played yet. */
        pthread_mutex_lock(&g->lock);
        emit(EV_WAIT, p->id, -1, 1, 0);
        while (g->round == my_round && !g->over)
            pthread_cond_wait(&g->phase_changed, &g->lock);
        if (g->over) {
            pthread_mutex_unlock(&g->lock);
            return NULL;
        }
        my_round = g->round;

        /* Dance until the music stops. */
        while (g->phase != PHASE_GRAB)
            pthread_cond_wait(&g->phase_changed, &g->lock);
        pthread_mutex_unlock(&g->lock);

        nap(g, random_between(p, 60, 800));     /* reaction time */
        int chair = claim_chair(p);
        if (chair < 0)
            emit(EV_OUT, p->id, -1, 0, 0);

        /* Round barrier: the last player to report wakes the emcee. */
        pthread_mutex_lock(&g->lock);
        if (chair < 0)
            p->alive = false;
        if (++g->reported == g->alive)
            pthread_cond_signal(&g->all_reported);
        pthread_mutex_unlock(&g->lock);

        if (chair < 0)
            return NULL;                        /* thread ends here */
    }
}

/* ---------- emcee ---------- */

static void set_up_chairs(Game *g)
{
    for (int i = 0; i < g->chair_count; i++) {
        atomic_store(&g->chairs[i].occupant, EMPTY);
        atomic_store(&g->chairs[i].sitters, 0);
    }
    if (g->cfg.mode == MODE_SAFE) {
        while (sem_trywait(&g->free_chairs) == 0)
            ;                                   /* drain to 0 */
        for (int i = 0; i < g->chair_count; i++)
            sem_post(&g->free_chairs);
        emit(EV_SEM_SET, -1, -1, g->chair_count, 0);
    }
}

/* Sleep for `ms`, but wake early on a reset, or (if the music is playing)
 * when the audience presses Stop. Returns with g->lock held. */
static void emcee_wait(Game *g, double ms, bool until_stop)
{
    ms *= g->cfg.speed;
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    long long ns = until.tv_nsec + (long long)(ms * 1e6);
    until.tv_sec += ns / 1000000000LL;
    until.tv_nsec = ns % 1000000000LL;

    pthread_mutex_lock(&g->lock);
    while (!g->abort && !(until_stop && g->stop_now)) {
        if (pthread_cond_timedwait(&g->stop_request, &g->lock, &until) == ETIMEDOUT)
            break;
    }
}

static void emcee_pause(Game *g, double ms)
{
    emcee_wait(g, ms, false);
    pthread_mutex_unlock(&g->lock);
}

static double random_music_ms(void)
{
    unsigned int r;
    if (getrandom(&r, sizeof r, 0) != sizeof r)
        r = (unsigned int)time(NULL);
    return 4000 + r % 3000;
}

static int count_shared_chairs(Game *g)
{
    int shared = 0;
    for (int i = 0; i < g->chair_count; i++) {
        int n = atomic_load(&g->chairs[i].sitters);
        if (n > 1) {
            emit(EV_RACE, -1, i, n, 0);
            shared++;
        }
    }
    return shared;
}

/* Join every thread in `done`, so no zombie threads are left. */
static void join_players(Game *g, const bool done[])
{
    for (int i = 0; i < g->cfg.players; i++) {
        if (done[i]) {
            pthread_join(g->players[i].thread, NULL);
            emit(EV_JOIN, i, -1, 0, 0);
        }
    }
}

void game_run(Game *g, GameResult *res)
{
    *res = (GameResult){ .winner = -1 };
    emit(EV_GAME_START, -1, -1, g->cfg.players, g->cfg.mode);

    int created = 0;
    for (; created < g->cfg.players; created++) {
        Player *p = &g->players[created];
        if (pthread_create(&p->thread, NULL, player_main, p) != 0) {
            perror("pthread_create");
            break;
        }
        char name[16];
        snprintf(name, sizeof name, "%.15s", player_name(created));
        pthread_setname_np(p->thread, name);    /* visible in ps -T and top -H */
    }
    if (created < g->cfg.players)
        game_abort(g);
    emcee_pause(g, 1500);

    while (g->alive > 1 && res->broken_rounds < MAX_BROKEN_ROUNDS) {
        set_up_chairs(g);

        pthread_mutex_lock(&g->lock);
        if (g->abort) {
            pthread_mutex_unlock(&g->lock);
            break;
        }
        g->phase = PHASE_MUSIC;
        g->round++;
        g->reported = 0;
        g->stop_now = false;
        emit(EV_MUSIC_ON, -1, -1, g->round, g->chair_count);
        pthread_cond_broadcast(&g->phase_changed);
        pthread_mutex_unlock(&g->lock);

        emcee_wait(g, random_music_ms(), true); /* returns holding g->lock */
        g->phase = PHASE_GRAB;
        emit(EV_MUSIC_OFF, -1, -1, g->round, 0);
        pthread_cond_broadcast(&g->phase_changed);

        while (g->reported < g->alive)          /* round barrier */
            pthread_cond_wait(&g->all_reported, &g->lock);

        bool lost[MAX_PLAYERS] = { false };
        int losers = 0;
        for (int i = 0; i < g->cfg.players; i++) {
            Player *p = &g->players[i];
            if (!p->alive && !p->counted) {     /* lost in this round */
                p->counted = true;
                lost[i] = true;
                losers++;
            }
        }
        g->alive -= losers;
        pthread_mutex_unlock(&g->lock);

        join_players(g, lost);
        res->rounds++;
        if (count_shared_chairs(g) > 0)
            res->broken_rounds++;
        emit(EV_ROUND_END, -1, -1, g->round, g->alive);
        g->chair_count -= losers;               /* take one chair away */
        emcee_pause(g, 2600);
    }

    /* Wake everybody who is left, then join them. */
    bool rest[MAX_PLAYERS] = { false };
    int last = -1;
    pthread_mutex_lock(&g->lock);
    g->over = true;
    bool aborted = g->abort;
    for (int i = 0; i < created; i++) {
        if (g->players[i].alive) {
            rest[i] = true;
            last = i;
        }
    }
    pthread_cond_broadcast(&g->phase_changed);
    pthread_mutex_unlock(&g->lock);
    join_players(g, rest);

    if (aborted) {
        emit(EV_ABORT, -1, -1, 0, 0);
    } else if (g->alive == 1 && res->broken_rounds == 0) {
        res->winner = last;
        emit(EV_WINNER, last, -1, res->rounds, 0);
    } else {
        emit(EV_RUINED, -1, -1, res->broken_rounds, 0);
    }
}

/* ---------- set up and clean up ---------- */

int game_init(Game *g, GameConfig cfg)
{
    if (cfg.players < MIN_PLAYERS || cfg.players > MAX_PLAYERS)
        return -1;

    memset(g, 0, sizeof *g);
    g->cfg = cfg;
    g->alive = cfg.players;
    g->chair_count = cfg.players - 1;
    pthread_mutex_init(&g->lock, NULL);
    pthread_cond_init(&g->phase_changed, NULL);
    pthread_cond_init(&g->all_reported, NULL);
    pthread_cond_init(&g->stop_request, NULL);
    sem_init(&g->free_chairs, 0, 0);

    for (int i = 0; i < cfg.players; i++) {
        Player *p = &g->players[i];
        p->id = i;
        p->alive = true;
        p->game = g;
        if (getrandom(&p->seed, sizeof p->seed, 0) != sizeof p->seed)
            p->seed = (unsigned int)time(NULL) + i * 7919u;
        pthread_mutex_init(&g->chairs[i].lock, NULL);
    }
    return 0;
}

void game_destroy(Game *g)
{
    for (int i = 0; i < g->cfg.players; i++)
        pthread_mutex_destroy(&g->chairs[i].lock);
    sem_destroy(&g->free_chairs);
    pthread_cond_destroy(&g->stop_request);
    pthread_cond_destroy(&g->all_reported);
    pthread_cond_destroy(&g->phase_changed);
    pthread_mutex_destroy(&g->lock);
}

void game_stop_music(Game *g)
{
    pthread_mutex_lock(&g->lock);
    if (g->phase == PHASE_MUSIC) {
        g->stop_now = true;
        pthread_cond_signal(&g->stop_request);
    }
    pthread_mutex_unlock(&g->lock);
}

void game_abort(Game *g)
{
    pthread_mutex_lock(&g->lock);
    g->abort = true;
    pthread_cond_signal(&g->stop_request);
    pthread_mutex_unlock(&g->lock);
}
