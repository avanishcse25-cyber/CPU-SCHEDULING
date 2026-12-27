<div align="center">

# ProcessLab — CPU Scheduling Visualizer

**A native Windows desktop application in ISO C11 & the Win32 API for simulating, visualizing, and comparing classic OS CPU scheduling algorithms.**

![C11](https://img.shields.io/badge/Language-C11-00599C?style=flat-square&logo=c&logoColor=white)
![Win32 API](https://img.shields.io/badge/Platform-Windows%20(Win32%20API)-0078D6?style=flat-square&logo=windows&logoColor=white)
![Build](https://img.shields.io/badge/Build-MinGW%20GCC-4EAA25?style=flat-square)
![Dependencies](https://img.shields.io/badge/External%20Deps-None-blueviolet?style=flat-square)

<br />

<img src="photos%20for%20readme/WhatsApp%20Image%202026-12-18%20at%2012.08.44.jpeg" alt="ProcessLab Dashboard Overview" width="100%" />

</div>

---

## Table of Contents

- [Overview](#overview)
- [Features](#features)
- [Screenshots](#screenshots)
- [Supported Algorithms & Formulas](#supported-algorithms--formulas)
- [Project Structure](#project-structure)
- [Getting Started](#getting-started)
- [Running Tests](#running-tests)
- [CSV Import & Export Format](#csv-import--export-format)
- [Technical Architecture](#technical-architecture)
- [Notes for GitHub](#notes-for-github)

---

## Overview

**ProcessLab** is a lightweight, zero-dependency Windows desktop visualizer built for Operating Systems coursework and hands-on algorithm exploration. Instead of running inside a browser or runtime framework, it compiles directly to a standalone native Win32 executable (`processlab.exe`) using standard C11, double-buffered GDI rendering, and native Windows controls.

Build custom process workloads, step through execution over time, inspect live CPU and ready-queue states, examine proportional Gantt timelines, compare all four scheduling strategies side by side, and export results as CSV files or printable HTML reports.

---

## Features

- **Four Classic Scheduling Algorithms:** First Come First Serve (`FCFS`), Non-Preemptive Shortest Job First (`SJF`), Preemptive Round Robin (`RR`) with configurable time quantum, and Non-Preemptive `Priority` scheduling (supports both smaller-number-first and larger-number-first rules).
- **Interactive Workload Manager:** Add, edit, delete, clear, load a built-in 4-process sample dataset (`P1`–`P4`), or import processes from CSV via native Windows file dialogs.
- **Live Execution & Playback Controls:** Step through simulation time (`Play`/`Pause`, `Step +1`, `Reset`, variable speed `0.5x`–`4x`, and a clickable timeline scrubber) while watching `CPU`, `New`, `Ready Queue`, and `Terminated` states update in real time.
- **Proportional Gantt Chart:** Color-coded, double-buffered GDI timeline with idle-span coalescing, time tick markers, active-segment highlighting, context-switch counts, and a full dispatch sequence table.
- **Side-by-Side Comparison:** Five bar charts comparing `FCFS`, `SJF`, `RR`, and `Priority` on the same workload (`Average Waiting Time`, `Average Turnaround`, `Average Response`, `CPU Utilization`, and `Throughput`), highlighting the best performer in each metric.
- **Export & Reporting:** Save per-process results to **CSV** or generate a styled, print-ready **HTML report** that opens automatically in your default browser.
- **Built-In Knowledge Base:** Dedicated Learn view with algorithm guides, pros/cons, a 10-term OS scheduling glossary, and key formulas.
- **Dark & Light Themes:** Instant theme toggle in the top bar across custom-drawn cards, charts, and native `SysListView32` tables.

---

## Screenshots

### 1. Dashboard — Live Workspace Overview
Displays real-time KPI cards (`Total Processes`, `Avg. Waiting`, `Avg. Turnaround`, `CPU Utilization`, `Throughput`), quick-launch cards for all four scheduling algorithms, and recent simulation run history.

![Dashboard](photos%20for%20readme/WhatsApp%20Image%202026-12-18%20at%2012.08.44.jpeg)

### 2. Process Manager — Workload Input
Create and modify your process dataset with inline fields for `Process ID`, `Arrival`, `Burst`, and `Priority`, plus one-click sample loading, clearing, and CSV import. Clicking any row populates the input fields for quick editing.

![Process Manager](photos%20for%20readme/WhatsApp%20Image%202026-12-18%20at%2012.09.20.jpeg)

### 3. Run Simulation — Execution Lab
Configure the active scheduling policy, Round Robin quantum, or Priority direction, scrub through live execution with playback controls, inspect queue states, and export results to CSV or HTML.

![Run Simulation](photos%20for%20readme/WhatsApp%20Image%202026-12-18%20at%2012.09.54.jpeg)

### 4. Gantt Chart — Execution Timeline
Visualize every CPU allocation and idle period proportionally with timestamps, context switch totals, playback controls, and a detailed dispatch sequence table below.

![Gantt Chart](photos%20for%20readme/WhatsApp%20Image%202026-12-18%20at%2012.10.40.jpeg)

### 5. Algorithm Comparison — Side-by-Side Analysis
Compare all four policies across five performance metrics on the shared workload, with the best value highlighted in green on each bar chart alongside a trade-off summary.

![Algorithm Comparison](photos%20for%20readme/WhatsApp%20Image%202026-12-18%20at%2012.11.25.jpeg)

### 6. Learn the Algorithms — Fundamentals & Glossary
Switch between concise guides for all four algorithms (with key formulas pinned below) and a 10-term CPU scheduling glossary.

![Learn the Algorithms](photos%20for%20readme/WhatsApp%20Image%202026-12-18%20at%2012.12.13.jpeg)

### 7. About — Project Documentation
Summarizes objectives, scope, and the native C11 / Win32 architecture.

![About ProcessLab](photos%20for%20readme/WhatsApp%20Image%202026-12-18%20at%2012.12.47.jpeg)

---

## Supported Algorithms & Formulas

| Algorithm | Full Name | Type | Selection Rule | Key Trade-off |
| :--- | :--- | :--- | :--- | :--- |
| **FCFS** | First Come First Serve | Non-preemptive | Earliest arrival time | Simple and arrival-fair, but prone to the convoy effect |
| **SJF** | Shortest Job First | Non-preemptive | Shortest burst among arrived jobs | Minimizes average waiting time; may starve long jobs |
| **RR** | Round Robin | Preemptive | Cyclic ready queue with time quantum `q` | Responsive and fair; small `q` increases context switches |
| **Priority** | Priority Scheduling | Non-preemptive | Highest priority (`1 = highest` or reversed) | Serves critical jobs first; risk of starvation without aging |

Ties in `SJF` and `Priority` preserve arrival order, then original input order. In `Round Robin`, newly arrived processes enter the ready queue before a just-preempted process is re-queued.

### Performance Metrics

```text
Turnaround Time = Completion Time - Arrival Time
Waiting Time    = Turnaround Time - Burst Time
Response Time   = First Start Time - Arrival Time
CPU Utilization = (Total Burst Time / Total Elapsed Time) * 100
Throughput      = Number of Processes / Total Elapsed Time
```

---

## Project Structure

```text
CPU-SCHEDULING/
├── main.c                  # Native Win32 GUI, double-buffered GDI charts, playback & dialogs
├── scheduler.h             # Core engine, validation, and CSV/HTML export declarations
├── scheduler.c             # FCFS, SJF, RR, Priority implementations, ready-queue snapshot & I/O
├── test_scheduler.c        # Automated unit and integration test suite
├── Makefile                # MinGW GCC build & test targets
├── photos for readme/      # Application screenshots referenced by this README
└── README.md               # Project documentation
```

---

## Getting Started

### Prerequisites

- **Windows** (10 / 11 or any Win32-compatible environment)
- **MinGW GCC** (compiled cleanly with `gcc -std=c11 -Wall -Wextra -Wpedantic -O2`)
- **`mingw32-make`** (optional; direct `gcc` command is provided below)

### Clone the Repository

```sh
git clone https://github.com/avanishcse25-cyber/CPU-SCHEDULING.git
cd CPU-SCHEDULING
```

### Build & Run

Using `Makefile`:

```sh
mingw32-make
processlab.exe
```

Or compile directly with `gcc`:

```sh
gcc -std=c11 -Wall -Wextra -Wpedantic -O2 main.c scheduler.c -o processlab.exe -mwindows -lgdi32 -lcomctl32 -lcomdlg32 -lshell32 -lm
```

To remove built executables:

```sh
mingw32-make clean
```

---

## Running Tests

`test_scheduler.c` verifies `FCFS`, `SJF`, `Priority` (both directions), `RR` (including `scheduler_get_rr_ready_queue` snapshots), CPU idle-span coalescing, metrics, and CSV/HTML export/import round-trips:

```sh
mingw32-make test
```

Or compile and run manually:

```sh
gcc -std=c11 -Wall -Wextra -Wpedantic -O2 test_scheduler.c scheduler.c -o test_scheduler.exe -lm
./test_scheduler.exe
```

---

## CSV Import & Export Format

### Importing Workloads

Input CSV files use 4 columns (`id,arrival,burst,priority`). Header rows and optional quotes around values are handled automatically:

```csv
Process ID,Arrival Time,Burst Time,Priority
P1,0,7,3
P2,2,4,1
P3,4,1,4
P4,5,4,2
```

> Exported 8-column results CSVs (`Process ID, Arrival Time, Burst Time, Completion Time, Turnaround Time, Waiting Time, Response Time, Priority`) can also be re-imported directly.

### Exporting Reports

- **Export CSV** saves the complete per-process metrics table using the native Windows Save dialog.
- **Report HTML** writes a formatted, print-ready HTML summary report and launches it in your default browser.

---

## Technical Architecture

| Layer | File(s) | Technology |
| :--- | :--- | :--- |
| Scheduling Engine | `scheduler.h`, `scheduler.c` | Pure ISO C11 (dynamic arrays, `qsort`, `math.h`) |
| Desktop UI & Charts | `main.c` | Win32 API, double-buffered GDI (`CreateCompatibleDC` / `BitBlt`) |
| Tables & File Dialogs | `main.c` | Common Controls (`SysListView32`), Common Dialogs (`comdlg32`), `shell32` |
| Automated Verification | `test_scheduler.c` | Standard C assertions covering algorithms, edge cases & I/O |

---

## Notes for GitHub

Remember to stage and commit the `photos for readme/` directory along with the updated `README.md` so all embedded screenshots render on GitHub:

```sh
git add README.md "photos for readme"
git commit -m "docs: add professional README with application screenshots"
git push origin main
```
