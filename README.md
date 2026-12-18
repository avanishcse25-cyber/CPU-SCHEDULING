# ProcessLab — CPU Scheduling Visualizer (Windows C Edition)

Native Windows desktop application written in **C11** and the **Win32 API** (replacing the earlier web application).

## File Structure

- `main.c` — Native Windows GUI (`WinMain`, double-buffered GDI rendering, ListView tables, interactive playback timer, Save/Open dialogs)
- `scheduler.h` — Core scheduling engine & CSV/HTML export declarations
- `scheduler.c` — Scheduling algorithms (`FCFS`, `SJF`, `RR`, `Priority`), Round Robin ready-queue inspector, validation, and CSV/HTML export/import
- `test_scheduler.c` — Unit and integration test suite
- `Makefile` — Build targets for MinGW `gcc`

## Build & Run

```sh
mingw32-make
processlab.exe
```

Run tests:

```sh
mingw32-make test
```

Or compile directly with `gcc`:

```sh
gcc -std=c11 -Wall -Wextra -Wpedantic -O2 main.c scheduler.c -o processlab.exe -mwindows -lgdi32 -lcomctl32 -lcomdlg32 -lshell32 -lm
```
