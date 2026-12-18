#define _WIN32_IE 0x0500
#define _WIN32_WINNT 0x0501
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "scheduler.h"

#define APP_TITLE "ProcessLab - CPU Scheduling Visualizer"
#define TIMER_PLAYBACK 1001
#define TIMER_TOAST    1002
#define MAX_HISTORY    5

typedef enum {
    PAGE_DASHBOARD = 0,
    PAGE_PROCESSES = 1,
    PAGE_SIMULATION = 2,
    PAGE_GANTT = 3,
    PAGE_COMPARISON = 4,
    PAGE_LEARN = 5,
    PAGE_ABOUT = 6,
    PAGE_COUNT = 7
} Page;

/* Control IDs */
enum {
    ID_NAV_BASE = 100, /* 100..106 */
    ID_BTN_THEME = 120,
    ID_BTN_QUICKSTART = 121,

    /* Dashboard quick algo cards */
    ID_DASH_ALGO_BASE = 130, /* 130..133 */

    /* Process Manager */
    ID_LIST_PROCS = 200,
    ID_EDIT_PID = 201,
    ID_EDIT_ARRIVAL = 202,
    ID_EDIT_BURST = 203,
    ID_EDIT_PRIO = 204,
    ID_BTN_ADD_PROC = 205,
    ID_BTN_UPD_PROC = 206,
    ID_BTN_DEL_PROC = 207,
    ID_BTN_SAMPLE = 208,
    ID_BTN_CLEAR = 209,
    ID_BTN_IMPORT_CSV = 210,

    /* Simulation Page */
    ID_ALGO_BASE = 300, /* 300..303 */
    ID_EDIT_QUANTUM = 310,
    ID_BTN_Q_DEC = 311,
    ID_BTN_Q_INC = 312,
    ID_BTN_PRIO_DIR = 313,
    ID_BTN_RUN_LOG = 314,
    ID_BTN_PLAY = 315,
    ID_BTN_STEP = 316,
    ID_BTN_RESET = 317,
    ID_BTN_SPEED = 318,
    ID_BTN_EXPORT_CSV = 319,
    ID_BTN_EXPORT_HTML = 320,
    ID_BTN_OPEN_GANTT = 321,
    ID_LIST_RESULTS = 322,

    /* Gantt Page */
    ID_LIST_DISPATCH = 400,

    /* Learn Page */
    ID_BTN_LEARN_ALGOS = 500,
    ID_BTN_LEARN_GLOSSARY = 501
};

typedef struct {
    Algorithm algo;
    size_t proc_count;
    char time_str[16];
    double avg_waiting;
} HistoryEntry;

typedef struct {
    HWND hwnd;
    HFONT font_ui;
    HFONT font_bold;
    HFONT font_title;
    HFONT font_small;
    HFONT font_big;

    bool dark;
    Page page;
    int learn_tab; /* 0 = Algorithms, 1 = Glossary & Formulas */

    Process *processes;
    size_t process_count;
    size_t process_cap;

    Algorithm algorithm;
    int quantum;
    bool low_priority_first;

    double current_time;
    bool playing;
    double speed;
    char toast[256];

    HistoryEntry history[MAX_HISTORY];
    size_t history_count;

    Simulation sim;
    Simulation comparisons[ALGO_COUNT];

    /* Child controls */
    HWND nav_btns[PAGE_COUNT];
    HWND btn_theme;
    HWND btn_quickstart;
    HWND dash_algo_btns[ALGO_COUNT];

    HWND list_procs;
    HWND edit_pid, edit_arr, edit_burst, edit_prio;
    HWND btn_add, btn_upd, btn_del, btn_sample, btn_clear, btn_import;

    HWND algo_btns[ALGO_COUNT];
    HWND edit_quantum, btn_q_dec, btn_q_inc, btn_prio_dir;
    HWND btn_run_log, btn_play, btn_step, btn_reset, btn_speed;
    HWND btn_exp_csv, btn_exp_html, btn_open_gantt;
    HWND list_results;

    HWND list_dispatch;
    HWND btn_learn_algos, btn_learn_glossary;

    RECT scrub_rect;
} App;

static App g_app;

static const COLORREF PROC_COLORS[8] = {
    RGB(139, 124, 255),
    RGB(79, 209, 223),
    RGB(87, 154, 255),
    RGB(244, 184, 96),
    RGB(242, 119, 165),
    RGB(110, 211, 154),
    RGB(187, 130, 237),
    RGB(239, 134, 98)
};

static const char *NAV_LABELS[PAGE_COUNT] = {
    "Dashboard",
    "Process Manager",
    "Run Simulation",
    "Gantt Chart",
    "Comparison",
    "Learn",
    "About"
};

/* Theme color helpers */
static COLORREF col_bg(void)      { return g_app.dark ? RGB(11, 15, 28)   : RGB(244, 246, 252); }
static COLORREF col_sidebar(void) { return g_app.dark ? RGB(16, 22, 40)   : RGB(255, 255, 255); }
static COLORREF col_card(void)    { return g_app.dark ? RGB(22, 30, 52)   : RGB(255, 255, 255); }
static COLORREF col_card2(void)   { return g_app.dark ? RGB(28, 38, 65)   : RGB(236, 240, 250); }
static COLORREF col_border(void)  { return g_app.dark ? RGB(46, 59, 94)   : RGB(214, 221, 236); }
static COLORREF col_text(void)    { return g_app.dark ? RGB(238, 242, 255) : RGB(21, 32, 56); }
static COLORREF col_muted(void)   { return g_app.dark ? RGB(148, 163, 198) : RGB(96, 110, 138); }
static COLORREF col_accent(void)  { return RGB(139, 124, 255); }
static COLORREF col_idle(void)    { return g_app.dark ? RGB(42, 51, 77)   : RGB(205, 213, 228); }

static void set_toast(const char *msg) {
    snprintf(g_app.toast, sizeof(g_app.toast), "%s", msg);
    KillTimer(g_app.hwnd, TIMER_TOAST);
    SetTimer(g_app.hwnd, TIMER_TOAST, 2800, NULL);
}

static bool ensure_proc_cap(size_t needed) {
    if (needed <= g_app.process_cap) return true;
    size_t nc = g_app.process_cap == 0 ? 8 : g_app.process_cap * 2;
    while (nc < needed) nc *= 2;
    Process *grown = (Process *)realloc(g_app.processes, nc * sizeof(Process));
    if (!grown) return false;
    g_app.processes = grown;
    g_app.process_cap = nc;
    return true;
}

static void populate_process_listview(void) {
    ListView_DeleteAllItems(g_app.list_procs);
    for (size_t i = 0; i < g_app.process_count; i++) {
        const Process *p = &g_app.processes[i];
        char arr[24], br[24], pr[24];
        scheduler_format_number(p->arrival, arr, sizeof(arr));
        scheduler_format_number(p->burst, br, sizeof(br));
        scheduler_format_number(p->priority, pr, sizeof(pr));

        LVITEMA item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIF_TEXT;
        item.iItem = (int)i;
        item.pszText = (LPSTR)p->id;
        ListView_InsertItem(g_app.list_procs, &item);
        ListView_SetItemText(g_app.list_procs, (int)i, 1, arr);
        ListView_SetItemText(g_app.list_procs, (int)i, 2, br);
        ListView_SetItemText(g_app.list_procs, (int)i, 3, pr);
    }
}

static void populate_results_listview(void) {
    ListView_DeleteAllItems(g_app.list_results);
    for (size_t i = 0; i < g_app.sim.results_len; i++) {
        const ProcessResult *r = &g_app.sim.results[i];
        char arr[24], br[24], cmp[24], tat[24], wt[24], rt[24], pr[24];
        scheduler_format_number(r->process.arrival, arr, sizeof(arr));
        scheduler_format_number(r->process.burst, br, sizeof(br));
        scheduler_format_number(r->completion, cmp, sizeof(cmp));
        scheduler_format_number(r->turnaround, tat, sizeof(tat));
        scheduler_format_number(r->waiting, wt, sizeof(wt));
        scheduler_format_number(r->response, rt, sizeof(rt));
        scheduler_format_number(r->process.priority, pr, sizeof(pr));

        LVITEMA item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIF_TEXT;
        item.iItem = (int)i;
        item.pszText = (LPSTR)r->process.id;
        ListView_InsertItem(g_app.list_results, &item);
        ListView_SetItemText(g_app.list_results, (int)i, 1, arr);
        ListView_SetItemText(g_app.list_results, (int)i, 2, br);
        ListView_SetItemText(g_app.list_results, (int)i, 3, cmp);
        ListView_SetItemText(g_app.list_results, (int)i, 4, tat);
        ListView_SetItemText(g_app.list_results, (int)i, 5, wt);
        ListView_SetItemText(g_app.list_results, (int)i, 6, rt);
        ListView_SetItemText(g_app.list_results, (int)i, 7, pr);
    }
}

static void populate_dispatch_listview(void) {
    ListView_DeleteAllItems(g_app.list_dispatch);
    for (size_t i = 0; i < g_app.sim.timeline_len; i++) {
        const Segment *s = &g_app.sim.timeline[i];
        char idx_s[16], st[24], en[24], dur[24];
        snprintf(idx_s, sizeof(idx_s), "%02lu", (unsigned long)(i + 1));
        scheduler_format_number(s->start, st, sizeof(st));
        scheduler_format_number(s->end, en, sizeof(en));
        scheduler_format_number(s->end - s->start, dur, sizeof(dur));

        LVITEMA item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIF_TEXT;
        item.iItem = (int)i;
        item.pszText = idx_s;
        ListView_InsertItem(g_app.list_dispatch, &item);
        ListView_SetItemText(g_app.list_dispatch, (int)i, 1, (LPSTR)(s->is_idle ? "CPU Idle" : s->pid));
        ListView_SetItemText(g_app.list_dispatch, (int)i, 2, st);
        ListView_SetItemText(g_app.list_dispatch, (int)i, 3, en);
        ListView_SetItemText(g_app.list_dispatch, (int)i, 4, dur);
    }
}

static void apply_listview_theme(HWND lv) {
    ListView_SetBkColor(lv, col_card());
    ListView_SetTextBkColor(lv, col_card());
    ListView_SetTextColor(lv, col_text());
}

static void recalculate(void) {
    ScheduleOptions opts;
    opts.quantum = g_app.quantum;
    opts.low_priority_first = g_app.low_priority_first;

    scheduler_free_simulation(&g_app.sim);
    g_app.sim = scheduler_run(g_app.processes, g_app.process_count, g_app.algorithm, opts);

    for (int i = 0; i < ALGO_COUNT; i++) {
        scheduler_free_simulation(&g_app.comparisons[i]);
        g_app.comparisons[i] = scheduler_run(g_app.processes, g_app.process_count, (Algorithm)i, opts);
    }

    if (g_app.current_time > g_app.sim.total_time) {
        g_app.current_time = 0.0;
    }

    populate_process_listview();
    populate_results_listview();
    populate_dispatch_listview();
}

static void load_sample_processes(void) {
    static const Process sample[4] = {
        {"P1", 0, 7, 3},
        {"P2", 2, 4, 1},
        {"P3", 4, 1, 4},
        {"P4", 5, 4, 2}
    };
    if (!ensure_proc_cap(4)) return;
    memcpy(g_app.processes, sample, sizeof(sample));
    g_app.process_count = 4;
    g_app.current_time = 0.0;
    g_app.playing = false;
    KillTimer(g_app.hwnd, TIMER_PLAYBACK);
    recalculate();
}

static void record_history(void) {
    if (g_app.history_count >= MAX_HISTORY) {
        memmove(&g_app.history[1], &g_app.history[0], (MAX_HISTORY - 1) * sizeof(HistoryEntry));
    } else {
        if (g_app.history_count > 0) {
            memmove(&g_app.history[1], &g_app.history[0], g_app.history_count * sizeof(HistoryEntry));
        }
        g_app.history_count++;
    }
    HistoryEntry *e = &g_app.history[0];
    e->algo = g_app.algorithm;
    e->proc_count = g_app.process_count;
    e->avg_waiting = g_app.sim.avg_waiting;
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    if (tm_info) strftime(e->time_str, sizeof(e->time_str), "%H:%M", tm_info);
    else snprintf(e->time_str, sizeof(e->time_str), "--:--");
}

static void update_sim_controls_text(void) {
    char q_buf[16];
    snprintf(q_buf, sizeof(q_buf), "%d", g_app.quantum);
    SetWindowTextA(g_app.edit_quantum, q_buf);
    SetWindowTextA(g_app.btn_prio_dir,
                   g_app.low_priority_first ? "Rule: Larger # First" : "Rule: Smaller # First");
    SetWindowTextA(g_app.btn_play, g_app.playing ? "Pause" : "Play");
    char spd_buf[24];
    scheduler_format_number(g_app.speed, spd_buf, sizeof(spd_buf));
    char spd_lbl[32];
    snprintf(spd_lbl, sizeof(spd_lbl), "Speed: %sx", spd_buf);
    SetWindowTextA(g_app.btn_speed, spd_lbl);
    SetWindowTextA(g_app.btn_theme, g_app.dark ? "Light Theme" : "Dark Theme");

    for (int i = 0; i < ALGO_COUNT; i++) {
        char lbl[32];
        snprintf(lbl, sizeof(lbl), "%s%s",
                 g_app.algorithm == (Algorithm)i ? "* " : "",
                 scheduler_algo_info((Algorithm)i)->short_name);
        SetWindowTextA(g_app.algo_btns[i], lbl);
    }
}

static void update_control_visibility(void) {
    Page p = g_app.page;

    for (int i = 0; i < ALGO_COUNT; i++) {
        ShowWindow(g_app.dash_algo_btns[i], p == PAGE_DASHBOARD ? SW_SHOW : SW_HIDE);
    }

    int show_pm = (p == PAGE_PROCESSES) ? SW_SHOW : SW_HIDE;
    ShowWindow(g_app.list_procs, show_pm);
    ShowWindow(g_app.edit_pid, show_pm);
    ShowWindow(g_app.edit_arr, show_pm);
    ShowWindow(g_app.edit_burst, show_pm);
    ShowWindow(g_app.edit_prio, show_pm);
    ShowWindow(g_app.btn_add, show_pm);
    ShowWindow(g_app.btn_upd, show_pm);
    ShowWindow(g_app.btn_del, show_pm);
    ShowWindow(g_app.btn_sample, show_pm);
    ShowWindow(g_app.btn_clear, show_pm);
    ShowWindow(g_app.btn_import, show_pm);

    int show_sim = (p == PAGE_SIMULATION) ? SW_SHOW : SW_HIDE;
    for (int i = 0; i < ALGO_COUNT; i++) ShowWindow(g_app.algo_btns[i], show_sim);
    int show_rr = (p == PAGE_SIMULATION && g_app.algorithm == ALGO_RR) ? SW_SHOW : SW_HIDE;
    ShowWindow(g_app.edit_quantum, show_rr);
    ShowWindow(g_app.btn_q_dec, show_rr);
    ShowWindow(g_app.btn_q_inc, show_rr);
    ShowWindow(g_app.btn_prio_dir, (p == PAGE_SIMULATION && g_app.algorithm == ALGO_PRIORITY) ? SW_SHOW : SW_HIDE);

    ShowWindow(g_app.btn_run_log, show_sim);
    ShowWindow(g_app.btn_exp_csv, show_sim);
    ShowWindow(g_app.btn_exp_html, show_sim);
    ShowWindow(g_app.btn_open_gantt, show_sim);
    ShowWindow(g_app.list_results, show_sim);

    int show_play = (p == PAGE_SIMULATION || p == PAGE_GANTT) ? SW_SHOW : SW_HIDE;
    ShowWindow(g_app.btn_play, show_play);
    ShowWindow(g_app.btn_step, show_play);
    ShowWindow(g_app.btn_reset, show_play);
    ShowWindow(g_app.btn_speed, show_play);

    ShowWindow(g_app.list_dispatch, p == PAGE_GANTT ? SW_SHOW : SW_HIDE);

    int show_learn = (p == PAGE_LEARN) ? SW_SHOW : SW_HIDE;
    ShowWindow(g_app.btn_learn_algos, show_learn);
    ShowWindow(g_app.btn_learn_glossary, show_learn);
}

static void layout_controls(int w, int h) {
    int sb_w = 200;
    int top_h = 52;
    int cx = sb_w + 20;
    int cw = w - cx - 20;
    if (cw < 400) cw = 400;

    for (int i = 0; i < PAGE_COUNT; i++) {
        MoveWindow(g_app.nav_btns[i], 14, 76 + i * 42, sb_w - 28, 34, TRUE);
    }
    MoveWindow(g_app.btn_theme, w - 250, 11, 104, 30, TRUE);
    MoveWindow(g_app.btn_quickstart, w - 136, 11, 120, 30, TRUE);

    /* Dashboard algorithm cards */
    int card_w = (cw - 36) / 4;
    for (int i = 0; i < ALGO_COUNT; i++) {
        MoveWindow(g_app.dash_algo_btns[i], cx + i * (card_w + 12) + 12, top_h + 332, card_w - 24, 28, TRUE);
    }

    /* Process Manager */
    int pm_y = top_h + 88;
    MoveWindow(g_app.edit_pid,   cx + 12,  pm_y + 30, 90, 26, TRUE);
    MoveWindow(g_app.edit_arr,   cx + 114, pm_y + 30, 80, 26, TRUE);
    MoveWindow(g_app.edit_burst, cx + 206, pm_y + 30, 80, 26, TRUE);
    MoveWindow(g_app.edit_prio,  cx + 298, pm_y + 30, 80, 26, TRUE);
    MoveWindow(g_app.btn_add,    cx + 392, pm_y + 28, 92, 28, TRUE);
    MoveWindow(g_app.btn_upd,    cx + 492, pm_y + 28, 106, 28, TRUE);
    MoveWindow(g_app.btn_del,    cx + 606, pm_y + 28, 106, 28, TRUE);
    MoveWindow(g_app.btn_sample, cx + 12,  pm_y + 66, 116, 28, TRUE);
    MoveWindow(g_app.btn_clear,  cx + 136, pm_y + 66, 92, 28, TRUE);
    MoveWindow(g_app.btn_import, cx + 236, pm_y + 66, 110, 28, TRUE);

    int list_h = h - (pm_y + 118) - 24;
    if (list_h < 140) list_h = 140;
    MoveWindow(g_app.list_procs, cx, pm_y + 112, cw, list_h, TRUE);

    /* Simulation Page */
    int sim_top = top_h + 68;
    for (int i = 0; i < ALGO_COUNT; i++) {
        MoveWindow(g_app.algo_btns[i], cx + 14 + i * 98, sim_top + 30, 90, 28, TRUE);
    }
    MoveWindow(g_app.btn_q_dec,    cx + 430, sim_top + 30, 28, 28, TRUE);
    MoveWindow(g_app.edit_quantum, cx + 462, sim_top + 31, 46, 26, TRUE);
    MoveWindow(g_app.btn_q_inc,    cx + 512, sim_top + 30, 28, 28, TRUE);
    MoveWindow(g_app.btn_prio_dir, cx + 430, sim_top + 30, 155, 28, TRUE);
    MoveWindow(g_app.btn_run_log,  cx + cw - 134, sim_top + 28, 120, 30, TRUE);

    if (g_app.page == PAGE_SIMULATION) {
        int ctrl_y = sim_top + 228;
        MoveWindow(g_app.btn_reset, cx + 14,  ctrl_y, 68, 28, TRUE);
        MoveWindow(g_app.btn_play,  cx + 88,  ctrl_y, 68, 28, TRUE);
        MoveWindow(g_app.btn_step,  cx + 162, ctrl_y, 76, 28, TRUE);
        MoveWindow(g_app.btn_speed, cx + 244, ctrl_y, 90, 28, TRUE);
        SetRect(&g_app.scrub_rect, cx + 348, ctrl_y + 6, cx + cw - 20, ctrl_y + 22);

        int res_y = ctrl_y + 58;
        MoveWindow(g_app.btn_open_gantt, cx + cw - 360, res_y - 34, 126, 26, TRUE);
        MoveWindow(g_app.btn_exp_csv,    cx + cw - 226, res_y - 34, 102, 26, TRUE);
        MoveWindow(g_app.btn_exp_html,   cx + cw - 116, res_y - 34, 106, 26, TRUE);
        int res_h = h - res_y - 20;
        if (res_h < 130) res_h = 130;
        MoveWindow(g_app.list_results, cx, res_y, cw, res_h, TRUE);
    } else if (g_app.page == PAGE_GANTT) {
        int ctrl_y = top_h + 230;
        MoveWindow(g_app.btn_reset, cx + 14,  ctrl_y, 68, 28, TRUE);
        MoveWindow(g_app.btn_play,  cx + 88,  ctrl_y, 68, 28, TRUE);
        MoveWindow(g_app.btn_step,  cx + 162, ctrl_y, 76, 28, TRUE);
        MoveWindow(g_app.btn_speed, cx + 244, ctrl_y, 90, 28, TRUE);
        SetRect(&g_app.scrub_rect, cx + 348, ctrl_y + 6, cx + cw - 20, ctrl_y + 22);

        int disp_y = ctrl_y + 64;
        int disp_h = h - disp_y - 20;
        if (disp_h < 140) disp_h = 140;
        MoveWindow(g_app.list_dispatch, cx, disp_y, cw, disp_h, TRUE);
    }

    MoveWindow(g_app.btn_learn_algos,    cx,       top_h + 68, 160, 28, TRUE);
    MoveWindow(g_app.btn_learn_glossary, cx + 170, top_h + 68, 180, 28, TRUE);
}

static void switch_page(Page p) {
    g_app.page = p;
    RECT rc;
    GetClientRect(g_app.hwnd, &rc);
    layout_controls(rc.right, rc.bottom);
    update_control_visibility();
    InvalidateRect(g_app.hwnd, NULL, FALSE);
}

/* GDI drawing helpers */
static void fill_solid(HDC hdc, RECT rc, COLORREF color) {
    HBRUSH br = CreateSolidBrush(color);
    FillRect(hdc, &rc, br);
    DeleteObject(br);
}

static void draw_card(HDC hdc, RECT rc, COLORREF bg, COLORREF border) {
    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ old_b = SelectObject(hdc, br);
    HGDIOBJ old_p = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 10, 10);
    SelectObject(hdc, old_b);
    SelectObject(hdc, old_p);
    DeleteObject(br);
    DeleteObject(pen);
}

static void draw_text_line(HDC hdc, int x, int y, const char *txt, HFONT font, COLORREF color) {
    HGDIOBJ old_f = SelectObject(hdc, font);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    TextOutA(hdc, x, y, txt, (int)strlen(txt));
    SelectObject(hdc, old_f);
}

static void draw_text_box(HDC hdc, RECT rc, const char *txt, HFONT font, COLORREF color, UINT flags) {
    HGDIOBJ old_f = SelectObject(hdc, font);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextA(hdc, txt, -1, &rc, flags | DT_WORDBREAK);
    SelectObject(hdc, old_f);
}

static int find_proc_color_index(const char *pid) {
    for (size_t i = 0; i < g_app.process_count; i++) {
        if (strcmp(g_app.processes[i].id, pid) == 0) return (int)(i % 8);
    }
    return 0;
}

static void draw_scrub_bar(HDC hdc) {
    RECT r = g_app.scrub_rect;
    draw_card(hdc, r, col_card2(), col_border());
    double frac = g_app.sim.total_time > 0.0 ? g_app.current_time / g_app.sim.total_time : 0.0;
    if (frac < 0.0) frac = 0.0;
    if (frac > 1.0) frac = 1.0;

    RECT fill = {r.left + 2, r.top + 2, r.left + 2 + (int)((r.right - r.left - 4) * frac), r.bottom - 2};
    if (fill.right > fill.left) fill_solid(hdc, fill, col_accent());

    char lbl[48], cur_s[16], tot_s[16];
    scheduler_format_number(g_app.current_time, cur_s, sizeof(cur_s));
    scheduler_format_number(g_app.sim.total_time, tot_s, sizeof(tot_s));
    snprintf(lbl, sizeof(lbl), "T = %s / %s u", cur_s, tot_s);
    draw_text_line(hdc, r.left + 8, r.top - 18, lbl, g_app.font_small, col_muted());
}

static void paint_dashboard(HDC hdc, int cx, int cw, int top_y) {
    draw_text_line(hdc, cx, top_y, "OVERVIEW / LIVE WORKSPACE", g_app.font_small, col_accent());
    draw_text_line(hdc, cx, top_y + 18, "CPU Scheduling Visualizer", g_app.font_title, col_text());

    /* 5 KPI cards */
    int kw = (cw - 48) / 5;
    int ky = top_y + 56;
    char v_cnt[16], v_wait[24], v_turn[24], v_util[24], v_thru[24];
    snprintf(v_cnt, sizeof(v_cnt), "%lu", (unsigned long)g_app.process_count);
    scheduler_format_number(g_app.sim.avg_waiting, v_wait, sizeof(v_wait));
    scheduler_format_number(g_app.sim.avg_turnaround, v_turn, sizeof(v_turn));
    scheduler_format_number(g_app.sim.utilization, v_util, sizeof(v_util));
    scheduler_format_number(g_app.sim.throughput, v_thru, sizeof(v_thru));
    strcat(v_util, "%");

    const char *k_titles[5] = {"TOTAL PROCESSES", "AVG. WAITING", "AVG. TURNAROUND", "CPU UTILIZATION", "THROUGHPUT"};
    const char *k_vals[5] = {v_cnt, v_wait, v_turn, v_util, v_thru};
    const char *k_subs[5] = {"in workload", "time units", "time units", "busy time", "procs / unit"};

    for (int i = 0; i < 5; i++) {
        RECT kc = {cx + i * (kw + 12), ky, cx + i * (kw + 12) + kw, ky + 94};
        draw_card(hdc, kc, col_card(), col_border());
        RECT bar = {kc.left + 12, kc.top + 10, kc.left + 44, kc.top + 14};
        fill_solid(hdc, bar, PROC_COLORS[i]);
        draw_text_line(hdc, kc.left + 12, kc.top + 20, k_titles[i], g_app.font_small, col_muted());
        draw_text_line(hdc, kc.left + 12, kc.top + 40, k_vals[i], g_app.font_big, col_text());
        draw_text_line(hdc, kc.left + 12, kc.top + 72, k_subs[i], g_app.font_small, col_muted());
    }

    /* 4 Algorithm Cards */
    int ay = ky + 114;
    draw_text_line(hdc, cx, ay, "SCHEDULING TOOLKIT -- Four ways to schedule", g_app.font_bold, col_text());
    int aw = (cw - 36) / 4;
    for (int i = 0; i < ALGO_COUNT; i++) {
        const AlgorithmInfo *info = scheduler_algo_info((Algorithm)i);
        RECT ac = {cx + i * (aw + 12), ay + 26, cx + i * (aw + 12) + aw, ay + 196};
        draw_card(hdc, ac, col_card(), col_border());
        RECT strip = {ac.left, ac.top, ac.right, ac.top + 4};
        fill_solid(hdc, strip, PROC_COLORS[i]);
        draw_text_line(hdc, ac.left + 12, ac.top + 14, info->full_name, g_app.font_bold, col_text());
        draw_text_line(hdc, ac.left + 12, ac.top + 36, info->kind, g_app.font_small, PROC_COLORS[i]);
        RECT desc_rc = {ac.left + 12, ac.top + 56, ac.right - 12, ac.top + 130};
        draw_text_box(hdc, desc_rc, info->description, g_app.font_small, col_muted(), DT_LEFT);
    }

    /* Activity History + Active Policy */
    int hy = ay + 214;
    RECT hc = {cx, hy, cx + cw, hy + 166};
    draw_card(hdc, hc, col_card(), col_border());
    draw_text_line(hdc, hc.left + 16, hc.top + 14, "RECENT SIMULATION RUNS", g_app.font_bold, col_text());
    if (g_app.history_count == 0) {
        draw_text_line(hdc, hc.left + 16, hc.top + 46,
                       "No simulation runs logged yet. Click 'Quick Start' or 'Run Simulation' to begin.",
                       g_app.font_ui, col_muted());
    } else {
        for (size_t i = 0; i < g_app.history_count; i++) {
            const HistoryEntry *e = &g_app.history[i];
            char aw_s[16], line[160];
            scheduler_format_number(e->avg_waiting, aw_s, sizeof(aw_s));
            snprintf(line, sizeof(line), "[%s]  %s  --  %lu processes  |  Avg. waiting: %s units",
                     e->time_str, scheduler_algo_info(e->algo)->full_name,
                     (unsigned long)e->proc_count, aw_s);
            draw_text_line(hdc, hc.left + 16, hc.top + 44 + (int)i * 22, line, g_app.font_ui, col_text());
        }
    }
}

static void paint_process_manager(HDC hdc, int cx, int cw, int top_y) {
    draw_text_line(hdc, cx, top_y, "WORKLOAD / PROCESS INPUT", g_app.font_small, col_accent());
    draw_text_line(hdc, cx, top_y + 18, "Process Manager", g_app.font_title, col_text());

    RECT panel = {cx, top_y + 52, cx + cw, top_y + 172};
    draw_card(hdc, panel, col_card(), col_border());

    double tot_burst = 0.0;
    for (size_t i = 0; i < g_app.process_count; i++) tot_burst += g_app.processes[i].burst;
    char tb[24], summary[160];
    scheduler_format_number(tot_burst, tb, sizeof(tb));
    snprintf(summary, sizeof(summary), "Processes: %lu   |   Total CPU burst: %s units   |   Priority: 1 = highest (default)",
             (unsigned long)g_app.process_count, tb);
    draw_text_line(hdc, cx + 12, top_y + 62, summary, g_app.font_small, col_muted());

    draw_text_line(hdc, cx + 12,  top_y + 88, "Process ID", g_app.font_small, col_muted());
    draw_text_line(hdc, cx + 114, top_y + 88, "Arrival",    g_app.font_small, col_muted());
    draw_text_line(hdc, cx + 206, top_y + 88, "Burst",      g_app.font_small, col_muted());
    draw_text_line(hdc, cx + 298, top_y + 88, "Priority",   g_app.font_small, col_muted());
}

static void paint_simulation(HDC hdc, int cx, int cw, int top_y) {
    draw_text_line(hdc, cx, top_y, "SIMULATION / EXECUTION LAB", g_app.font_small, col_accent());
    draw_text_line(hdc, cx, top_y + 18, "Run Simulation", g_app.font_title, col_text());

    int sim_top = top_y + 52;
    RECT cfg = {cx, sim_top, cx + cw, sim_top + 74};
    draw_card(hdc, cfg, col_card(), col_border());
    draw_text_line(hdc, cx + 14, sim_top + 8, "01 -- SCHEDULING POLICY", g_app.font_small, col_muted());
    if (g_app.algorithm == ALGO_RR) {
        draw_text_line(hdc, cx + 430, sim_top + 8, "Time Quantum", g_app.font_small, col_muted());
    } else if (g_app.algorithm == ALGO_PRIORITY) {
        draw_text_line(hdc, cx + 430, sim_top + 8, "Priority Direction", g_app.font_small, col_muted());
    }

    RECT live = {cx, sim_top + 84, cx + cw, sim_top + 272};
    draw_card(hdc, live, col_card(), col_border());
    draw_text_line(hdc, cx + 14, sim_top + 94, "02 -- LIVE EXECUTION & QUEUES", g_app.font_small, col_muted());

    const Segment *active = NULL;
    for (size_t i = 0; i < g_app.sim.timeline_len; i++) {
        if (g_app.current_time >= g_app.sim.timeline[i].start &&
            g_app.current_time < g_app.sim.timeline[i].end) {
            active = &g_app.sim.timeline[i];
            break;
        }
    }

    /* CPU Core badge */
    RECT cpu_rc = {cx + 14, sim_top + 118, cx + 224, sim_top + 210};
    draw_card(hdc, cpu_rc, col_card2(), (active && !active->is_idle) ? PROC_COLORS[find_proc_color_index(active->pid)] : col_border());
    draw_text_line(hdc, cpu_rc.left + 12, cpu_rc.top + 10,
                   (active && !active->is_idle) ? "CPU EXECUTING" : "CPU IDLE",
                   g_app.font_small, col_muted());
    draw_text_line(hdc, cpu_rc.left + 12, cpu_rc.top + 30,
                   (active && !active->is_idle) ? active->pid : "IDLE",
                   g_app.font_big, col_text());

    if (active && !active->is_idle) {
        const Process *rp = NULL;
        for (size_t i = 0; i < g_app.process_count; i++) {
            if (strcmp(g_app.processes[i].id, active->pid) == 0) { rp = &g_app.processes[i]; break; }
        }
        char rem_s[16], info_s[64];
        scheduler_format_number(rp ? scheduler_remaining_burst(rp, &g_app.sim, g_app.current_time) : 0.0, rem_s, sizeof(rem_s));
        snprintf(info_s, sizeof(info_s), "Remaining: %s u", rem_s);
        draw_text_line(hdc, cpu_rc.left + 12, cpu_rc.top + 66, info_s, g_app.font_small, col_muted());
    } else {
        draw_text_line(hdc, cpu_rc.left + 12, cpu_rc.top + 66, "Waiting for work", g_app.font_small, col_muted());
    }

    /* Queues text summary */
    char new_buf[256] = "New: ";
    char ready_buf[256] = "Ready Q: ";
    char done_buf[256] = "Terminated: ";
    int nc = 0, dc = 0;
    for (size_t i = 0; i < g_app.sim.results_len; i++) {
        const ProcessResult *r = &g_app.sim.results[i];
        if (r->process.arrival > g_app.current_time && r->completion > g_app.current_time) {
            if (nc++ > 0) strcat(new_buf, ", ");
            strncat(new_buf, r->process.id, sizeof(new_buf) - strlen(new_buf) - 1);
        } else if (r->completion <= g_app.current_time) {
            if (dc++ > 0) strcat(done_buf, ", ");
            strncat(done_buf, r->process.id, sizeof(done_buf) - strlen(done_buf) - 1);
        }
    }
    if (nc == 0) strcat(new_buf, "(none)");
    if (dc == 0) strcat(done_buf, "(none)");

    if (g_app.algorithm == ALGO_RR && g_app.process_count > 0) {
        char (*q_ids)[MAX_PID_LEN] = (char (*)[MAX_PID_LEN])calloc(g_app.process_count, sizeof(*q_ids));
        if (q_ids) {
            size_t ql = scheduler_get_rr_ready_queue(g_app.processes, g_app.process_count,
                                                     &g_app.sim, g_app.current_time, q_ids, g_app.process_count);
            if (ql == 0) strcat(ready_buf, "(empty)");
            for (size_t q = 0; q < ql; q++) {
                if (q > 0) strcat(ready_buf, " -> ");
                strncat(ready_buf, q_ids[q], sizeof(ready_buf) - strlen(ready_buf) - 1);
            }
            free(q_ids);
        }
    } else {
        const char *run_pid = (active && !active->is_idle) ? active->pid : NULL;
        int rc_cnt = 0;
        for (size_t i = 0; i < g_app.sim.results_len; i++) {
            const ProcessResult *r = &g_app.sim.results[i];
            if (run_pid && strcmp(r->process.id, run_pid) == 0) continue;
            if (r->process.arrival <= g_app.current_time && r->completion > g_app.current_time) {
                if (rc_cnt++ > 0) strcat(ready_buf, ", ");
                strncat(ready_buf, r->process.id, sizeof(ready_buf) - strlen(ready_buf) - 1);
            }
        }
        if (rc_cnt == 0) strcat(ready_buf, "(empty)");
    }

    draw_text_line(hdc, cx + 240, sim_top + 122, new_buf,   g_app.font_ui, col_text());
    draw_text_line(hdc, cx + 240, sim_top + 150, ready_buf, g_app.font_ui, col_text());
    draw_text_line(hdc, cx + 240, sim_top + 178, done_buf,  g_app.font_ui, col_text());

    draw_scrub_bar(hdc);

    /* Results header + summary metrics */
    char aw[16], at[16], ar[16], ut[16], th[16], summary[200];
    scheduler_format_number(g_app.sim.avg_waiting, aw, sizeof(aw));
    scheduler_format_number(g_app.sim.avg_turnaround, at, sizeof(at));
    scheduler_format_number(g_app.sim.avg_response, ar, sizeof(ar));
    scheduler_format_number(g_app.sim.utilization, ut, sizeof(ut));
    scheduler_format_number(g_app.sim.throughput, th, sizeof(th));
    snprintf(summary, sizeof(summary),
             "03 -- RESULTS  |  Avg Wait: %s  |  Turnaround: %s  |  Response: %s  |  Util: %s%%  |  Switches: %d",
             aw, at, ar, ut, g_app.sim.context_switches);
    draw_text_line(hdc, cx, sim_top + 286, summary, g_app.font_small, col_text());
}

static void paint_gantt(HDC hdc, int cx, int cw, int top_y) {
    draw_text_line(hdc, cx, top_y, "VISUALIZATION / EXECUTION TIMELINE", g_app.font_small, col_accent());
    draw_text_line(hdc, cx, top_y + 18, "Gantt Chart", g_app.font_title, col_text());

    RECT card = {cx, top_y + 52, cx + cw, top_y + 264};
    draw_card(hdc, card, col_card(), col_border());

    char hdr[160], tot_s[16];
    scheduler_format_number(g_app.sim.total_time, tot_s, sizeof(tot_s));
    snprintf(hdr, sizeof(hdr), "%s  |  Total Time: %s u  |  Segments: %lu  |  Context Switches: %d",
             scheduler_algo_info(g_app.sim.algorithm)->full_name,
             tot_s, (unsigned long)g_app.sim.timeline_len, g_app.sim.context_switches);
    draw_text_line(hdc, cx + 14, top_y + 64, hdr, g_app.font_bold, col_text());

    /* Gantt Bar */
    int gx = cx + 18;
    int gw = cw - 36;
    int gy = top_y + 98;
    int gh = 68;
    double total = g_app.sim.total_time > 0.0 ? g_app.sim.total_time : 1.0;

    if (g_app.sim.timeline_len == 0) {
        draw_text_line(hdc, gx, gy + 20, "No processes to display.", g_app.font_ui, col_muted());
    } else {
        for (size_t i = 0; i < g_app.sim.timeline_len; i++) {
            const Segment *s = &g_app.sim.timeline[i];
            int x1 = gx + (int)round((s->start / total) * gw);
            int x2 = gx + (int)round((s->end / total) * gw);
            if (x2 <= x1 + 2) x2 = x1 + 2;
            bool active = (g_app.current_time >= s->start && g_app.current_time < s->end);
            COLORREF fill_c = s->is_idle ? col_idle() : PROC_COLORS[find_proc_color_index(s->pid)];
            RECT seg_rc = {x1, gy, x2, gy + gh};
            fill_solid(hdc, seg_rc, fill_c);

            HPEN border_p = CreatePen(PS_SOLID, active ? 3 : 1, active ? RGB(255, 255, 255) : col_bg());
            HGDIOBJ old_p = SelectObject(hdc, border_p);
            HGDIOBJ old_b = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, seg_rc.left, seg_rc.top, seg_rc.right, seg_rc.bottom);
            SelectObject(hdc, old_p);
            SelectObject(hdc, old_b);
            DeleteObject(border_p);

            if (x2 - x1 >= 24) {
                const char *lbl = s->is_idle ? "Idle" : s->pid;
                draw_text_box(hdc, seg_rc, lbl, g_app.font_bold, RGB(255, 255, 255),
                              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }

            char st_s[16];
            scheduler_format_number(s->start, st_s, sizeof(st_s));
            draw_text_line(hdc, x1 - 4, gy + gh + 6, st_s, g_app.font_small, col_muted());
        }
        char end_s[16];
        scheduler_format_number(g_app.sim.total_time, end_s, sizeof(end_s));
        draw_text_line(hdc, gx + gw - 12, gy + gh + 6, end_s, g_app.font_small, col_muted());
    }

    draw_scrub_bar(hdc);
    draw_text_line(hdc, cx, top_y + 276, "DISPATCH SEQUENCE", g_app.font_small, col_accent());
}

static void paint_comparison(HDC hdc, int cx, int cw, int top_y) {
    draw_text_line(hdc, cx, top_y, "ANALYSIS / SIDE-BY-SIDE", g_app.font_small, col_accent());
    draw_text_line(hdc, cx, top_y + 18, "Algorithm Comparison", g_app.font_title, col_text());

    const char *m_titles[5] = {"Average Waiting Time", "Average Turnaround", "Average Response", "CPU Utilization (%)", "Throughput (p/u)"};
    bool higher_better[5] = {false, false, false, true, true};

    int cols = 3;
    int card_w = (cw - 24) / cols;
    int card_h = 196;

    for (int m = 0; m < 5; m++) {
        int row = m / cols;
        int col = m % cols;
        RECT rc = {cx + col * (card_w + 12), top_y + 54 + row * (card_h + 12),
                   cx + col * (card_w + 12) + card_w, top_y + 54 + row * (card_h + 12) + card_h};
        draw_card(hdc, rc, col_card(), col_border());
        draw_text_line(hdc, rc.left + 14, rc.top + 12, m_titles[m], g_app.font_bold, col_text());

        double vals[ALGO_COUNT];
        double best = higher_better[m] ? -1.0 : 1e18;
        double max_v = 1e-9;
        for (int a = 0; a < ALGO_COUNT; a++) {
            const Simulation *s = &g_app.comparisons[a];
            double v = (m == 0) ? s->avg_waiting :
                       (m == 1) ? s->avg_turnaround :
                       (m == 2) ? s->avg_response :
                       (m == 3) ? s->utilization : s->throughput;
            vals[a] = v;
            if (v > max_v) max_v = v;
            if (higher_better[m] ? (v > best) : (v < best)) best = v;
        }

        int bx0 = rc.left + 18;
        int bw = (card_w - 60) / ALGO_COUNT;
        int base_y = rc.bottom - 34;
        int max_bh = card_h - 86;

        for (int a = 0; a < ALGO_COUNT; a++) {
            int bh = (int)round((vals[a] / max_v) * max_bh);
            if (bh < 4 && vals[a] > 0.0) bh = 4;
            RECT bar = {bx0 + a * (bw + 8), base_y - bh, bx0 + a * (bw + 8) + bw, base_y};
            fill_solid(hdc, bar, PROC_COLORS[a]);

            char vs[16];
            scheduler_format_number(vals[a], vs, sizeof(vs));
            bool is_best = fabs(vals[a] - best) < 1e-9;
            draw_text_line(hdc, bar.left, bar.top - 16, vs, g_app.font_small,
                           is_best ? RGB(110, 211, 154) : col_muted());
            draw_text_line(hdc, bar.left, base_y + 6, scheduler_algo_info((Algorithm)a)->short_name,
                           g_app.font_small, is_best ? col_text() : col_muted());
        }
    }

    /* Tradeoff note in 6th slot */
    RECT note = {cx + 2 * (card_w + 12), top_y + 54 + (card_h + 12),
                 cx + 2 * (card_w + 12) + card_w, top_y + 54 + (card_h + 12) + card_h};
    draw_card(hdc, note, col_card(), col_border());
    draw_text_line(hdc, note.left + 14, note.top + 14, "INTERPRETING RESULTS", g_app.font_bold, col_accent());
    RECT n_rc = {note.left + 14, note.top + 40, note.right - 14, note.bottom - 14};
    draw_text_box(hdc, n_rc,
                  "There is no universally best algorithm.\n\n"
                  "SJF reduces average waiting time when bursts are known. Round Robin improves "
                  "responsiveness and fairness. FCFS avoids starvation but risks the convoy effect. "
                  "Priority favors critical tasks.",
                  g_app.font_small, col_muted(), DT_LEFT);
}

static void paint_learn(HDC hdc, int cx, int cw, int top_y) {
    draw_text_line(hdc, cx, top_y, "KNOWLEDGE BASE / OS FUNDAMENTALS", g_app.font_small, col_accent());
    draw_text_line(hdc, cx, top_y + 18, "Learn the Algorithms", g_app.font_title, col_text());

    int y = top_y + 92;
    if (g_app.learn_tab == 0) {
        static const char *extra[4][3] = {
            {"Runs in arrival order until completion.", "Pros: Simple, fair arrival order.", "Cons: Convoy effect behind long jobs."},
            {"Picks arrived job with smallest CPU burst.", "Pros: Minimizes average waiting time.", "Cons: Needs burst prediction; starvation."},
            {"Fixed time quantum in cyclic ready queue.", "Pros: Responsive & fair time-sharing.", "Cons: Small quantum adds context switches."},
            {"Highest priority ready process runs first.", "Pros: Favors urgent critical tasks.", "Cons: Low-priority starvation without aging."}
        };
        int cw2 = (cw - 14) / 2;
        for (int i = 0; i < ALGO_COUNT; i++) {
            const AlgorithmInfo *info = scheduler_algo_info((Algorithm)i);
            int r = i / 2, c = i % 2;
            RECT card = {cx + c * (cw2 + 14), y + r * 170, cx + c * (cw2 + 14) + cw2, y + r * 170 + 156};
            draw_card(hdc, card, col_card(), col_border());
            draw_text_line(hdc, card.left + 14, card.top + 12, info->full_name, g_app.font_bold, PROC_COLORS[i]);
            draw_text_line(hdc, card.left + 14, card.top + 34, info->kind, g_app.font_small, col_muted());
            RECT trc = {card.left + 14, card.top + 56, card.right - 14, card.bottom - 12};
            char body[320];
            snprintf(body, sizeof(body), "%s\n%s\n%s\n%s", info->description, extra[i][0], extra[i][1], extra[i][2]);
            draw_text_box(hdc, trc, body, g_app.font_small, col_text(), DT_LEFT);
        }
        RECT fcard = {cx, y + 346, cx + cw, y + 408};
        draw_card(hdc, fcard, col_card(), col_border());
        draw_text_line(hdc, fcard.left + 14, fcard.top + 10, "KEY FORMULAS", g_app.font_small, col_accent());
        draw_text_line(hdc, fcard.left + 14, fcard.top + 30,
                       "Turnaround = Completion - Arrival    |    Waiting = Turnaround - Burst    |    Response = First Start - Arrival",
                       g_app.font_bold, col_text());
    } else {
        static const char *terms[10][2] = {
            {"Arrival Time", "The instant a process enters the ready queue."},
            {"Burst Time", "CPU time a process needs to complete its CPU burst."},
            {"Completion Time", "Clock time at which a process finishes execution."},
            {"Waiting Time", "Total time spent waiting in ready queue (Turnaround - Burst)."},
            {"Turnaround Time", "Elapsed time from arrival to completion (Completion - Arrival)."},
            {"Response Time", "Time from arrival until first CPU execution (First start - Arrival)."},
            {"Time Quantum", "Maximum uninterrupted CPU slice in Round Robin."},
            {"Context Switch", "Saving one process state and restoring another."},
            {"Starvation", "Indefinite postponement of a low-priority or long job."},
            {"Convoy Effect", "Short jobs waiting behind a long job in FCFS."}
        };
        RECT gc = {cx, y, cx + cw, y + 390};
        draw_card(hdc, gc, col_card(), col_border());
        draw_text_line(hdc, gc.left + 14, gc.top + 12, "SCHEDULING VOCABULARY GLOSSARY", g_app.font_bold, col_text());
        for (int i = 0; i < 10; i++) {
            char line[200];
            snprintf(line, sizeof(line), "%02d. %-16s : %s", i + 1, terms[i][0], terms[i][1]);
            draw_text_line(hdc, gc.left + 14, gc.top + 42 + i * 33, line, g_app.font_ui, col_text());
        }
    }
}

static void paint_about(HDC hdc, int cx, int cw, int top_y) {
    draw_text_line(hdc, cx, top_y, "PROJECT / DOCUMENTATION", g_app.font_small, col_accent());
    draw_text_line(hdc, cx, top_y + 18, "About ProcessLab (Native Windows C Edition)", g_app.font_title, col_text());

    RECT hero = {cx, top_y + 56, cx + cw, top_y + 166};
    draw_card(hdc, hero, col_card(), col_border());
    draw_text_line(hdc, hero.left + 16, hero.top + 16, "Visualize the invisible work of the CPU scheduler.", g_app.font_bold, col_text());
    RECT hrc = {hero.left + 16, hero.top + 42, hero.right - 16, hero.bottom - 12};
    draw_text_box(hdc, hrc,
                  "CPU Scheduling Visualizer is a native Windows desktop program written in ISO C11 and the Win32 API. "
                  "Build custom workloads, step through real-time scheduling execution, inspect Gantt timelines, "
                  "compare all four algorithms side by side, and export CSV or printable HTML reports.",
                  g_app.font_ui, col_muted(), DT_LEFT);

    int cw3 = (cw - 24) / 3;
    const char *titles[3] = {"01. Objectives", "02. Scope", "03. Under the Hood"};
    const char *bodies[3] = {
        "- Implement 4 classic CPU scheduling policies accurately.\n- Compute per-process & aggregate metrics.\n- Compare strategies on a shared workload.",
        "- FCFS, non-preemptive SJF, Round Robin, and Priority.\n- Arrival times, idle gaps, time quantum, priority rules.\n- Live playback, Gantt chart, CSV & HTML exports.",
        "- scheduler.c / scheduler.h: Pure C11 engine.\n- main.c: Native Win32 GUI + GDI double-buffered charts.\n- test_scheduler.c: Automated unit test suite."
    };
    for (int i = 0; i < 3; i++) {
        RECT ac = {cx + i * (cw3 + 12), top_y + 182, cx + i * (cw3 + 12) + cw3, top_y + 370};
        draw_card(hdc, ac, col_card(), col_border());
        draw_text_line(hdc, ac.left + 14, ac.top + 14, titles[i], g_app.font_bold, PROC_COLORS[i]);
        RECT brc = {ac.left + 14, ac.top + 42, ac.right - 14, ac.bottom - 14};
        draw_text_box(hdc, brc, bodies[i], g_app.font_ui, col_text(), DT_LEFT);
    }
}

static void on_paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc_screen = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;

    HDC hdc = CreateCompatibleDC(hdc_screen);
    HBITMAP bmp = CreateCompatibleBitmap(hdc_screen, w, h);
    HGDIOBJ old_bmp = SelectObject(hdc, bmp);

    /* Background */
    fill_solid(hdc, rc, col_bg());

    /* Sidebar */
    RECT sb = {0, 0, 200, h};
    fill_solid(hdc, sb, col_sidebar());
    RECT sb_line = {199, 0, 200, h};
    fill_solid(hdc, sb_line, col_border());

    draw_text_line(hdc, 18, 18, "ProcessLab", g_app.font_title, col_text());
    draw_text_line(hdc, 18, 44, "Windows C11 Edition", g_app.font_small, col_accent());

    /* Top Bar */
    RECT tb = {200, 0, w, 52};
    fill_solid(hdc, tb, col_sidebar());
    RECT tb_line = {200, 51, w, 52};
    fill_solid(hdc, tb_line, col_border());

    char crumb[96];
    snprintf(crumb, sizeof(crumb), "Workspace  >  %s", NAV_LABELS[g_app.page]);
    draw_text_line(hdc, 220, 17, crumb, g_app.font_bold, col_text());

    /* Main Content */
    int cx = 220;
    int cw = w - cx - 20;
    if (cw < 400) cw = 400;
    int top_y = 66;

    switch (g_app.page) {
        case PAGE_DASHBOARD:  paint_dashboard(hdc, cx, cw, top_y); break;
        case PAGE_PROCESSES:  paint_process_manager(hdc, cx, cw, top_y); break;
        case PAGE_SIMULATION: paint_simulation(hdc, cx, cw, top_y); break;
        case PAGE_GANTT:      paint_gantt(hdc, cx, cw, top_y); break;
        case PAGE_COMPARISON: paint_comparison(hdc, cx, cw, top_y); break;
        case PAGE_LEARN:      paint_learn(hdc, cx, cw, top_y); break;
        case PAGE_ABOUT:      paint_about(hdc, cx, cw, top_y); break;
        default: break;
    }

    /* Toast notification */
    if (g_app.toast[0] != '\0') {
        RECT tr = {w - 420, h - 46, w - 20, h - 12};
        draw_card(hdc, tr, col_card2(), col_accent());
        draw_text_line(hdc, tr.left + 12, tr.top + 9, g_app.toast, g_app.font_ui, col_text());
    }

    BitBlt(hdc_screen, 0, 0, w, h, hdc, 0, 0, SRCCOPY);
    SelectObject(hdc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(hdc);
    EndPaint(hwnd, &ps);
}

static bool get_save_path(HWND owner, const char *filter, const char *def_ext, const char *def_name,
                          char *out_path, DWORD out_cap) {
    snprintf(out_path, out_cap, "%s", def_name);
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = out_path;
    ofn.nMaxFile = out_cap;
    ofn.lpstrDefExt = def_ext;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    return GetSaveFileNameA(&ofn) != FALSE;
}

static bool get_open_path(HWND owner, const char *filter, char *out_path, DWORD out_cap) {
    out_path[0] = '\0';
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = out_path;
    ofn.nMaxFile = out_cap;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    return GetOpenFileNameA(&ofn) != FALSE;
}

static void handle_add_or_update(bool is_update) {
    char id[MAX_PID_LEN], arr_s[32], br_s[32], pr_s[32];
    GetWindowTextA(g_app.edit_pid, id, sizeof(id));
    GetWindowTextA(g_app.edit_arr, arr_s, sizeof(arr_s));
    GetWindowTextA(g_app.edit_burst, br_s, sizeof(br_s));
    GetWindowTextA(g_app.edit_prio, pr_s, sizeof(pr_s));

    if (id[0] == '\0') {
        set_toast("Process ID cannot be empty.");
        InvalidateRect(g_app.hwnd, NULL, FALSE);
        return;
    }

    double arr = atof(arr_s);
    double br = atof(br_s);
    double pr = atof(pr_s);
    if (arr < 0.0) arr = 0.0;
    if (br < 1.0) br = 1.0;

    int sel = ListView_GetNextItem(g_app.list_procs, -1, LVNI_SELECTED);
    if (is_update) {
        if (sel < 0 || (size_t)sel >= g_app.process_count) {
            set_toast("Select a process row to update.");
            InvalidateRect(g_app.hwnd, NULL, FALSE);
            return;
        }
        for (size_t i = 0; i < g_app.process_count; i++) {
            if (i != (size_t)sel && strcmp(g_app.processes[i].id, id) == 0) {
                set_toast("Process IDs must be unique.");
                InvalidateRect(g_app.hwnd, NULL, FALSE);
                return;
            }
        }
        Process *p = &g_app.processes[sel];
        snprintf(p->id, sizeof(p->id), "%s", id);
        p->arrival = arr;
        p->burst = br;
        p->priority = pr;
        recalculate();
        set_toast("Process updated.");
    } else {
        for (size_t i = 0; i < g_app.process_count; i++) {
            if (strcmp(g_app.processes[i].id, id) == 0) {
                set_toast("Process IDs must be unique.");
                InvalidateRect(g_app.hwnd, NULL, FALSE);
                return;
            }
        }
        if (!ensure_proc_cap(g_app.process_count + 1)) return;
        Process *p = &g_app.processes[g_app.process_count++];
        snprintf(p->id, sizeof(p->id), "%s", id);
        p->arrival = arr;
        p->burst = br;
        p->priority = pr;
        recalculate();
        set_toast("Process added.");
    }
    InvalidateRect(g_app.hwnd, NULL, FALSE);
}

static void toggle_playback(void) {
    if (g_app.sim.total_time <= 0.0) return;
    if (g_app.playing) {
        g_app.playing = false;
        KillTimer(g_app.hwnd, TIMER_PLAYBACK);
    } else {
        if (g_app.current_time >= g_app.sim.total_time) g_app.current_time = 0.0;
        g_app.playing = true;
        SetTimer(g_app.hwnd, TIMER_PLAYBACK, 140, NULL);
    }
    update_sim_controls_text();
    InvalidateRect(g_app.hwnd, NULL, FALSE);
}

static void add_lv_column(HWND lv, int col, const char *title, int width) {
    LVCOLUMNA c;
    memset(&c, 0, sizeof(c));
    c.mask = LVCF_TEXT | LVCF_WIDTH;
    c.pszText = (LPSTR)title;
    c.cx = width;
    ListView_InsertColumn(lv, col, &c);
}

static HWND create_btn(HWND parent, int id, const char *text) {
    HWND b = CreateWindowA("BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                           0, 0, 100, 28, parent, (HMENU)(INT_PTR)id, GetModuleHandle(NULL), NULL);
    SendMessage(b, WM_SETFONT, (WPARAM)g_app.font_ui, TRUE);
    return b;
}

static HWND create_edit(HWND parent, int id, const char *text) {
    HWND e = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", text, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                             0, 0, 80, 24, parent, (HMENU)(INT_PTR)id, GetModuleHandle(NULL), NULL);
    SendMessage(e, WM_SETFONT, (WPARAM)g_app.font_ui, TRUE);
    return e;
}

static HWND create_listview(HWND parent, int id) {
    HWND lv = CreateWindowExA(WS_EX_CLIENTEDGE, WC_LISTVIEWA, "",
                              WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                              0, 0, 400, 200, parent, (HMENU)(INT_PTR)id, GetModuleHandle(NULL), NULL);
    ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    SendMessage(lv, WM_SETFONT, (WPARAM)g_app.font_ui, TRUE);
    apply_listview_theme(lv);
    return lv;
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_app.hwnd = hwnd;
            g_app.font_ui    = CreateFontA(16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            g_app.font_bold  = CreateFontA(16, 0, 0, 0, FW_BOLD,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            g_app.font_title = CreateFontA(24, 0, 0, 0, FW_BOLD,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            g_app.font_small = CreateFontA(13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            g_app.font_big   = CreateFontA(22, 0, 0, 0, FW_BOLD,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");

            for (int i = 0; i < PAGE_COUNT; i++) {
                g_app.nav_btns[i] = create_btn(hwnd, ID_NAV_BASE + i, NAV_LABELS[i]);
            }
            g_app.btn_theme = create_btn(hwnd, ID_BTN_THEME, "Light Theme");
            g_app.btn_quickstart = create_btn(hwnd, ID_BTN_QUICKSTART, "Quick Start");

            for (int i = 0; i < ALGO_COUNT; i++) {
                g_app.dash_algo_btns[i] = create_btn(hwnd, ID_DASH_ALGO_BASE + i, "Configure");
            }

            g_app.list_procs = create_listview(hwnd, ID_LIST_PROCS);
            add_lv_column(g_app.list_procs, 0, "Process ID", 130);
            add_lv_column(g_app.list_procs, 1, "Arrival Time", 140);
            add_lv_column(g_app.list_procs, 2, "Burst Time", 140);
            add_lv_column(g_app.list_procs, 3, "Priority", 140);

            g_app.edit_pid   = create_edit(hwnd, ID_EDIT_PID, "P5");
            g_app.edit_arr   = create_edit(hwnd, ID_EDIT_ARRIVAL, "0");
            g_app.edit_burst = create_edit(hwnd, ID_EDIT_BURST, "3");
            g_app.edit_prio  = create_edit(hwnd, ID_EDIT_PRIO, "1");
            g_app.btn_add    = create_btn(hwnd, ID_BTN_ADD_PROC, "Add");
            g_app.btn_upd    = create_btn(hwnd, ID_BTN_UPD_PROC, "Update");
            g_app.btn_del    = create_btn(hwnd, ID_BTN_DEL_PROC, "Delete");
            g_app.btn_sample = create_btn(hwnd, ID_BTN_SAMPLE, "Load Sample");
            g_app.btn_clear  = create_btn(hwnd, ID_BTN_CLEAR, "Clear All");
            g_app.btn_import = create_btn(hwnd, ID_BTN_IMPORT_CSV, "Import CSV");

            for (int i = 0; i < ALGO_COUNT; i++) {
                g_app.algo_btns[i] = create_btn(hwnd, ID_ALGO_BASE + i, scheduler_algo_info((Algorithm)i)->short_name);
            }
            g_app.btn_q_dec    = create_btn(hwnd, ID_BTN_Q_DEC, "-");
            g_app.edit_quantum = create_edit(hwnd, ID_EDIT_QUANTUM, "2");
            g_app.btn_q_inc    = create_btn(hwnd, ID_BTN_Q_INC, "+");
            g_app.btn_prio_dir = create_btn(hwnd, ID_BTN_PRIO_DIR, "Rule: Smaller # First");
            g_app.btn_run_log  = create_btn(hwnd, ID_BTN_RUN_LOG, "Run & Play");
            g_app.btn_play     = create_btn(hwnd, ID_BTN_PLAY, "Play");
            g_app.btn_step     = create_btn(hwnd, ID_BTN_STEP, "Step +1");
            g_app.btn_reset    = create_btn(hwnd, ID_BTN_RESET, "Reset");
            g_app.btn_speed    = create_btn(hwnd, ID_BTN_SPEED, "Speed: 1x");
            g_app.btn_open_gantt = create_btn(hwnd, ID_BTN_OPEN_GANTT, "Open Gantt");
            g_app.btn_exp_csv    = create_btn(hwnd, ID_BTN_EXPORT_CSV, "Export CSV");
            g_app.btn_exp_html   = create_btn(hwnd, ID_BTN_EXPORT_HTML, "Report HTML");

            g_app.list_results = create_listview(hwnd, ID_LIST_RESULTS);
            add_lv_column(g_app.list_results, 0, "PID", 80);
            add_lv_column(g_app.list_results, 1, "Arrival", 80);
            add_lv_column(g_app.list_results, 2, "Burst", 80);
            add_lv_column(g_app.list_results, 3, "Completion", 95);
            add_lv_column(g_app.list_results, 4, "Turnaround", 95);
            add_lv_column(g_app.list_results, 5, "Waiting", 85);
            add_lv_column(g_app.list_results, 6, "Response", 85);
            add_lv_column(g_app.list_results, 7, "Priority", 80);

            g_app.list_dispatch = create_listview(hwnd, ID_LIST_DISPATCH);
            add_lv_column(g_app.list_dispatch, 0, "#", 60);
            add_lv_column(g_app.list_dispatch, 1, "Segment", 160);
            add_lv_column(g_app.list_dispatch, 2, "Start", 120);
            add_lv_column(g_app.list_dispatch, 3, "End", 120);
            add_lv_column(g_app.list_dispatch, 4, "Duration", 120);

            g_app.btn_learn_algos    = create_btn(hwnd, ID_BTN_LEARN_ALGOS, "4 Algorithms & Formulas");
            g_app.btn_learn_glossary = create_btn(hwnd, ID_BTN_LEARN_GLOSSARY, "Scheduling Glossary");

            load_sample_processes();
            update_sim_controls_text();
            switch_page(PAGE_DASHBOARD);
            return 0;
        }

        case WM_SIZE:
            layout_controls(LOWORD(lParam), HIWORD(lParam));
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;

        case WM_LBUTTONDOWN: {
            if (g_app.page == PAGE_SIMULATION || g_app.page == PAGE_GANTT) {
                POINT pt = {(short)LOWORD(lParam), (short)HIWORD(lParam)};
                if (PtInRect(&g_app.scrub_rect, pt) && g_app.sim.total_time > 0.0) {
                    double frac = (double)(pt.x - g_app.scrub_rect.left) /
                                  (double)(g_app.scrub_rect.right - g_app.scrub_rect.left);
                    if (frac < 0.0) frac = 0.0;
                    if (frac > 1.0) frac = 1.0;
                    g_app.playing = false;
                    KillTimer(hwnd, TIMER_PLAYBACK);
                    g_app.current_time = floor(frac * g_app.sim.total_time * 10.0 + 0.5) / 10.0;
                    update_sim_controls_text();
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            }
            return 0;
        }

        case WM_TIMER:
            if (wParam == TIMER_PLAYBACK && g_app.playing) {
                if (g_app.current_time >= g_app.sim.total_time) {
                    g_app.playing = false;
                    KillTimer(hwnd, TIMER_PLAYBACK);
                    g_app.current_time = g_app.sim.total_time;
                } else {
                    g_app.current_time += 0.25 * g_app.speed;
                    if (g_app.current_time > g_app.sim.total_time) {
                        g_app.current_time = g_app.sim.total_time;
                        g_app.playing = false;
                        KillTimer(hwnd, TIMER_PLAYBACK);
                    }
                }
                update_sim_controls_text();
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (wParam == TIMER_TOAST) {
                g_app.toast[0] = '\0';
                KillTimer(hwnd, TIMER_TOAST);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;

        case WM_NOTIFY: {
            LPNMHDR hdr = (LPNMHDR)lParam;
            if (hdr->idFrom == ID_LIST_PROCS && hdr->code == LVN_ITEMCHANGED) {
                LPNMLISTVIEW lv = (LPNMLISTVIEW)lParam;
                if ((lv->uNewState & LVIS_SELECTED) && lv->iItem >= 0 && (size_t)lv->iItem < g_app.process_count) {
                    const Process *p = &g_app.processes[lv->iItem];
                    char arr[24], br[24], pr[24];
                    scheduler_format_number(p->arrival, arr, sizeof(arr));
                    scheduler_format_number(p->burst, br, sizeof(br));
                    scheduler_format_number(p->priority, pr, sizeof(pr));
                    SetWindowTextA(g_app.edit_pid, p->id);
                    SetWindowTextA(g_app.edit_arr, arr);
                    SetWindowTextA(g_app.edit_burst, br);
                    SetWindowTextA(g_app.edit_prio, pr);
                }
            }
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);

            if (id >= ID_NAV_BASE && id < ID_NAV_BASE + PAGE_COUNT) {
                switch_page((Page)(id - ID_NAV_BASE));
                return 0;
            }
            if (id >= ID_DASH_ALGO_BASE && id < ID_DASH_ALGO_BASE + ALGO_COUNT) {
                g_app.algorithm = (Algorithm)(id - ID_DASH_ALGO_BASE);
                g_app.current_time = 0.0;
                g_app.playing = false;
                KillTimer(hwnd, TIMER_PLAYBACK);
                recalculate();
                update_sim_controls_text();
                switch_page(PAGE_SIMULATION);
                return 0;
            }
            if (id >= ID_ALGO_BASE && id < ID_ALGO_BASE + ALGO_COUNT) {
                g_app.algorithm = (Algorithm)(id - ID_ALGO_BASE);
                g_app.current_time = 0.0;
                g_app.playing = false;
                KillTimer(hwnd, TIMER_PLAYBACK);
                recalculate();
                update_sim_controls_text();
                update_control_visibility();
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }

            if (id == ID_EDIT_QUANTUM && code == EN_CHANGE) {
                char qb[16];
                GetWindowTextA(g_app.edit_quantum, qb, sizeof(qb));
                int q = atoi(qb);
                if (q >= 1 && q != g_app.quantum) {
                    g_app.quantum = q;
                    recalculate();
                    InvalidateRect(hwnd, NULL, FALSE);
                }
                return 0;
            }

            switch (id) {
                case ID_BTN_THEME:
                    g_app.dark = !g_app.dark;
                    apply_listview_theme(g_app.list_procs);
                    apply_listview_theme(g_app.list_results);
                    apply_listview_theme(g_app.list_dispatch);
                    update_sim_controls_text();
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                case ID_BTN_QUICKSTART:
                case ID_BTN_RUN_LOG: {
                    char err[256];
                    if (!scheduler_validate_processes(g_app.processes, g_app.process_count, err, sizeof(err))) {
                        set_toast(err);
                        switch_page(PAGE_PROCESSES);
                    } else {
                        record_history();
                        g_app.current_time = 0.0;
                        g_app.playing = true;
                        SetTimer(hwnd, TIMER_PLAYBACK, 140, NULL);
                        update_sim_controls_text();
                        switch_page(PAGE_SIMULATION);
                    }
                    break;
                }
                case ID_BTN_ADD_PROC: handle_add_or_update(false); break;
                case ID_BTN_UPD_PROC: handle_add_or_update(true); break;
                case ID_BTN_DEL_PROC: {
                    int sel = ListView_GetNextItem(g_app.list_procs, -1, LVNI_SELECTED);
                    if (sel >= 0 && (size_t)sel < g_app.process_count) {
                        if ((size_t)sel + 1 < g_app.process_count) {
                            memmove(&g_app.processes[sel], &g_app.processes[sel + 1],
                                    (g_app.process_count - (size_t)sel - 1) * sizeof(Process));
                        }
                        g_app.process_count--;
                        recalculate();
                        set_toast("Process removed.");
                        InvalidateRect(hwnd, NULL, FALSE);
                    } else {
                        set_toast("Select a process row to delete.");
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    break;
                }
                case ID_BTN_SAMPLE:
                    load_sample_processes();
                    set_toast("Sample dataset loaded.");
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                case ID_BTN_CLEAR:
                    g_app.process_count = 0;
                    g_app.current_time = 0.0;
                    g_app.playing = false;
                    KillTimer(hwnd, TIMER_PLAYBACK);
                    recalculate();
                    set_toast("All processes cleared.");
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                case ID_BTN_IMPORT_CSV: {
                    char path[MAX_PATH], err[256];
                    if (get_open_path(hwnd, "CSV Files (*.csv)\0*.csv\0All Files (*.*)\0*.*\0", path, sizeof(path))) {
                        Process *imp = NULL;
                        size_t imp_n = 0;
                        if (scheduler_import_csv(path, &imp, &imp_n, err, sizeof(err))) {
                            free(g_app.processes);
                            g_app.processes = imp;
                            g_app.process_count = imp_n;
                            g_app.process_cap = imp_n;
                            g_app.current_time = 0.0;
                            recalculate();
                            set_toast("Imported processes from CSV.");
                        } else {
                            set_toast(err);
                        }
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    break;
                }
                case ID_BTN_Q_DEC:
                    if (g_app.quantum > 1) {
                        g_app.quantum--;
                        recalculate();
                        update_sim_controls_text();
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    break;
                case ID_BTN_Q_INC:
                    g_app.quantum++;
                    recalculate();
                    update_sim_controls_text();
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                case ID_BTN_PRIO_DIR:
                    g_app.low_priority_first = !g_app.low_priority_first;
                    recalculate();
                    update_sim_controls_text();
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                case ID_BTN_PLAY: toggle_playback(); break;
                case ID_BTN_STEP:
                    g_app.playing = false;
                    KillTimer(hwnd, TIMER_PLAYBACK);
                    g_app.current_time = floor(g_app.current_time) + 1.0;
                    if (g_app.current_time > g_app.sim.total_time) g_app.current_time = g_app.sim.total_time;
                    update_sim_controls_text();
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                case ID_BTN_RESET:
                    g_app.playing = false;
                    KillTimer(hwnd, TIMER_PLAYBACK);
                    g_app.current_time = 0.0;
                    update_sim_controls_text();
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                case ID_BTN_SPEED:
                    if (g_app.speed < 0.75) g_app.speed = 1.0;
                    else if (g_app.speed < 1.5) g_app.speed = 2.0;
                    else if (g_app.speed < 3.0) g_app.speed = 4.0;
                    else g_app.speed = 0.5;
                    update_sim_controls_text();
                    break;
                case ID_BTN_OPEN_GANTT:
                    switch_page(PAGE_GANTT);
                    break;
                case ID_BTN_EXPORT_CSV: {
                    char path[MAX_PATH], err[256];
                    if (get_save_path(hwnd, "CSV Files (*.csv)\0*.csv\0", "csv", "cpu-scheduling-results.csv", path, sizeof(path))) {
                        if (scheduler_export_csv(&g_app.sim, path, err, sizeof(err))) set_toast("Exported CSV results.");
                        else set_toast(err);
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    break;
                }
                case ID_BTN_EXPORT_HTML: {
                    char path[MAX_PATH], err[256];
                    if (get_save_path(hwnd, "HTML Files (*.html)\0*.html\0", "html", "cpu-scheduling-report.html", path, sizeof(path))) {
                        if (scheduler_export_html(&g_app.sim, path, err, sizeof(err))) {
                            set_toast("Exported HTML report.");
                            ShellExecuteA(hwnd, "open", path, NULL, NULL, SW_SHOWNORMAL);
                        } else {
                            set_toast(err);
                        }
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    break;
                }
                case ID_BTN_LEARN_ALGOS:
                    g_app.learn_tab = 0;
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                case ID_BTN_LEARN_GLOSSARY:
                    g_app.learn_tab = 1;
                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
            }
            return 0;
        }

        case WM_PAINT:
            on_paint(hwnd);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, TIMER_PLAYBACK);
            KillTimer(hwnd, TIMER_TOAST);
            free(g_app.processes);
            scheduler_free_simulation(&g_app.sim);
            for (int i = 0; i < ALGO_COUNT; i++) scheduler_free_simulation(&g_app.comparisons[i]);
            DeleteObject(g_app.font_ui);
            DeleteObject(g_app.font_bold);
            DeleteObject(g_app.font_title);
            DeleteObject(g_app.font_small);
            DeleteObject(g_app.font_big);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev;
    (void)lpCmd;

    memset(&g_app, 0, sizeof(g_app));
    g_app.dark = true;
    g_app.quantum = 2;
    g_app.speed = 1.0;

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);

    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "ProcessLabWindow";
    RegisterClassExA(&wc);

    HWND hwnd = CreateWindowExA(0, wc.lpszClassName, APP_TITLE,
                                WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, 1140, 720,
                                NULL, NULL, hInst, NULL);
    if (!hwnd) return 1;

    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}
