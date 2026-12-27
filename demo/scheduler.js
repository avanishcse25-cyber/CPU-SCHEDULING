/* Exact JavaScript port of scheduler.h / scheduler.c */
(function (global) {
  "use strict";

  const ALGO_FCFS = 0;
  const ALGO_SJF = 1;
  const ALGO_RR = 2;
  const ALGO_PRIORITY = 3;
  const ALGO_COUNT = 4;

  const ALGO_METADATA = [
    {
      shortName: "FCFS",
      fullName: "First Come First Serve",
      kind: "Non-preemptive",
      description:
        "Processes run in arrival order. Simple and predictable, but long jobs can delay everything behind them.",
    },
    {
      shortName: "SJF",
      fullName: "Shortest Job First",
      kind: "Non-preemptive",
      description:
        "The shortest available CPU burst is selected next. It can reduce average waiting time when burst lengths are known.",
    },
    {
      shortName: "RR",
      fullName: "Round Robin",
      kind: "Preemptive",
      description:
        "Each ready process receives a fixed time slice. A useful balance of responsiveness and fairness for time-sharing.",
    },
    {
      shortName: "Priority",
      fullName: "Priority Scheduling",
      kind: "Non-preemptive",
      description:
        "The highest-priority ready process runs first. Prolonged low priority can cause starvation without aging.",
    },
  ];

  function algoInfo(algo) {
    if (algo < 0 || algo >= ALGO_COUNT || !Number.isInteger(algo)) {
      return ALGO_METADATA[ALGO_FCFS];
    }
    return ALGO_METADATA[algo];
  }

  function cmpIndexedArrival(a, b) {
    if (a.p.arrival < b.p.arrival) return -1;
    if (a.p.arrival > b.p.arrival) return 1;
    if (a.origIndex < b.origIndex) return -1;
    if (a.origIndex > b.origIndex) return 1;
    return 0;
  }

  function appendSegment(sim, isIdle, pid, start, end) {
    if (end <= start) return;

    if (sim.timeline.length > 0) {
      const prev = sim.timeline[sim.timeline.length - 1];
      if (isIdle && prev.isIdle && Math.abs(prev.end - start) < 1e-12) {
        prev.end = end;
        return;
      }
    }

    sim.timeline.push({
      isIdle: Boolean(isIdle),
      pid: isIdle || !pid ? "" : String(pid).slice(0, 63),
      start,
      end,
    });
  }

  function findProcessIndex(processes, pid) {
    for (let i = 0; i < processes.length; i++) {
      if (processes[i].id === pid) return i;
    }
    return -1;
  }

  function validateProcesses(processes) {
    if (!processes || processes.length === 0) {
      return { ok: false, error: "Add at least one process to run a simulation." };
    }

    for (let i = 0; i < processes.length; i++) {
      const trimmedI = String(processes[i].id || "").trim().slice(0, 63);
      if (trimmedI.length === 0) {
        return { ok: false, error: `Process #${i + 1} has an empty ID.` };
      }
      if (!Number.isFinite(processes[i].arrival) || processes[i].arrival < 0) {
        return {
          ok: false,
          error: `Process '${trimmedI}' cannot have negative arrival time.`,
        };
      }
      if (!Number.isFinite(processes[i].burst) || processes[i].burst <= 0) {
        return {
          ok: false,
          error: `Process '${trimmedI}' burst time must be greater than zero.`,
        };
      }
      if (!Number.isFinite(processes[i].priority)) {
        return {
          ok: false,
          error: `Process '${trimmedI}' has an invalid priority.`,
        };
      }
      for (let j = i + 1; j < processes.length; j++) {
        const trimmedJ = String(processes[j].id || "").trim().slice(0, 63);
        if (trimmedI === trimmedJ) {
          return {
            ok: false,
            error: `Process IDs must be unique (duplicate '${trimmedI}').`,
          };
        }
      }
    }

    return { ok: true, error: "" };
  }

  function getRRReadyQueue(processes, sim, time) {
    const count = processes.length;
    if (count === 0 || !sim) return [];

    const sorted = processes
      .map((p, origIndex) => ({ origIndex, p: { ...p } }))
      .sort(cmpIndexedArrival);
    const remaining = processes.map((p) => p.burst);
    const queue = [];
    let nextArrival = 0;

    for (let s = 0; s < sim.timeline.length; s++) {
      const seg = sim.timeline[s];
      if (seg.start > time) break;

      if (seg.isIdle) {
        const cutoff = seg.end <= time ? seg.end : time;
        while (nextArrival < count && sorted[nextArrival].p.arrival <= cutoff) {
          queue.push(sorted[nextArrival++].origIndex);
        }
        if (seg.end > time) break;
        continue;
      }

      while (nextArrival < count && sorted[nextArrival].p.arrival <= seg.start) {
        queue.push(sorted[nextArrival++].origIndex);
      }

      const pIdx = findProcessIndex(processes, seg.pid);
      if (pIdx >= 0) {
        const pos = queue.indexOf(pIdx);
        if (pos >= 0) queue.splice(pos, 1);
      }

      if (seg.end > time) {
        while (nextArrival < count && sorted[nextArrival].p.arrival <= time) {
          queue.push(sorted[nextArrival++].origIndex);
        }
        break;
      }

      while (nextArrival < count && sorted[nextArrival].p.arrival <= seg.end) {
        queue.push(sorted[nextArrival++].origIndex);
      }

      if (pIdx >= 0) {
        const left = remaining[pIdx] - (seg.end - seg.start);
        remaining[pIdx] = left;
        if (left > 1e-12) {
          queue.push(pIdx);
        }
      }
    }

    return queue.map((idx) => processes[idx].id);
  }

  function run(processes, algo, options) {
    const opts = options || { quantum: 2, lowPriorityFirst: false };
    const effectiveQuantum = opts.quantum > 0 ? Math.trunc(opts.quantum) : 2;
    const sim = {
      algorithm: algo,
      timeline: [],
      results: [],
      avgWaiting: 0,
      avgTurnaround: 0,
      avgResponse: 0,
      utilization: 0,
      throughput: 0,
      totalTime: 0,
      contextSwitches: 0,
      quantum: algo === ALGO_RR ? effectiveQuantum : 0,
      hasQuantum: algo === ALGO_RR,
    };

    const count = processes.length;
    if (count === 0) return sim;

    const sorted = processes
      .map((p, origIndex) => ({ origIndex, p: { ...p } }))
      .sort(cmpIndexedArrival);
    const firstStart = new Array(count).fill(0);
    const completion = new Array(count).fill(0);
    const hasFirstStart = new Array(count).fill(false);
    const isCompleted = new Array(count).fill(false);

    let currentTime = 0;
    let completedCount = 0;

    if (algo === ALGO_FCFS) {
      for (let s = 0; s < count; s++) {
        const idx = sorted[s].origIndex;
        const p = processes[idx];
        if (currentTime < p.arrival) {
          appendSegment(sim, true, null, currentTime, p.arrival);
          currentTime = p.arrival;
        }
        firstStart[idx] = currentTime;
        hasFirstStart[idx] = true;
        appendSegment(sim, false, p.id, currentTime, currentTime + p.burst);
        currentTime += p.burst;
        completion[idx] = currentTime;
        isCompleted[idx] = true;
      }
    } else if (algo === ALGO_RR) {
      const remaining = processes.map((p) => p.burst);
      const queue = [];
      let nextIdx = 0;

      while (completedCount < count) {
        while (nextIdx < count && sorted[nextIdx].p.arrival <= currentTime) {
          queue.push(sorted[nextIdx++].origIndex);
        }
        if (queue.length === 0) {
          if (nextIdx >= count) break;
          const nextArr = sorted[nextIdx].p.arrival;
          appendSegment(sim, true, null, currentTime, nextArr);
          currentTime = nextArr;
          continue;
        }

        const idx = queue.shift();
        if (!hasFirstStart[idx]) {
          firstStart[idx] = currentTime;
          hasFirstStart[idx] = true;
        }

        const runLen = remaining[idx] < effectiveQuantum ? remaining[idx] : effectiveQuantum;
        const end = currentTime + runLen;
        appendSegment(sim, false, processes[idx].id, currentTime, end);

        while (nextIdx < count && sorted[nextIdx].p.arrival <= end) {
          queue.push(sorted[nextIdx++].origIndex);
        }

        currentTime = end;
        remaining[idx] -= runLen;
        if (remaining[idx] <= 1e-12) {
          remaining[idx] = 0;
          completion[idx] = currentTime;
          isCompleted[idx] = true;
          completedCount++;
        } else {
          queue.push(idx);
        }
      }
    } else {
      while (completedCount < count) {
        let bestSortedPos = count;
        for (let s = 0; s < count; s++) {
          const idx = sorted[s].origIndex;
          if (isCompleted[idx] || sorted[s].p.arrival > currentTime) continue;

          if (bestSortedPos === count) {
            bestSortedPos = s;
          } else {
            const cand = sorted[s].p;
            const best = sorted[bestSortedPos].p;
            let better = false;
            if (algo === ALGO_SJF) {
              better = cand.burst < best.burst;
            } else if (opts.lowPriorityFirst) {
              better = cand.priority > best.priority;
            } else {
              better = cand.priority < best.priority;
            }
            if (better) bestSortedPos = s;
          }
        }

        if (bestSortedPos === count) {
          let nextS = count;
          for (let s = 0; s < count; s++) {
            if (!isCompleted[sorted[s].origIndex]) {
              nextS = s;
              break;
            }
          }
          if (nextS === count) break;
          const nextArr = sorted[nextS].p.arrival;
          appendSegment(sim, true, null, currentTime, nextArr);
          currentTime = nextArr;
          continue;
        }

        const chosenIdx = sorted[bestSortedPos].origIndex;
        const chosen = processes[chosenIdx];
        firstStart[chosenIdx] = currentTime;
        hasFirstStart[chosenIdx] = true;
        appendSegment(sim, false, chosen.id, currentTime, currentTime + chosen.burst);
        currentTime += chosen.burst;
        completion[chosenIdx] = currentTime;
        isCompleted[chosenIdx] = true;
        completedCount++;
      }
    }

    let sumWait = 0;
    let sumTurn = 0;
    let sumResp = 0;
    let maxComp = 0;
    let busy = 0;

    for (let i = 0; i < count; i++) {
      const p = processes[i];
      const comp = completion[i];
      const fs = firstStart[i];
      const turnaround = comp - p.arrival;
      const waiting = turnaround - p.burst;
      const response = fs - p.arrival;

      sim.results.push({
        process: { ...p },
        completion: comp,
        turnaround,
        waiting,
        response,
        firstStart: fs,
      });

      sumWait += waiting;
      sumTurn += turnaround;
      sumResp += response;
      busy += p.burst;
      if (comp > maxComp) maxComp = comp;
    }

    sim.totalTime = maxComp;
    sim.avgWaiting = sumWait / count;
    sim.avgTurnaround = sumTurn / count;
    sim.avgResponse = sumResp / count;
    sim.utilization = sim.totalTime > 0 ? (busy / sim.totalTime) * 100 : 0;
    sim.throughput = sim.totalTime > 0 ? count / sim.totalTime : 0;

    let switches = 0;
    let prevPid = null;
    for (let s = 0; s < sim.timeline.length; s++) {
      const seg = sim.timeline[s];
      if (!seg.isIdle) {
        if (prevPid !== null && prevPid !== seg.pid) switches++;
        prevPid = seg.pid;
      }
    }
    sim.contextSwitches = switches;

    return sim;
  }

  function remainingBurst(process, sim, time) {
    if (!process || !sim) return 0;
    let ran = 0;
    for (let s = 0; s < sim.timeline.length; s++) {
      const seg = sim.timeline[s];
      if (!seg.isIdle && seg.pid === process.id && seg.start < time) {
        const upto = time < seg.end ? time : seg.end;
        const delta = upto - seg.start;
        if (delta > 0) ran += delta;
      }
    }
    const rem = process.burst - ran;
    return rem > 1e-12 ? rem : 0;
  }

  function formatNumber(value) {
    if (Math.abs(value) < 1e-9) value = 0;
    const rounded = Math.round(value);
    if (Math.abs(value - rounded) < 1e-9) {
      return String(rounded === 0 ? 0 : rounded);
    }
    return value.toFixed(2);
  }

  function csvEscape(s) {
    return `"${String(s).replace(/"/g, '""')}"`;
  }

  function htmlEscape(s) {
    return String(s)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;");
  }

  function exportCSVString(sim) {
    const lines = [
      '"Process ID","Arrival Time","Burst Time","Completion Time","Turnaround Time","Waiting Time","Response Time","Priority"',
    ];
    for (const r of sim.results) {
      lines.push(
        [
          csvEscape(r.process.id),
          csvEscape(formatNumber(r.process.arrival)),
          csvEscape(formatNumber(r.process.burst)),
          csvEscape(formatNumber(r.completion)),
          csvEscape(formatNumber(r.turnaround)),
          csvEscape(formatNumber(r.waiting)),
          csvEscape(formatNumber(r.response)),
          csvEscape(formatNumber(r.process.priority)),
        ].join(",")
      );
    }
    return lines.join("\n") + "\n";
  }

  function exportHTMLString(sim) {
    const info = algoInfo(sim.algorithm);
    const now = new Date();
    const pad = (n) => String(n).padStart(2, "0");
    const nowStr =
      `${now.getFullYear()}-${pad(now.getMonth() + 1)}-${pad(now.getDate())} ` +
      `${pad(now.getHours())}:${pad(now.getMinutes())}:${pad(now.getSeconds())}`;

    const rows = sim.results
      .map(
        (r) =>
          `<tr><td>${htmlEscape(r.process.id)}</td>` +
          `<td>${formatNumber(r.process.arrival)}</td>` +
          `<td>${formatNumber(r.process.burst)}</td>` +
          `<td>${formatNumber(r.completion)}</td>` +
          `<td>${formatNumber(r.turnaround)}</td>` +
          `<td>${formatNumber(r.waiting)}</td>` +
          `<td>${formatNumber(r.response)}</td>` +
          `<td>${formatNumber(r.process.priority)}</td></tr>`
      )
      .join("");

    return (
      `<!doctype html><html><head><meta charset="UTF-8">` +
      `<title>CPU Scheduling Report</title>` +
      `<style>body{font:14px Arial,sans-serif;padding:32px;color:#152038}` +
      `h1{color:#5142b5}table{width:100%;border-collapse:collapse;margin-top:22px}` +
      `td,th{padding:10px;border:1px solid #dce2ed;text-align:left}` +
      `th{background:#f0efff}.metrics{display:flex;gap:24px;margin:20px 0}` +
      `.metric{padding:12px;background:#f6f7fc;border-radius:8px}</style></head><body>` +
      `<h1>CPU Scheduling Visualizer</h1>` +
      `<p>Simulation report &middot; ${htmlEscape(info.fullName)} &middot; ${nowStr}</p>` +
      `<div class="metrics">` +
      `<div class="metric">Average waiting: ${formatNumber(sim.avgWaiting)}</div>` +
      `<div class="metric">Average turnaround: ${formatNumber(sim.avgTurnaround)}</div>` +
      `<div class="metric">CPU utilization: ${formatNumber(sim.utilization)}%</div>` +
      `<div class="metric">Throughput: ${formatNumber(sim.throughput)}</div>` +
      `</div><h2>Per-process results</h2>` +
      `<table><thead><tr><th>PID</th><th>Arrival</th><th>Burst</th>` +
      `<th>Completion</th><th>Turnaround</th><th>Waiting</th>` +
      `<th>Response</th><th>Priority</th></tr></thead><tbody>${rows}</tbody></table>` +
      `<p style="margin-top:32px;color:#68738a">` +
      `Turnaround = completion &minus; arrival &middot; ` +
      `Waiting = turnaround &minus; burst &middot; ` +
      `Response = first start &minus; arrival</p>` +
      `<script>window.onload=function(){window.print();};</script>` +
      `</body></html>\n`
    );
  }

  function cleanCsvToken(tok) {
    let s = String(tok || "").trim();
    if (s.length >= 2 && s[0] === '"' && s[s.length - 1] === '"') {
      s = s.slice(1, -1);
    }
    return s;
  }

  function parseLeadingNumber(str) {
    const m = String(str).trim().match(/^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?/);
    if (!m) return { ok: false, value: 0 };
    const value = Number(m[0]);
    if (!Number.isFinite(value)) return { ok: false, value: 0 };
    return { ok: true, value };
  }

  function importCSVString(text) {
    const rawLines = String(text || "").split(/\r?\n/);
    const list = [];

    for (let i = 0; i < rawLines.length; i++) {
      const lineNo = i + 1;
      const line = rawLines[i];
      if (line.length === 0) continue;

      const cols = line
        .split(",")
        .filter((tok) => tok.length > 0)
        .slice(0, 8)
        .map(cleanCsvToken);

      if (cols.length < 3) {
        if (lineNo === 1) continue;
        return { ok: false, error: `Invalid CSV row at line ${lineNo}.`, processes: [] };
      }

      const p1 = cols[0];
      const p2 = parseLeadingNumber(cols[1]);
      const p3 = parseLeadingNumber(cols[2]);
      const pPrioStr = cols.length >= 8 ? cols[7] : cols.length >= 4 ? cols[3] : null;
      const pPrio = pPrioStr !== null ? parseLeadingNumber(pPrioStr) : { ok: true, value: 1.0 };

      if (!p2.ok || !p3.ok) {
        if (lineNo === 1) continue;
        return { ok: false, error: `Non-numeric value at line ${lineNo}.`, processes: [] };
      }

      list.push({
        id: p1.slice(0, 63),
        arrival: p2.value < 0 ? 0 : p2.value,
        burst: p3.value < 1 ? 1 : p3.value,
        priority: pPrio.ok ? pPrio.value : 0,
      });
    }

    const v = validateProcesses(list);
    if (!v.ok) {
      return { ok: false, error: v.error, processes: [] };
    }
    return { ok: true, error: "", processes: list };
  }

  global.Scheduler = {
    ALGO_FCFS,
    ALGO_SJF,
    ALGO_RR,
    ALGO_PRIORITY,
    ALGO_COUNT,
    algoInfo,
    validateProcesses,
    run,
    getRRReadyQueue,
    remainingBurst,
    formatNumber,
    exportCSVString,
    exportHTMLString,
    importCSVString,
  };
})(window);
