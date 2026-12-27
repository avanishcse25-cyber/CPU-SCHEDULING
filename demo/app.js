/* Exact UI & interaction port of main.c */
(function () {
  "use strict";

  const S = window.Scheduler;

  const MAX_HISTORY = 5;
  const MIN_FILLER_ROWS = 28;

  const PROC_COLORS = [
    "rgb(139, 124, 255)",
    "rgb(79, 209, 223)",
    "rgb(87, 154, 255)",
    "rgb(244, 184, 96)",
    "rgb(242, 119, 165)",
    "rgb(110, 211, 154)",
    "rgb(187, 130, 237)",
    "rgb(239, 134, 98)",
  ];

  const PAGES = [
    { id: "dashboard", label: "Dashboard" },
    { id: "processes", label: "Process Manager" },
    { id: "simulation", label: "Run Simulation" },
    { id: "gantt", label: "Gantt Chart" },
    { id: "comparison", label: "Comparison" },
    { id: "learn", label: "Learn" },
    { id: "about", label: "About" },
  ];

  const SAMPLE_PROCESSES = [
    { id: "P1", arrival: 0, burst: 7, priority: 3 },
    { id: "P2", arrival: 2, burst: 4, priority: 1 },
    { id: "P3", arrival: 4, burst: 1, priority: 4 },
    { id: "P4", arrival: 5, burst: 4, priority: 2 },
  ];

  const LEARN_EXTRA = [
    [
      "Runs in arrival order until completion.",
      "Pros: Simple, fair arrival order.",
      "Cons: Convoy effect behind long jobs.",
    ],
    [
      "Picks arrived job with smallest CPU burst.",
      "Pros: Minimizes average waiting time.",
      "Cons: Needs burst prediction; starvation.",
    ],
    [
      "Fixed time quantum in cyclic ready queue.",
      "Pros: Responsive & fair time-sharing.",
      "Cons: Small quantum adds context switches.",
    ],
    [
      "Highest priority ready process runs first.",
      "Pros: Favors urgent critical tasks.",
      "Cons: Low-priority starvation without aging.",
    ],
  ];

  const GLOSSARY_TERMS = [
    ["Arrival Time", "The instant a process enters the ready queue."],
    ["Burst Time", "CPU time a process needs to complete its CPU burst."],
    ["Completion Time", "Clock time at which a process finishes execution."],
    ["Waiting Time", "Total time spent waiting in ready queue (Turnaround - Burst)."],
    ["Turnaround Time", "Elapsed time from arrival to completion (Completion - Arrival)."],
    ["Response Time", "Time from arrival until first CPU execution (First start - Arrival)."],
    ["Time Quantum", "Maximum uninterrupted CPU slice in Round Robin."],
    ["Context Switch", "Saving one process state and restoring another."],
    ["Starvation", "Indefinite postponement of a low-priority or long job."],
    ["Convoy Effect", "Short jobs waiting behind a long job in FCFS."],
  ];

  const state = {
    dark: true,
    page: "dashboard",
    learnTab: 0,
    processes: [],
    selectedProcIndex: -1,
    algorithm: S.ALGO_FCFS,
    quantum: 2,
    lowPriorityFirst: false,
    currentTime: 0,
    playing: false,
    speed: 1.0,
    history: [],
    sim: null,
    comparisons: [],
    playbackTimer: null,
    toastTimer: null,
  };

  /* DOM helpers */
  const $ = (id) => document.getElementById(id);

  function setToast(msg) {
    const el = $("toast");
    el.textContent = msg;
    el.hidden = false;
    if (state.toastTimer) clearTimeout(state.toastTimer);
    state.toastTimer = setTimeout(() => {
      el.hidden = true;
      el.textContent = "";
      state.toastTimer = null;
    }, 2800);
  }

  function findProcColor(pid) {
    for (let i = 0; i < state.processes.length; i++) {
      if (state.processes[i].id === pid) return PROC_COLORS[i % 8];
    }
    return PROC_COLORS[0];
  }

  function stopPlayback() {
    state.playing = false;
    if (state.playbackTimer) {
      clearInterval(state.playbackTimer);
      state.playbackTimer = null;
    }
  }

  function startPlayback() {
    if (!state.sim || state.sim.totalTime <= 0) return;
    if (state.currentTime >= state.sim.totalTime) state.currentTime = 0;
    state.playing = true;
    if (state.playbackTimer) clearInterval(state.playbackTimer);
    state.playbackTimer = setInterval(() => {
      if (!state.playing) return;
      if (state.currentTime >= state.sim.totalTime) {
        state.currentTime = state.sim.totalTime;
        stopPlayback();
      } else {
        state.currentTime += 0.25 * state.speed;
        if (state.currentTime > state.sim.totalTime) {
          state.currentTime = state.sim.totalTime;
          stopPlayback();
        }
      }
      updateSimControlsText();
      renderLiveAndGantt();
    }, 140);
  }

  function togglePlayback() {
    if (!state.sim || state.sim.totalTime <= 0) return;
    if (state.playing) {
      stopPlayback();
    } else {
      startPlayback();
    }
    updateSimControlsText();
    renderLiveAndGantt();
  }

  function recalculate() {
    const opts = {
      quantum: state.quantum,
      lowPriorityFirst: state.lowPriorityFirst,
    };
    state.sim = S.run(state.processes, state.algorithm, opts);
    state.comparisons = [];
    for (let i = 0; i < S.ALGO_COUNT; i++) {
      state.comparisons.push(S.run(state.processes, i, opts));
    }
    if (state.currentTime > state.sim.totalTime) {
      state.currentTime = 0;
    }
    if (state.selectedProcIndex >= state.processes.length) {
      state.selectedProcIndex = -1;
    }
    renderAll();
  }

  function loadSampleProcesses() {
    state.processes = SAMPLE_PROCESSES.map((p) => ({ ...p }));
    state.selectedProcIndex = -1;
    state.currentTime = 0;
    stopPlayback();
    recalculate();
  }

  function recordHistory() {
    const now = new Date();
    const hh = String(now.getHours()).padStart(2, "0");
    const mm = String(now.getMinutes()).padStart(2, "0");
    state.history.unshift({
      algo: state.algorithm,
      procCount: state.processes.length,
      timeStr: `${hh}:${mm}`,
      avgWaiting: state.sim.avgWaiting,
    });
    if (state.history.length > MAX_HISTORY) {
      state.history.length = MAX_HISTORY;
    }
  }

  function applyTheme() {
    document.body.classList.toggle("theme-dark", state.dark);
    document.body.classList.toggle("theme-light", !state.dark);
    $("btnTheme").textContent = state.dark ? "Light Theme" : "Dark Theme";
  }

  function updateSimControlsText() {
    const qInput = $("editQuantum");
    if (document.activeElement !== qInput) {
      qInput.value = String(state.quantum);
    }
    $("btnPrioDir").textContent = state.lowPriorityFirst
      ? "Rule: Larger # First"
      : "Rule: Smaller # First";

    document.querySelectorAll('[data-action="play"]').forEach((btn) => {
      btn.textContent = state.playing ? "Pause" : "Play";
    });
    const spdStr = S.formatNumber(state.speed);
    document.querySelectorAll('[data-action="speed"]').forEach((btn) => {
      btn.textContent = `Speed: ${spdStr}x`;
    });

    const algoBtns = $("simAlgoBtns").querySelectorAll("button");
    algoBtns.forEach((btn, i) => {
      const info = S.algoInfo(i);
      btn.textContent = `${state.algorithm === i ? "* " : ""}${info.shortName}`;
    });

    $("rrQuantumGroup").hidden = state.algorithm !== S.ALGO_RR;
    $("prioDirGroup").hidden = state.algorithm !== S.ALGO_PRIORITY;
  }

  function switchPage(pageId) {
    state.page = pageId;
    const meta = PAGES.find((p) => p.id === pageId) || PAGES[0];
    $("breadcrumb").textContent = `Workspace  >  ${meta.label}`;

    PAGES.forEach((p) => {
      $(`page-${p.id}`).hidden = p.id !== pageId;
    });

    $("navList")
      .querySelectorAll("button")
      .forEach((btn) => {
        btn.classList.toggle("is-active", btn.dataset.page === pageId);
      });

    updateSimControlsText();
    renderAll();
  }

  /* Renderers */
  function buildStaticChrome() {
    const nav = $("navList");
    nav.innerHTML = "";
    PAGES.forEach((p) => {
      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "win-btn nav-btn";
      btn.textContent = p.label;
      btn.dataset.page = p.id;
      btn.addEventListener("click", () => switchPage(p.id));
      nav.appendChild(btn);
    });

    const simAlgoBtns = $("simAlgoBtns");
    simAlgoBtns.innerHTML = "";
    for (let i = 0; i < S.ALGO_COUNT; i++) {
      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "win-btn";
      btn.textContent = S.algoInfo(i).shortName;
      btn.addEventListener("click", () => {
        state.algorithm = i;
        state.currentTime = 0;
        stopPlayback();
        recalculate();
        updateSimControlsText();
      });
      simAlgoBtns.appendChild(btn);
    }
  }

  function renderDashboard() {
    const sim = state.sim;
    const kpis = [
      ["TOTAL PROCESSES", String(state.processes.length), "in workload"],
      ["AVG. WAITING", S.formatNumber(sim.avgWaiting), "time units"],
      ["AVG. TURNAROUND", S.formatNumber(sim.avgTurnaround), "time units"],
      ["CPU UTILIZATION", `${S.formatNumber(sim.utilization)}%`, "busy time"],
      ["THROUGHPUT", S.formatNumber(sim.throughput), "procs / unit"],
    ];

    const kpiGrid = $("kpiGrid");
    kpiGrid.innerHTML = "";
    kpis.forEach(([title, val, sub], i) => {
      const card = document.createElement("div");
      card.className = "kpi-card";
      card.innerHTML =
        `<div class="kpi-bar" style="background:${PROC_COLORS[i]}"></div>` +
        `<div class="kpi-title">${title}</div>` +
        `<div class="kpi-value">${val}</div>` +
        `<div class="kpi-sub">${sub}</div>`;
      kpiGrid.appendChild(card);
    });

    const algoGrid = $("dashAlgoGrid");
    algoGrid.innerHTML = "";
    for (let i = 0; i < S.ALGO_COUNT; i++) {
      const info = S.algoInfo(i);
      const card = document.createElement("div");
      card.className = "algo-card";
      const strip = document.createElement("div");
      strip.className = "algo-strip";
      strip.style.background = PROC_COLORS[i];

      const body = document.createElement("div");
      body.className = "algo-card-body";
      body.innerHTML =
        `<div class="algo-card-title">${info.fullName}</div>` +
        `<div class="algo-card-kind" style="color:${PROC_COLORS[i]}">${info.kind}</div>` +
        `<div class="algo-card-desc">${info.description}</div>`;

      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "win-btn";
      btn.textContent = "Configure";
      btn.addEventListener("click", () => {
        state.algorithm = i;
        state.currentTime = 0;
        stopPlayback();
        recalculate();
        updateSimControlsText();
        switchPage("simulation");
      });

      body.appendChild(btn);
      card.appendChild(strip);
      card.appendChild(body);
      algoGrid.appendChild(card);
    }

    const hist = $("historyList");
    hist.innerHTML = "";
    if (state.history.length === 0) {
      const empty = document.createElement("div");
      empty.className = "history-empty";
      empty.textContent =
        "No simulation runs logged yet. Click 'Quick Start' or 'Run Simulation' to begin.";
      hist.appendChild(empty);
    } else {
      state.history.forEach((e) => {
        const div = document.createElement("div");
        div.className = "history-item";
        div.textContent = `[${e.timeStr}]  ${S.algoInfo(e.algo).fullName}  --  ${e.procCount} processes  |  Avg. waiting: ${S.formatNumber(e.avgWaiting)} units`;
        hist.appendChild(div);
      });
    }
  }

  function appendFillerRows(tbody, colCount, existingCount, minRows) {
    const needed = Math.max(0, minRows - existingCount);
    for (let r = 0; r < needed; r++) {
      const tr = document.createElement("tr");
      for (let c = 0; c < colCount; c++) {
        const td = document.createElement("td");
        if (c === colCount - 1) td.className = "col-spacer";
        tr.appendChild(td);
      }
      tbody.appendChild(tr);
    }
  }

  function renderProcessManager() {
    let totBurst = 0;
    for (const p of state.processes) totBurst += p.burst;
    $("pmSummary").textContent =
      `Processes: ${state.processes.length}   |   Total CPU burst: ${S.formatNumber(totBurst)} units   |   Priority: 1 = highest (default)`;

    const tbody = $("tbodyProcs");
    tbody.innerHTML = "";
    state.processes.forEach((p, idx) => {
      const tr = document.createElement("tr");
      tr.className = "data-row" + (idx === state.selectedProcIndex ? " selected" : "");
      const vals = [
        p.id,
        S.formatNumber(p.arrival),
        S.formatNumber(p.burst),
        S.formatNumber(p.priority),
      ];
      vals.forEach((v) => {
        const td = document.createElement("td");
        td.textContent = v;
        tr.appendChild(td);
      });
      const spacer = document.createElement("td");
      spacer.className = "col-spacer";
      tr.appendChild(spacer);

      tr.addEventListener("click", () => {
        state.selectedProcIndex = idx;
        $("editPid").value = p.id;
        $("editArr").value = S.formatNumber(p.arrival);
        $("editBurst").value = S.formatNumber(p.burst);
        $("editPrio").value = S.formatNumber(p.priority);
        renderProcessManager();
      });
      tbody.appendChild(tr);
    });
    appendFillerRows(tbody, 5, state.processes.length, MIN_FILLER_ROWS);
  }

  function renderResultsTable() {
    const sim = state.sim;
    $("resultsSummary").textContent =
      `03 -- RESULTS  |  Avg Wait: ${S.formatNumber(sim.avgWaiting)}  |  Turnaround: ${S.formatNumber(sim.avgTurnaround)}  |  Response: ${S.formatNumber(sim.avgResponse)}  |  Util: ${S.formatNumber(sim.utilization)}%  |  Switches: ${sim.contextSwitches}`;

    const tbody = $("tbodyResults");
    tbody.innerHTML = "";
    sim.results.forEach((r) => {
      const tr = document.createElement("tr");
      tr.className = "data-row";
      const vals = [
        r.process.id,
        S.formatNumber(r.process.arrival),
        S.formatNumber(r.process.burst),
        S.formatNumber(r.completion),
        S.formatNumber(r.turnaround),
        S.formatNumber(r.waiting),
        S.formatNumber(r.response),
        S.formatNumber(r.process.priority),
      ];
      vals.forEach((v) => {
        const td = document.createElement("td");
        td.textContent = v;
        tr.appendChild(td);
      });
      const spacer = document.createElement("td");
      spacer.className = "col-spacer";
      tr.appendChild(spacer);
      tbody.appendChild(tr);
    });
    appendFillerRows(tbody, 9, sim.results.length, 18);
  }

  function renderDispatchTable() {
    const sim = state.sim;
    const tbody = $("tbodyDispatch");
    tbody.innerHTML = "";
    sim.timeline.forEach((seg, i) => {
      const tr = document.createElement("tr");
      tr.className = "data-row";
      const vals = [
        String(i + 1).padStart(2, "0"),
        seg.isIdle ? "CPU Idle" : seg.pid,
        S.formatNumber(seg.start),
        S.formatNumber(seg.end),
        S.formatNumber(seg.end - seg.start),
      ];
      vals.forEach((v) => {
        const td = document.createElement("td");
        td.textContent = v;
        tr.appendChild(td);
      });
      const spacer = document.createElement("td");
      spacer.className = "col-spacer";
      tr.appendChild(spacer);
      tbody.appendChild(tr);
    });
    appendFillerRows(tbody, 6, sim.timeline.length, 20);
  }

  function renderLiveAndGantt() {
    const sim = state.sim;
    const t = state.currentTime;
    const frac = sim.totalTime > 0 ? Math.max(0, Math.min(1, t / sim.totalTime)) : 0;
    const tLabel = `T = ${S.formatNumber(t)} / ${S.formatNumber(sim.totalTime)} u`;

    $("simScrubFill").style.width = `${frac * 100}%`;
    $("simScrubLabel").textContent = tLabel;
    $("ganttScrubFill").style.width = `${frac * 100}%`;
    $("ganttScrubLabel").textContent = tLabel;

    let active = null;
    for (const seg of sim.timeline) {
      if (t >= seg.start && t < seg.end) {
        active = seg;
        break;
      }
    }

    const badge = $("cpuBadge");
    if (active && !active.isIdle) {
      badge.style.borderColor = findProcColor(active.pid);
      $("cpuState").textContent = "CPU EXECUTING";
      $("cpuPid").textContent = active.pid;
      const rp = state.processes.find((p) => p.id === active.pid) || null;
      const rem = rp ? S.remainingBurst(rp, sim, t) : 0;
      $("cpuSub").textContent = `Remaining: ${S.formatNumber(rem)} u`;
    } else {
      badge.style.borderColor = "";
      $("cpuState").textContent = "CPU IDLE";
      $("cpuPid").textContent = "IDLE";
      $("cpuSub").textContent = "Waiting for work";
    }

    const newIds = [];
    const doneIds = [];
    for (const r of sim.results) {
      if (r.process.arrival > t && r.completion > t) {
        newIds.push(r.process.id);
      } else if (r.completion <= t) {
        doneIds.push(r.process.id);
      }
    }
    $("queueNew").textContent = `New: ${newIds.length ? newIds.join(", ") : "(none)"}`;
    $("queueDone").textContent = `Terminated: ${doneIds.length ? doneIds.join(", ") : "(none)"}`;

    if (state.algorithm === S.ALGO_RR && state.processes.length > 0) {
      const qIds = S.getRRReadyQueue(state.processes, sim, t);
      $("queueReady").textContent = `Ready Q: ${qIds.length ? qIds.join(" -> ") : "(empty)"}`;
    } else {
      const runPid = active && !active.isIdle ? active.pid : null;
      const readyIds = [];
      for (const r of sim.results) {
        if (runPid && r.process.id === runPid) continue;
        if (r.process.arrival <= t && r.completion > t) {
          readyIds.push(r.process.id);
        }
      }
      $("queueReady").textContent = `Ready Q: ${readyIds.length ? readyIds.join(", ") : "(empty)"}`;
    }

    /* Gantt chart bar */
    $("ganttHeader").textContent =
      `${S.algoInfo(sim.algorithm).fullName}  |  Total Time: ${S.formatNumber(sim.totalTime)} u  |  Segments: ${sim.timeline.length}  |  Context Switches: ${sim.contextSwitches}`;

    const area = $("ganttChartArea");
    area.innerHTML = "";
    if (sim.timeline.length === 0) {
      const empty = document.createElement("div");
      empty.className = "gantt-empty";
      empty.textContent = "No processes to display.";
      area.appendChild(empty);
    } else {
      const total = sim.totalTime > 0 ? sim.totalTime : 1;
      const barWrap = document.createElement("div");
      barWrap.className = "gantt-bar-wrap";
      const ticksWrap = document.createElement("div");
      ticksWrap.className = "gantt-ticks";

      sim.timeline.forEach((seg) => {
        const leftPct = (seg.start / total) * 100;
        const widthPct = ((seg.end - seg.start) / total) * 100;
        const isAct = t >= seg.start && t < seg.end;

        const el = document.createElement("div");
        el.className = "gantt-seg" + (isAct ? " is-active" : "");
        el.style.left = `${leftPct}%`;
        el.style.width = `max(2px, ${widthPct}%)`;
        el.style.background = seg.isIdle ? "var(--idle)" : findProcColor(seg.pid);
        el.textContent = seg.isIdle ? "Idle" : seg.pid;
        el.title = `${seg.isIdle ? "CPU Idle" : seg.pid}: ${S.formatNumber(seg.start)} -> ${S.formatNumber(seg.end)}`;
        barWrap.appendChild(el);

        const tick = document.createElement("span");
        tick.className = "gantt-tick";
        tick.style.left = `${leftPct}%`;
        tick.textContent = S.formatNumber(seg.start);
        ticksWrap.appendChild(tick);
      });

      const endTick = document.createElement("span");
      endTick.className = "gantt-tick tick-end";
      endTick.textContent = S.formatNumber(sim.totalTime);
      ticksWrap.appendChild(endTick);

      area.appendChild(barWrap);
      area.appendChild(ticksWrap);
    }
  }

  function renderComparison() {
    const metrics = [
      { title: "Average Waiting Time", key: "avgWaiting", higherBetter: false },
      { title: "Average Turnaround", key: "avgTurnaround", higherBetter: false },
      { title: "Average Response", key: "avgResponse", higherBetter: false },
      { title: "CPU Utilization (%)", key: "utilization", higherBetter: true },
      { title: "Throughput (p/u)", key: "throughput", higherBetter: true },
    ];

    const grid = $("comparisonGrid");
    grid.innerHTML = "";

    metrics.forEach((m) => {
      const card = document.createElement("div");
      card.className = "comp-card";
      const title = document.createElement("div");
      title.className = "comp-title";
      title.textContent = m.title;
      card.appendChild(title);

      const vals = state.comparisons.map((s) => s[m.key]);
      let maxV = 1e-9;
      let best = m.higherBetter ? -1 : 1e18;
      vals.forEach((v) => {
        if (v > maxV) maxV = v;
        if (m.higherBetter ? v > best : v < best) best = v;
      });

      const maxBarPx = 110;
      const bars = document.createElement("div");
      bars.className = "comp-bars";

      vals.forEach((v, a) => {
        let bh = Math.round((v / maxV) * maxBarPx);
        if (bh < 4 && v > 0) bh = 4;
        const isBest = Math.abs(v - best) < 1e-9;

        const col = document.createElement("div");
        col.className = "comp-bar-col";
        col.innerHTML =
          `<div class="comp-val${isBest ? " is-best" : ""}">${S.formatNumber(v)}</div>` +
          `<div class="comp-rect" style="height:${bh}px;background:${PROC_COLORS[a]}"></div>` +
          `<div class="comp-lbl${isBest ? " is-best" : ""}">${S.algoInfo(a).shortName}</div>`;
        bars.appendChild(col);
      });

      card.appendChild(bars);
      grid.appendChild(card);
    });

    const note = document.createElement("div");
    note.className = "comp-card";
    note.innerHTML =
      `<div class="comp-note-title">INTERPRETING RESULTS</div>` +
      `<div class="comp-note-body">There is no universally best algorithm.\n\n` +
      `SJF reduces average waiting time when bursts are known. Round Robin improves ` +
      `responsiveness and fairness. FCFS avoids starvation but risks the convoy effect. ` +
      `Priority favors critical tasks.</div>`;
    grid.appendChild(note);
  }

  function renderLearn() {
    const body = $("learnBody");
    body.innerHTML = "";

    if (state.learnTab === 0) {
      const grid = document.createElement("div");
      grid.className = "learn-grid";
      for (let i = 0; i < S.ALGO_COUNT; i++) {
        const info = S.algoInfo(i);
        const card = document.createElement("div");
        card.className = "learn-card";
        card.innerHTML =
          `<div class="learn-card-title" style="color:${PROC_COLORS[i]}">${info.fullName}</div>` +
          `<div class="learn-card-kind">${info.kind}</div>` +
          `<div class="learn-card-body">${info.description}\n${LEARN_EXTRA[i][0]}\n${LEARN_EXTRA[i][1]}\n${LEARN_EXTRA[i][2]}</div>`;
        grid.appendChild(card);
      }
      body.appendChild(grid);

      const fcard = document.createElement("div");
      fcard.className = "card formulas-card";
      fcard.innerHTML =
        `<div class="formulas-title">KEY FORMULAS</div>` +
        `<div class="formulas-body">Turnaround = Completion - Arrival    |    Waiting = Turnaround - Burst    |    Response = First Start - Arrival</div>`;
      body.appendChild(fcard);
    } else {
      const gc = document.createElement("div");
      gc.className = "card glossary-card";
      const listHtml = GLOSSARY_TERMS.map(([term, def], i) => {
        const num = String(i + 1).padStart(2, "0");
        const paddedTerm = term.padEnd(16, " ");
        return `<div class="glossary-item">${num}. ${paddedTerm} : ${def}</div>`;
      }).join("");
      gc.innerHTML =
        `<div class="card-heading">SCHEDULING VOCABULARY GLOSSARY</div>` +
        `<div class="glossary-list">${listHtml}</div>`;
      body.appendChild(gc);
    }
  }

  function renderAll() {
    renderDashboard();
    renderProcessManager();
    renderResultsTable();
    renderDispatchTable();
    renderLiveAndGantt();
    renderComparison();
    renderLearn();
  }

  /* Process CRUD */
  function parseCNumber(str) {
    const n = parseFloat(String(str || "").trim());
    return Number.isFinite(n) ? n : 0;
  }

  function handleAddOrUpdate(isUpdate) {
    const id = $("editPid").value.trim().slice(0, 63);
    if (!id) {
      setToast("Process ID cannot be empty.");
      return;
    }

    let arr = parseCNumber($("editArr").value);
    let br = parseCNumber($("editBurst").value);
    const pr = parseCNumber($("editPrio").value);
    if (arr < 0) arr = 0;
    if (br < 1) br = 1;

    if (isUpdate) {
      const sel = state.selectedProcIndex;
      if (sel < 0 || sel >= state.processes.length) {
        setToast("Select a process row to update.");
        return;
      }
      if (state.processes.some((p, i) => i !== sel && p.id === id)) {
        setToast("Process IDs must be unique.");
        return;
      }
      state.processes[sel] = { id, arrival: arr, burst: br, priority: pr };
      recalculate();
      setToast("Process updated.");
    } else {
      if (state.processes.some((p) => p.id === id)) {
        setToast("Process IDs must be unique.");
        return;
      }
      state.processes.push({ id, arrival: arr, burst: br, priority: pr });
      recalculate();
      setToast("Process added.");
    }
  }

  function handleRunLog() {
    const v = S.validateProcesses(state.processes);
    if (!v.ok) {
      setToast(v.error);
      switchPage("processes");
      return;
    }
    recordHistory();
    state.currentTime = 0;
    startPlayback();
    updateSimControlsText();
    switchPage("simulation");
  }

  function downloadFile(filename, content, mimeType) {
    const blob = new Blob([content], { type: mimeType });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
    return blob;
  }

  function wireScrubBar(trackEl) {
    function seek(clientX) {
      if (!state.sim || state.sim.totalTime <= 0) return;
      const rect = trackEl.getBoundingClientRect();
      if (rect.width <= 0) return;
      let frac = (clientX - rect.left) / rect.width;
      if (frac < 0) frac = 0;
      if (frac > 1) frac = 1;
      stopPlayback();
      state.currentTime = Math.floor(frac * state.sim.totalTime * 10 + 0.5) / 10;
      updateSimControlsText();
      renderLiveAndGantt();
    }

    let dragging = false;
    trackEl.addEventListener("pointerdown", (e) => {
      dragging = true;
      trackEl.setPointerCapture(e.pointerId);
      seek(e.clientX);
    });
    trackEl.addEventListener("pointermove", (e) => {
      if (dragging) seek(e.clientX);
    });
    trackEl.addEventListener("pointerup", () => {
      dragging = false;
    });
    trackEl.addEventListener("pointercancel", () => {
      dragging = false;
    });
  }

  function bindEvents() {
    $("btnTheme").addEventListener("click", () => {
      state.dark = !state.dark;
      applyTheme();
    });

    $("btnQuickStart").addEventListener("click", handleRunLog);
    $("btnRunLog").addEventListener("click", handleRunLog);

    $("btnAddProc").addEventListener("click", () => handleAddOrUpdate(false));
    $("btnUpdProc").addEventListener("click", () => handleAddOrUpdate(true));
    $("btnDelProc").addEventListener("click", () => {
      const sel = state.selectedProcIndex;
      if (sel >= 0 && sel < state.processes.length) {
        state.processes.splice(sel, 1);
        state.selectedProcIndex = -1;
        recalculate();
        setToast("Process removed.");
      } else {
        setToast("Select a process row to delete.");
      }
    });

    $("btnSample").addEventListener("click", () => {
      loadSampleProcesses();
      setToast("Sample dataset loaded.");
    });

    $("btnClear").addEventListener("click", () => {
      state.processes = [];
      state.selectedProcIndex = -1;
      state.currentTime = 0;
      stopPlayback();
      recalculate();
      setToast("All processes cleared.");
    });

    $("btnImportCsv").addEventListener("click", () => {
      $("csvFileInput").value = "";
      $("csvFileInput").click();
    });

    $("csvFileInput").addEventListener("change", (e) => {
      const file = e.target.files && e.target.files[0];
      if (!file) return;
      const reader = new FileReader();
      reader.onload = () => {
        const res = S.importCSVString(String(reader.result || ""));
        if (res.ok) {
          state.processes = res.processes;
          state.selectedProcIndex = -1;
          state.currentTime = 0;
          recalculate();
          setToast("Imported processes from CSV.");
        } else {
          setToast(res.error);
        }
      };
      reader.onerror = () => setToast(`Cannot open '${file.name}'.`);
      reader.readAsText(file);
    });

    $("editQuantum").addEventListener("input", () => {
      const q = parseInt($("editQuantum").value, 10);
      if (Number.isFinite(q) && q >= 1 && q !== state.quantum) {
        state.quantum = q;
        recalculate();
      }
    });

    $("btnQDec").addEventListener("click", () => {
      if (state.quantum > 1) {
        state.quantum--;
        recalculate();
        updateSimControlsText();
      }
    });

    $("btnQInc").addEventListener("click", () => {
      state.quantum++;
      recalculate();
      updateSimControlsText();
    });

    $("btnPrioDir").addEventListener("click", () => {
      state.lowPriorityFirst = !state.lowPriorityFirst;
      recalculate();
      updateSimControlsText();
    });

    document.querySelectorAll('[data-action="play"]').forEach((btn) => {
      btn.addEventListener("click", togglePlayback);
    });

    document.querySelectorAll('[data-action="step"]').forEach((btn) => {
      btn.addEventListener("click", () => {
        stopPlayback();
        state.currentTime = Math.floor(state.currentTime) + 1.0;
        if (state.currentTime > state.sim.totalTime) {
          state.currentTime = state.sim.totalTime;
        }
        updateSimControlsText();
        renderLiveAndGantt();
      });
    });

    document.querySelectorAll('[data-action="reset"]').forEach((btn) => {
      btn.addEventListener("click", () => {
        stopPlayback();
        state.currentTime = 0;
        updateSimControlsText();
        renderLiveAndGantt();
      });
    });

    document.querySelectorAll('[data-action="speed"]').forEach((btn) => {
      btn.addEventListener("click", () => {
        if (state.speed < 0.75) state.speed = 1.0;
        else if (state.speed < 1.5) state.speed = 2.0;
        else if (state.speed < 3.0) state.speed = 4.0;
        else state.speed = 0.5;
        updateSimControlsText();
      });
    });

    wireScrubBar($("simScrubTrack"));
    wireScrubBar($("ganttScrubTrack"));

    $("btnOpenGantt").addEventListener("click", () => switchPage("gantt"));

    $("btnExportCsv").addEventListener("click", () => {
      const csv = S.exportCSVString(state.sim);
      downloadFile("cpu-scheduling-results.csv", csv, "text/csv;charset=utf-8");
      setToast("Exported CSV results.");
    });

    $("btnExportHtml").addEventListener("click", () => {
      const html = S.exportHTMLString(state.sim);
      const blob = downloadFile("cpu-scheduling-report.html", html, "text/html;charset=utf-8");
      const previewUrl = URL.createObjectURL(blob);
      window.open(previewUrl, "_blank", "noopener");
      setTimeout(() => URL.revokeObjectURL(previewUrl), 10000);
      setToast("Exported HTML report.");
    });

    $("btnLearnAlgos").addEventListener("click", () => {
      state.learnTab = 0;
      renderLearn();
    });

    $("btnLearnGlossary").addEventListener("click", () => {
      state.learnTab = 1;
      renderLearn();
    });
  }

  function init() {
    buildStaticChrome();
    bindEvents();
    applyTheme();
    loadSampleProcesses();
    updateSimControlsText();
    switchPage("dashboard");
  }

  init();
})();
