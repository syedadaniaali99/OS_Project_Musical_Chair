/*
 * server.c - shows the running game in a browser, with no libraries.
 *
 * One thread per connection. GET /events stays open and streams every
 * event (Server-Sent Events) as the player threads produce it.
 */
#define _GNU_SOURCE
#include "server.h"
#include "events.h"
#include "game.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <libgen.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define WEB_MAX_PLAYERS 8

static char g_web_dir[PATH_MAX];

/* ---------- the one game the server runs ---------- */

static pthread_mutex_t g_ctl = PTHREAD_MUTEX_INITIALIZER;
static Game            g_game;
static pthread_t       g_emcee;
static bool            g_started;      /* g_emcee must be joined */
static bool            g_finished;     /* emcee has finished     */

static void *emcee_main(void *arg)
{
    (void)arg;
    GameResult r;
    game_run(&g_game, &r);
    pthread_mutex_lock(&g_ctl);
    g_finished = true;
    pthread_mutex_unlock(&g_ctl);
    return NULL;
}

/* Stop the current game, if any, and free it. */
static void clear_game(void)
{
    pthread_mutex_lock(&g_ctl);
    bool join = g_started;
    if (join) {
        game_abort(&g_game);
        g_started = false;
    }
    pthread_mutex_unlock(&g_ctl);
    if (join) {
        pthread_join(g_emcee, NULL);
        game_destroy(&g_game);
    }
}

/* Only one start or reset at a time. */
static pthread_mutex_t g_change = PTHREAD_MUTEX_INITIALIZER;

static int start_game(GameConfig cfg)
{
    pthread_mutex_lock(&g_change);
    pthread_mutex_lock(&g_ctl);
    bool busy = g_started && !g_finished;
    pthread_mutex_unlock(&g_ctl);

    int status = 409;
    if (!busy) {
        clear_game();
        events_reset();
        pthread_mutex_lock(&g_ctl);
        g_finished = false;
        if (game_init(&g_game, cfg) != 0) {
            status = 400;
        } else if (pthread_create(&g_emcee, NULL, emcee_main, NULL) != 0) {
            game_destroy(&g_game);
            status = 500;
        } else {
            pthread_setname_np(g_emcee, "Emcee");
            g_started = true;
            status = 200;
        }
        pthread_mutex_unlock(&g_ctl);
    }
    pthread_mutex_unlock(&g_change);
    return status;
}

static void reset_game(void)
{
    pthread_mutex_lock(&g_change);
    clear_game();
    events_reset();
    pthread_mutex_unlock(&g_change);
}

static void stop_music(void)
{
    pthread_mutex_lock(&g_ctl);
    if (g_started && !g_finished)
        game_stop_music(&g_game);
    pthread_mutex_unlock(&g_ctl);
}

/* ---------- HTTP helpers ---------- */

static bool send_all(int fd, const char *data, size_t len)
{
    while (len > 0) {
        ssize_t n = send(fd, data, len, MSG_NOSIGNAL);
        if (n <= 0)
            return false;
        data += n;
        len -= (size_t)n;
    }
    return true;
}

static void reply(int fd, int status, const char *type, const char *body, size_t len)
{
    char head[256];
    int n = snprintf(head, sizeof head,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
        status, status == 200 ? "OK" : "Error", type, len);
    if (send_all(fd, head, (size_t)n))
        send_all(fd, body, len);
}

static void reply_json(int fd, int status, const char *body)
{
    reply(fd, status, "application/json", body, strlen(body));
}

static void send_file(int fd, const char *path)
{
    /* A fixed list, so a request can never reach any other file. */
    static const struct { const char *url, *file, *type; } FILES[] = {
        { "/",           "index.html", "text/html; charset=utf-8" },
        { "/style.css",  "style.css",  "text/css; charset=utf-8" },
        { "/animals.js", "animals.js", "text/javascript; charset=utf-8" },
        { "/sound.js",   "sound.js",   "text/javascript; charset=utf-8" },
        { "/app.js",     "app.js",     "text/javascript; charset=utf-8" },
        { "/fonts/grandstander.woff2", "fonts/grandstander.woff2", "font/woff2" },
    };
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++) {
        if (strcmp(path, FILES[i].url) != 0)
            continue;
        char full[PATH_MAX + 64];
        snprintf(full, sizeof full, "%s/%s", g_web_dir, FILES[i].file);
        int file = open(full, O_RDONLY);
        struct stat st;
        if (file < 0 || fstat(file, &st) != 0) {
            if (file >= 0)
                close(file);
            break;
        }
        char *body = malloc((size_t)st.st_size);
        ssize_t got = 0, n;
        while (body && got < st.st_size &&
               (n = read(file, body + got, (size_t)(st.st_size - got))) > 0)
            got += n;
        close(file);
        if (body)
            reply(fd, 200, FILES[i].type, body, (size_t)got);
        free(body);
        return;
    }
    reply_json(fd, 404, "{\"error\":\"not found\"}");
}

/* What the Linux kernel itself says about our threads. */
static void send_threads(int fd)
{
    char out[8192];
    size_t len = (size_t)snprintf(out, sizeof out, "{\"pid\":%d,\"threads\":[", (int)getpid());
    DIR *d = opendir("/proc/self/task");
    struct dirent *e;
    bool first = true;

    while (d && (e = readdir(d)) && len < sizeof out - 200) {
        if (e->d_name[0] == '.')
            continue;
        char path[300], line[256] = "";
        snprintf(path, sizeof path, "/proc/self/task/%s/stat", e->d_name);
        FILE *f = fopen(path, "r");
        if (!f)
            continue;                  /* the thread ended just now */
        if (!fgets(line, sizeof line, f))
            line[0] = '\0';
        fclose(f);
        char *open_p = strchr(line, '('), *close_p = strrchr(line, ')');
        if (!open_p || !close_p)
            continue;
        *close_p = '\0';
        len += (size_t)snprintf(out + len, sizeof out - len,
            "%s{\"tid\":%s,\"name\":\"%s\",\"state\":\"%c\"}",
            first ? "" : ",", e->d_name, open_p + 1, close_p[2]);
        first = false;
    }
    if (d)
        closedir(d);
    snprintf(out + len, sizeof out - len, "]}");
    reply_json(fd, 200, out);
}

static void stream_events(int fd)
{
    static const char HEAD[] =
        "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
        "Cache-Control: no-store\r\nConnection: keep-alive\r\n\r\n";
    if (!send_all(fd, HEAD, sizeof HEAD - 1))
        return;

    int generation = -1, next = 0;
    Event batch[32];
    for (;;) {
        int before = generation;
        int n = events_read(&generation, &next, batch, 32, 1000);
        if (generation != before) {
            static const char RESET[] = "data: {\"type\":\"reset\"}\n\n";
            if (!send_all(fd, RESET, sizeof RESET - 1))
                return;
        }
        if (n == 0 && !send_all(fd, ": ping\n\n", 8))
            return;                    /* browser tab was closed */
        for (int i = 0; i < n; i++) {
            char json[256], line[300];
            event_to_json(&batch[i], json, sizeof json);
            int len = snprintf(line, sizeof line, "data: %s\n\n", json);
            if (!send_all(fd, line, (size_t)len))
                return;
        }
    }
}

static int query_int(const char *query, const char *key, int fallback)
{
    const char *at = query ? strstr(query, key) : NULL;
    return at ? atoi(at + strlen(key)) : fallback;
}

static void *connection_main(void *arg)
{
    int fd = (int)(long)arg;
    char req[4096];
    size_t len = 0;

    struct timeval limit = { .tv_sec = 5 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    while (len < sizeof req - 1) {
        ssize_t n = recv(fd, req + len, sizeof req - 1 - len, 0);
        if (n <= 0)
            break;
        len += (size_t)n;
        req[len] = '\0';
        if (strstr(req, "\r\n\r\n"))
            break;
    }
    req[len] = '\0';

    char method[8] = "", url[256] = "";
    if (sscanf(req, "%7s %255s", method, url) == 2) {
        char *query = strchr(url, '?');
        if (query)
            *query++ = '\0';
        bool post = strcmp(method, "POST") == 0;

        if (post && strcmp(url, "/api/start") == 0) {
            int players = query_int(query, "players=", 5);
            int slow = query_int(query, "slow=", 0);
            GameConfig cfg = {
                .players = players,
                .mode = query_int(query, "race=", 0) ? MODE_RACE : MODE_SAFE,
                .speed = slow ? 2.2 : 1.2
            };
            int status = players < MIN_PLAYERS || players > WEB_MAX_PLAYERS
                       ? 400 : start_game(cfg);
            reply_json(fd, status, status == 200 ? "{\"ok\":true}"
                     : status == 409 ? "{\"error\":\"a game is already running\"}"
                                     : "{\"error\":\"could not start the game\"}");
        } else if (post && strcmp(url, "/api/stop-music") == 0) {
            stop_music();
            reply_json(fd, 200, "{\"ok\":true}");
        } else if (post && strcmp(url, "/api/reset") == 0) {
            reset_game();
            reply_json(fd, 200, "{\"ok\":true}");
        } else if (strcmp(url, "/api/threads") == 0) {
            send_threads(fd);
        } else if (strcmp(url, "/events") == 0) {
            stream_events(fd);
        } else {
            send_file(fd, url);
        }
    }
    close(fd);
    return NULL;
}

/* ---------- start and stop ---------- */

static void find_web_dir(void)
{
    char exe[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n < 0)
        n = 0;
    exe[n] = '\0';
    snprintf(g_web_dir, sizeof g_web_dir, "%.*s/web", PATH_MAX - 8, dirname(exe));
}

int server_run(int port)
{
    find_web_dir();

    /* Ctrl+C arrives as a readable file descriptor, not as an interrupt. */
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &signals, NULL);
    int sig_fd = signalfd(-1, &signals, SFD_CLOEXEC);

    int listener = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    int yes = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons((uint16_t)port),
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK)
    };
    if (sig_fd < 0 || listener < 0 ||
        bind(listener, (struct sockaddr *)&addr, sizeof addr) != 0 ||
        listen(listener, 16) != 0) {
        perror("Could not start the server (try another --port)");
        return EXIT_FAILURE;
    }
    printf("Musical Chairs is ready. Process id: %d\n"
           "Open  http://localhost:%d  in your browser.\n"
           "Press Ctrl+C to stop.\n", (int)getpid(), port);
    fflush(stdout);

    struct pollfd fds[2] = {
        { .fd = listener, .events = POLLIN }, { .fd = sig_fd, .events = POLLIN }
    };
    while (poll(fds, 2, -1) >= 0 && !(fds[1].revents & POLLIN)) {
        int fd = accept(listener, NULL, NULL);
        if (fd < 0)
            continue;
        pthread_t t;
        if (pthread_create(&t, NULL, connection_main, (void *)(long)fd) != 0) {
            close(fd);
            continue;
        }
        pthread_setname_np(t, "web");
        pthread_detach(t);
    }

    printf("\nStopping: waiting for the player threads to finish...\n");
    reset_game();
    close(listener);
    close(sig_fd);
    printf("All threads joined. Bye!\n");
    return EXIT_SUCCESS;
}
