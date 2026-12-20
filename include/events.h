/*
 * events.h - the event log
 *
 * The game threads are producers: they append what they just did.
 * The terminal printer and the web server are consumers.
 */
#ifndef EVENTS_H
#define EVENTS_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

typedef enum {
    EV_GAME_START,    /* value = players, extra = mode                   */
    EV_THREAD_START,  /* player's thread is running                      */
    EV_WAIT,          /* player sleeps on the condition variable         */
    EV_MUSIC_ON,      /* value = round, extra = chairs                   */
    EV_MUSIC_OFF,     /* value = round                                   */
    EV_SEM_SET,       /* value = new semaphore value                     */
    EV_SEM_TAKE,      /* player got a permit                             */
    EV_SEM_FAIL,      /* semaphore was 0: no chair for this player       */
    EV_LOOK,          /* no-locks mode: player looks at a chair          */
    EV_LOCK,          /* player holds the chair's mutex                  */
    EV_BLOCKED,       /* mutex is held by someone else, player sleeps    */
    EV_TAKEN,         /* chair already has an occupant, try the next one */
    EV_SIT,           /* player sat down                                 */
    EV_OUT,           /* player found no chair                           */
    EV_RACE,          /* chair holds `value` players: race condition     */
    EV_JOIN,          /* pthread_join() returned for this player         */
    EV_ROUND_END,     /* value = round, extra = players left             */
    EV_WINNER,        /* player won                                      */
    EV_RUINED,        /* no fair winner, value = broken rounds           */
    EV_ABORT          /* game was reset                                  */
} EventType;

typedef struct {
    int       seq;
    long      ms;             /* since the game started */
    EventType type;
    int       player;         /* -1 = emcee             */
    pid_t     tid;            /* real Linux thread id   */
    int       chair;          /* -1 = none              */
    int       value;
    int       extra;
} Event;

typedef enum { SINK_NONE, SINK_TERMINAL, SINK_LOG } Sink;

void events_init(Sink sink);
void events_reset(void);      /* empty the log before a new game */
void emit(EventType type, int player, int chair, int value, int extra);

/*
 * Copy up to `max` events starting at *next into out. Sleeps up to
 * `timeout_ms` if there are none. *generation changes when the log is
 * reset, and then reading restarts from event 0.
 */
int  events_read(int *generation, int *next, Event *out, int max, int timeout_ms);

int  event_to_json(const Event *e, char *buf, size_t size);

#endif
