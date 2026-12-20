/* events.c - thread-safe event log (producer-consumer) */
#define _GNU_SOURCE
#include "events.h"
#include "game.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define LOG_CAPACITY 8192     /* a 32-player game needs far fewer than this */

static Sink            g_sink = SINK_NONE;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_more = PTHREAD_COND_INITIALIZER;
static Event           g_log[LOG_CAPACITY];
static int             g_count;
static int             g_generation;
static struct timespec g_start;

static const char *JSON_NAME[] = {
    "game_start", "thread_start", "wait", "music_on", "music_off", "sem_set",
    "sem_take", "sem_fail", "look", "lock", "blocked", "taken", "sit", "out",
    "race", "join", "round_end", "winner", "ruined", "abort"
};

static long ms_since_start(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - g_start.tv_sec) * 1000
         + (now.tv_nsec - g_start.tv_nsec) / 1000000;
}

static void print_event(const Event *e)
{
    const char *who = e->player >= 0 ? player_name(e->player) : "Emcee";
    int chair = e->chair + 1;

    switch (e->type) {
    case EV_GAME_START:
        printf("\n=== Musical Chairs: %d players, %s ===\n", e->value,
               e->extra == MODE_SAFE ? "semaphore + mutex ON" : "NO LOCKS");
        return;
    case EV_WAIT:
        return;                             /* too chatty for a terminal */
    case EV_MUSIC_ON:
        printf("\n--- Round %d: %d chairs ---\n", e->value, e->extra);
        break;
    default:
        break;
    }

    printf("[%6ld ms] [tid %-6d] %-9s ", e->ms, (int)e->tid, who);
    switch (e->type) {
    case EV_THREAD_START: printf("thread started\n"); break;
    case EV_MUSIC_ON:     printf("music ON, everybody dances\n"); break;
    case EV_MUSIC_OFF:    printf("music OFF, grab a chair!\n"); break;
    case EV_SEM_SET:      printf("semaphore free_chairs = %d\n", e->value); break;
    case EV_SEM_TAKE:     printf("sem_trywait ok, got a permit\n"); break;
    case EV_SEM_FAIL:     printf("sem_trywait failed, semaphore is 0\n"); break;
    case EV_LOOK:         printf("looks at chair %d (no lock)\n", chair); break;
    case EV_LOCK:         printf("locked chair %d\n", chair); break;
    case EV_BLOCKED:      printf("waits, chair %d is locked\n", chair); break;
    case EV_TAKEN:        printf("chair %d is taken, tries the next\n", chair); break;
    case EV_SIT:          printf("SITS on chair %d\n", chair); break;
    case EV_OUT:          printf("is OUT\n"); break;
    case EV_RACE:         printf("RACE CONDITION: chair %d holds %d players!\n", chair, e->value); break;
    case EV_JOIN:         printf("thread ended and joined\n"); break;
    case EV_ROUND_END:    printf("round %d over, %d players left\n", e->value, e->extra); break;
    case EV_WINNER:       printf("WINS THE GAME!\n"); break;
    case EV_RUINED:       printf("game ruined: %d broken rounds, no fair winner\n", e->value); break;
    case EV_ABORT:        printf("game stopped\n"); break;
    default:              printf("\n"); break;
    }
    fflush(stdout);
}

void events_init(Sink sink)
{
    g_sink = sink;
    events_reset();
}

void events_reset(void)
{
    pthread_mutex_lock(&g_lock);
    g_count = 0;
    g_generation++;
    clock_gettime(CLOCK_MONOTONIC, &g_start);
    pthread_cond_broadcast(&g_more);
    pthread_mutex_unlock(&g_lock);
}

void emit(EventType type, int player, int chair, int value, int extra)
{
    if (g_sink == SINK_NONE)
        return;

    pthread_mutex_lock(&g_lock);
    Event e = {
        .seq = g_count, .ms = ms_since_start(), .type = type,
        .player = player, .tid = (pid_t)syscall(SYS_gettid),
        .chair = chair, .value = value, .extra = extra
    };
    if (g_sink == SINK_TERMINAL) {
        print_event(&e);
    } else if (g_count < LOG_CAPACITY) {
        g_log[g_count++] = e;
        pthread_cond_broadcast(&g_more);
    }
    pthread_mutex_unlock(&g_lock);
}

int events_read(int *generation, int *next, Event *out, int max, int timeout_ms)
{
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec  += timeout_ms / 1000;
    until.tv_nsec += (timeout_ms % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec++;
        until.tv_nsec -= 1000000000L;
    }

    pthread_mutex_lock(&g_lock);
    while (*generation == g_generation && *next >= g_count) {
        if (pthread_cond_timedwait(&g_more, &g_lock, &until) == ETIMEDOUT)
            break;
    }
    if (*generation != g_generation) {
        *generation = g_generation;
        *next = 0;
    }
    int n = 0;
    while (n < max && *next < g_count)
        out[n++] = g_log[(*next)++];
    pthread_mutex_unlock(&g_lock);
    return n;
}

int event_to_json(const Event *e, char *buf, size_t size)
{
    return snprintf(buf, size,
        "{\"seq\":%d,\"ms\":%ld,\"type\":\"%s\",\"player\":%d,\"tid\":%d,"
        "\"chair\":%d,\"value\":%d,\"extra\":%d}",
        e->seq, e->ms, JSON_NAME[e->type], e->player, (int)e->tid,
        e->chair, e->value, e->extra);
}
