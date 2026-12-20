# Musical Chairs

CS311 Operating Systems project, Fall 2026.

Musical Chairs played by real Linux threads. Every player is a POSIX thread, every chair has its own mutex, and a counting semaphore holds the number of empty chairs. A web page shows the game live, and a second mode removes the locks so you can watch the race condition happen.

![Players competing for locked chairs](docs/images/grab.png)

## Team

| Name | Registration no. |
| --- | --- |
| Syeda Dania Ali | 2024624 |
| Tehreem Khan | 2024637 |
| Zainab Awais | 2024672 |

## Run it

You need Linux, or Ubuntu on Windows (WSL).

```bash
sudo apt update && sudo apt install -y build-essential
make
make web
```

Open <http://localhost:8080> in your browser. Press Ctrl+C in the terminal to stop.

| Command | What it does |
| --- | --- |
| `make web` | The game in a browser |
| `make play` | The game in the terminal, with locks |
| `make race` | The game in the terminal, without locks |
| `make compare` | 100 fast games in each mode, then a table |
| `make test` | All automatic tests |
| `make strace` | Counts the system calls (`sudo apt install strace`) |
| `./musical_chairs --help` | All options |

If port 8080 is busy, use `./musical_chairs --web --port 9090`.

## OS concepts

| Concept | Where |
| --- | --- |
| Threads | `game_run()` creates one per player, `join_players()` joins them |
| Counting semaphore | `free_chairs` in `claim_with_locks()` |
| Mutex and critical section | One lock per chair in `claim_with_locks()` |
| Condition variables | `phase_changed`, `all_reported`, `stop_request` |
| Barrier | The emcee waits until every player has reported |
| Race condition | `claim_without_locks()` |
| Producer and consumer | `events.c`: player threads write, the web server reads |
| Signals | `signalfd()` in `server.c` for a clean Ctrl+C |
| Monitor Pattern | One lock protects all the shared game state. | Keeps shared game data synchronized. |
| Timed Wait | The music lasts 4–7 seconds but can be cut short by the Stop button. | Allows the emcee to wait for a limited time. |
| Signals | `signalfd()` in `server.c` | Ctrl+C is handled cleanly, and all threads are joined before exit. |
| Thread-per-Connection | Each browser request gets its own thread. | Handles multiple browser requests independently. |
| `/proc` Filesystem | The web page shows the kernel's own view of the threads. | Displays information about running threads. |
| Thread-Safe Randomness | `rand_r()` with a per-player seed and `getrandom()`. | Avoids shared random state and improves thread safety. |

## Files

```
src/game.c       players, emcee, claim_chair()
src/events.c     thread-safe event log
src/server.c     small HTTP server, no libraries
src/main.c       command line options
include/         header files
web/             the page; it only draws what the C program reports
tests/           automatic tests
docs/            report and diagrams
```

![Two players on one chair, without locks](docs/images/race.png)

The report is in [docs/Report.pdf](docs/Report.pdf). The Grandstander font in `web/fonts` is used under the SIL Open Font License.
