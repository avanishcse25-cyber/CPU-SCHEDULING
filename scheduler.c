#include "scheduler.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const AlgorithmInfo ALGO_METADATA[ALGO_COUNT] = {
    {
        "FCFS",
        "First Come First Serve",
        "Non-preemptive",
        "Processes run in arrival order. Simple and predictable, but long jobs can delay everything behind them."
    },
    {
        "SJF",
        "Shortest Job First",
        "Non-preemptive",
        "The shortest available CPU burst is selected next. It can reduce average waiting time when burst lengths are known."
    },
    {
        "RR",
        "Round Robin",
        "Preemptive",
        "Each ready process receives a fixed time slice. A useful balance of responsiveness and fairness for time-sharing."
    },
    {
        "Priority",
        "Priority Scheduling",
        "Non-preemptive",
        "The highest-priority ready process runs first. Prolonged low priority can cause starvation without aging."
    }
};

typedef struct {
    size_t orig_index;
    Process p;
} IndexedProcess;

static int cmp_indexed_arrival(const void *a, const void *b) {
    const IndexedProcess *ia = (const IndexedProcess *)a;
    const IndexedProcess *ib = (const IndexedProcess *)b;
    if (ia->p.arrival < ib->p.arrival) return -1;
    if (ia->p.arrival > ib->p.arrival) return 1;
    if (ia->orig_index < ib->orig_index) return -1;
    if (ia->orig_index > ib->orig_index) return 1;
    return 0;
}

static bool append_segment(Simulation *sim, bool is_idle, const char *pid, double start, double end) {
    if (end <= start) return true;

    if (sim->timeline_len > 0) {
        Segment *prev = &sim->timeline[sim->timeline_len - 1];
        if (is_idle && prev->is_idle && fabs(prev->end - start) < 1e-12) {
            prev->end = end;
            return true;
        }
    }

    if (sim->timeline_len == sim->timeline_cap) {
        size_t new_cap = sim->timeline_cap == 0 ? 16 : sim->timeline_cap * 2;
        Segment *grown = (Segment *)realloc(sim->timeline, new_cap * sizeof(Segment));
        if (!grown) return false;
        sim->timeline = grown;
        sim->timeline_cap = new_cap;
    }

    Segment *seg = &sim->timeline[sim->timeline_len++];
    seg->is_idle = is_idle;
    if (is_idle || !pid) {
        seg->pid[0] = '\0';
    } else {
        snprintf(seg->pid, MAX_PID_LEN, "%s", pid);
    }
    seg->start = start;
    seg->end = end;
    return true;
}

static int find_process_index(const Process *processes, size_t count, const char *pid) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(processes[i].id, pid) == 0) return (int)i;
    }
    return -1;
}

static void trim_copy(const char *src, char *dst, size_t cap) {
    size_t len = strlen(src);
    size_t start = 0;
    while (start < len && isspace((unsigned char)src[start])) start++;
    size_t end = len;
    while (end > start && isspace((unsigned char)src[end - 1])) end--;
    size_t out_len = end - start;
    if (out_len >= cap) out_len = cap - 1;
    memcpy(dst, src + start, out_len);
    dst[out_len] = '\0';
}

const AlgorithmInfo *scheduler_algo_info(Algorithm algo) {
    if ((int)algo < 0 || algo >= ALGO_COUNT) return &ALGO_METADATA[ALGO_FCFS];
    return &ALGO_METADATA[algo];
}

bool scheduler_validate_processes(const Process *processes, size_t count,
                                  char *err_buf, size_t err_cap) {
    if (err_buf && err_cap > 0) err_buf[0] = '\0';
    if (count == 0) {
        if (err_buf && err_cap > 0) {
            snprintf(err_buf, err_cap, "Add at least one process to run a simulation.");
        }
        return false;
    }

    for (size_t i = 0; i < count; i++) {
        char trimmed_i[MAX_PID_LEN];
        trim_copy(processes[i].id, trimmed_i, sizeof(trimmed_i));
        if (trimmed_i[0] == '\0') {
            if (err_buf && err_cap > 0) {
                snprintf(err_buf, err_cap, "Process #%lu has an empty ID.", (unsigned long)(i + 1));
            }
            return false;
        }
        if (!isfinite(processes[i].arrival) || processes[i].arrival < 0.0) {
            if (err_buf && err_cap > 0) {
                snprintf(err_buf, err_cap, "Process '%s' cannot have negative arrival time.", trimmed_i);
            }
            return false;
        }
        if (!isfinite(processes[i].burst) || processes[i].burst <= 0.0) {
            if (err_buf && err_cap > 0) {
                snprintf(err_buf, err_cap, "Process '%s' burst time must be greater than zero.", trimmed_i);
            }
            return false;
        }
        if (!isfinite(processes[i].priority)) {
            if (err_buf && err_cap > 0) {
                snprintf(err_buf, err_cap, "Process '%s' has an invalid priority.", trimmed_i);
            }
            return false;
        }
        for (size_t j = i + 1; j < count; j++) {
            char trimmed_j[MAX_PID_LEN];
            trim_copy(processes[j].id, trimmed_j, sizeof(trimmed_j));
            if (strcmp(trimmed_i, trimmed_j) == 0) {
                if (err_buf && err_cap > 0) {
                    snprintf(err_buf, err_cap, "Process IDs must be unique (duplicate '%s').", trimmed_i);
                }
                return false;
            }
        }
    }
    return true;
}

size_t scheduler_get_rr_ready_queue(const Process *processes, size_t count,
                                    const Simulation *sim, double time,
                                    char out_ids[][MAX_PID_LEN], size_t max_out) {
    if (count == 0 || !processes || !sim) return 0;

    IndexedProcess *sorted = (IndexedProcess *)malloc(count * sizeof(IndexedProcess));
    double *remaining = (double *)malloc(count * sizeof(double));
    size_t *queue = (size_t *)malloc(count * sizeof(size_t));
    if (!sorted || !remaining || !queue) {
        free(sorted);
        free(remaining);
        free(queue);
        return 0;
    }

    for (size_t i = 0; i < count; i++) {
        sorted[i].orig_index = i;
        sorted[i].p = processes[i];
        remaining[i] = processes[i].burst;
    }
    qsort(sorted, count, sizeof(IndexedProcess), cmp_indexed_arrival);

    size_t q_len = 0;
    size_t next_arrival = 0;

    for (size_t s = 0; s < sim->timeline_len; s++) {
        const Segment *seg = &sim->timeline[s];
        if (seg->start > time) break;

        if (seg->is_idle) {
            double cutoff = seg->end <= time ? seg->end : time;
            while (next_arrival < count && sorted[next_arrival].p.arrival <= cutoff) {
                queue[q_len++] = sorted[next_arrival++].orig_index;
            }
            if (seg->end > time) break;
            continue;
        }

        while (next_arrival < count && sorted[next_arrival].p.arrival <= seg->start) {
            queue[q_len++] = sorted[next_arrival++].orig_index;
        }

        int p_idx = find_process_index(processes, count, seg->pid);
        if (p_idx >= 0) {
            for (size_t q = 0; q < q_len; q++) {
                if (queue[q] == (size_t)p_idx) {
                    if (q + 1 < q_len) {
                        memmove(&queue[q], &queue[q + 1], (q_len - q - 1) * sizeof(size_t));
                    }
                    q_len--;
                    break;
                }
            }
        }

        if (seg->end > time) {
            while (next_arrival < count && sorted[next_arrival].p.arrival <= time) {
                queue[q_len++] = sorted[next_arrival++].orig_index;
            }
            break;
        }

        while (next_arrival < count && sorted[next_arrival].p.arrival <= seg->end) {
            queue[q_len++] = sorted[next_arrival++].orig_index;
        }

        if (p_idx >= 0) {
            double left = remaining[p_idx] - (seg->end - seg->start);
            remaining[p_idx] = left;
            if (left > 1e-12) {
                queue[q_len++] = (size_t)p_idx;
            }
        }
    }

    size_t written = q_len < max_out ? q_len : max_out;
    for (size_t i = 0; i < written; i++) {
        snprintf(out_ids[i], MAX_PID_LEN, "%s", processes[queue[i]].id);
    }

    free(sorted);
    free(remaining);
    free(queue);
    return q_len;
}

Simulation scheduler_run(const Process *processes, size_t count,
                         Algorithm algo, ScheduleOptions options) {
    Simulation sim;
    memset(&sim, 0, sizeof(sim));
    sim.algorithm = algo;
    int effective_quantum = options.quantum > 0 ? options.quantum : 2;
    if (algo == ALGO_RR) {
        sim.quantum = effective_quantum;
        sim.has_quantum = true;
    }

    if (count == 0 || !processes) return sim;

    IndexedProcess *sorted = (IndexedProcess *)malloc(count * sizeof(IndexedProcess));
    double *first_start = (double *)malloc(count * sizeof(double));
    double *completion = (double *)malloc(count * sizeof(double));
    bool *has_first_start = (bool *)calloc(count, sizeof(bool));
    bool *is_completed = (bool *)calloc(count, sizeof(bool));
    sim.results = (ProcessResult *)calloc(count, sizeof(ProcessResult));

    if (!sorted || !first_start || !completion || !has_first_start || !is_completed || !sim.results) {
        free(sorted);
        free(first_start);
        free(completion);
        free(has_first_start);
        free(is_completed);
        scheduler_free_simulation(&sim);
        return sim;
    }

    for (size_t i = 0; i < count; i++) {
        sorted[i].orig_index = i;
        sorted[i].p = processes[i];
    }
    qsort(sorted, count, sizeof(IndexedProcess), cmp_indexed_arrival);

    double current_time = 0.0;
    size_t completed_count = 0;

    if (algo == ALGO_FCFS) {
        for (size_t s = 0; s < count; s++) {
            size_t idx = sorted[s].orig_index;
            const Process *p = &processes[idx];
            if (current_time < p->arrival) {
                append_segment(&sim, true, NULL, current_time, p->arrival);
                current_time = p->arrival;
            }
            first_start[idx] = current_time;
            has_first_start[idx] = true;
            append_segment(&sim, false, p->id, current_time, current_time + p->burst);
            current_time += p->burst;
            completion[idx] = current_time;
            is_completed[idx] = true;
        }
    } else if (algo == ALGO_RR) {
        double *remaining = (double *)malloc(count * sizeof(double));
        size_t *queue = (size_t *)malloc(count * sizeof(size_t));
        if (remaining && queue) {
            for (size_t i = 0; i < count; i++) remaining[i] = processes[i].burst;
            size_t next_idx = 0;
            size_t q_len = 0;

            while (completed_count < count) {
                while (next_idx < count && sorted[next_idx].p.arrival <= current_time) {
                    queue[q_len++] = sorted[next_idx++].orig_index;
                }
                if (q_len == 0) {
                    if (next_idx >= count) break;
                    double next_arr = sorted[next_idx].p.arrival;
                    append_segment(&sim, true, NULL, current_time, next_arr);
                    current_time = next_arr;
                    continue;
                }

                size_t idx = queue[0];
                if (q_len > 1) memmove(&queue[0], &queue[1], (q_len - 1) * sizeof(size_t));
                q_len--;

                if (!has_first_start[idx]) {
                    first_start[idx] = current_time;
                    has_first_start[idx] = true;
                }

                double run = remaining[idx] < (double)effective_quantum ? remaining[idx] : (double)effective_quantum;
                double end = current_time + run;
                append_segment(&sim, false, processes[idx].id, current_time, end);

                while (next_idx < count && sorted[next_idx].p.arrival <= end) {
                    queue[q_len++] = sorted[next_idx++].orig_index;
                }

                current_time = end;
                remaining[idx] -= run;
                if (remaining[idx] <= 1e-12) {
                    remaining[idx] = 0.0;
                    completion[idx] = current_time;
                    is_completed[idx] = true;
                    completed_count++;
                } else {
                    queue[q_len++] = idx;
                }
            }
        }
        free(remaining);
        free(queue);
    } else {
        while (completed_count < count) {
            size_t best_sorted_pos = count;
            for (size_t s = 0; s < count; s++) {
                size_t idx = sorted[s].orig_index;
                if (is_completed[idx] || sorted[s].p.arrival > current_time) continue;

                if (best_sorted_pos == count) {
                    best_sorted_pos = s;
                } else {
                    const Process *cand = &sorted[s].p;
                    const Process *best = &sorted[best_sorted_pos].p;
                    bool better = false;
                    if (algo == ALGO_SJF) {
                        better = cand->burst < best->burst;
                    } else if (options.low_priority_first) {
                        better = cand->priority > best->priority;
                    } else {
                        better = cand->priority < best->priority;
                    }
                    if (better) best_sorted_pos = s;
                }
            }

            if (best_sorted_pos == count) {
                size_t next_s = count;
                for (size_t s = 0; s < count; s++) {
                    if (!is_completed[sorted[s].orig_index]) {
                        next_s = s;
                        break;
                    }
                }
                if (next_s == count) break;
                double next_arr = sorted[next_s].p.arrival;
                append_segment(&sim, true, NULL, current_time, next_arr);
                current_time = next_arr;
                continue;
            }

            size_t chosen_idx = sorted[best_sorted_pos].orig_index;
            const Process *chosen = &processes[chosen_idx];
            first_start[chosen_idx] = current_time;
            has_first_start[chosen_idx] = true;
            append_segment(&sim, false, chosen->id, current_time, current_time + chosen->burst);
            current_time += chosen->burst;
            completion[chosen_idx] = current_time;
            is_completed[chosen_idx] = true;
            completed_count++;
        }
    }

    sim.results_len = count;
    double sum_wait = 0.0, sum_turn = 0.0, sum_resp = 0.0, max_comp = 0.0, busy = 0.0;

    for (size_t i = 0; i < count; i++) {
        ProcessResult *r = &sim.results[i];
        r->process = processes[i];
        r->completion = completion[i];
        r->first_start = first_start[i];
        r->turnaround = r->completion - processes[i].arrival;
        r->waiting = r->turnaround - processes[i].burst;
        r->response = r->first_start - processes[i].arrival;

        sum_wait += r->waiting;
        sum_turn += r->turnaround;
        sum_resp += r->response;
        busy += processes[i].burst;
        if (r->completion > max_comp) max_comp = r->completion;
    }

    sim.total_time = max_comp;
    sim.avg_waiting = sum_wait / (double)count;
    sim.avg_turnaround = sum_turn / (double)count;
    sim.avg_response = sum_resp / (double)count;
    sim.utilization = sim.total_time > 0.0 ? (busy / sim.total_time) * 100.0 : 0.0;
    sim.throughput = sim.total_time > 0.0 ? (double)count / sim.total_time : 0.0;

    int switches = 0;
    const char *prev_pid = NULL;
    for (size_t s = 0; s < sim.timeline_len; s++) {
        if (!sim.timeline[s].is_idle) {
            if (prev_pid != NULL && strcmp(prev_pid, sim.timeline[s].pid) != 0) switches++;
            prev_pid = sim.timeline[s].pid;
        }
    }
    sim.context_switches = switches;

    free(sorted);
    free(first_start);
    free(completion);
    free(has_first_start);
    free(is_completed);
    return sim;
}

void scheduler_free_simulation(Simulation *sim) {
    if (!sim) return;
    free(sim->timeline);
    free(sim->results);
    sim->timeline = NULL;
    sim->results = NULL;
    sim->timeline_len = 0;
    sim->timeline_cap = 0;
    sim->results_len = 0;
}

double scheduler_remaining_burst(const Process *process, const Simulation *sim, double time) {
    if (!process || !sim) return 0.0;
    double ran = 0.0;
    for (size_t s = 0; s < sim->timeline_len; s++) {
        const Segment *seg = &sim->timeline[s];
        if (!seg->is_idle && strcmp(seg->pid, process->id) == 0 && seg->start < time) {
            double upto = time < seg->end ? time : seg->end;
            double delta = upto - seg->start;
            if (delta > 0.0) ran += delta;
        }
    }
    double rem = process->burst - ran;
    return rem > 1e-12 ? rem : 0.0;
}

void scheduler_format_number(double value, char *buf, size_t cap) {
    if (!buf || cap == 0) return;
    if (fabs(value) < 1e-9) value = 0.0;
    double rounded = round(value);
    if (fabs(value - rounded) < 1e-9) {
        snprintf(buf, cap, "%.0f", rounded);
    } else {
        snprintf(buf, cap, "%.2f", value);
    }
}

static void write_csv_escaped(FILE *fp, const char *s) {
    fputc('"', fp);
    for (const char *p = s; *p; p++) {
        if (*p == '"') fputc('"', fp);
        fputc(*p, fp);
    }
    fputc('"', fp);
}

static void write_html_escaped(FILE *fp, const char *s) {
    for (const char *p = s; *p; p++) {
        switch (*p) {
            case '&': fputs("&amp;", fp); break;
            case '<': fputs("&lt;", fp); break;
            case '>': fputs("&gt;", fp); break;
            case '"': fputs("&quot;", fp); break;
            default: fputc(*p, fp); break;
        }
    }
}

bool scheduler_export_csv(const Simulation *sim, const char *filepath,
                          char *err_buf, size_t err_cap) {
    if (!sim || !filepath) return false;
    FILE *fp = fopen(filepath, "w");
    if (!fp) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Unable to write '%s'.", filepath);
        return false;
    }

    fprintf(fp, "\"Process ID\",\"Arrival Time\",\"Burst Time\",\"Completion Time\",\"Turnaround Time\",\"Waiting Time\",\"Response Time\",\"Priority\"\n");
    for (size_t i = 0; i < sim->results_len; i++) {
        const ProcessResult *r = &sim->results[i];
        char a[32], b[32], c[32], t[32], w[32], resp[32], prio[32];
        scheduler_format_number(r->process.arrival, a, sizeof(a));
        scheduler_format_number(r->process.burst, b, sizeof(b));
        scheduler_format_number(r->completion, c, sizeof(c));
        scheduler_format_number(r->turnaround, t, sizeof(t));
        scheduler_format_number(r->waiting, w, sizeof(w));
        scheduler_format_number(r->response, resp, sizeof(resp));
        scheduler_format_number(r->process.priority, prio, sizeof(prio));

        write_csv_escaped(fp, r->process.id);
        fprintf(fp, ",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\"\n",
                a, b, c, t, w, resp, prio);
    }

    fclose(fp);
    return true;
}

bool scheduler_export_html(const Simulation *sim, const char *filepath,
                           char *err_buf, size_t err_cap) {
    if (!sim || !filepath) return false;
    FILE *fp = fopen(filepath, "w");
    if (!fp) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Unable to write '%s'.", filepath);
        return false;
    }

    const AlgorithmInfo *info = scheduler_algo_info(sim->algorithm);
    char now_str[64] = "";
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    if (tm_info) strftime(now_str, sizeof(now_str), "%Y-%m-%d %H:%M:%S", tm_info);

    char aw[32], at[32], util[32], thru[32];
    scheduler_format_number(sim->avg_waiting, aw, sizeof(aw));
    scheduler_format_number(sim->avg_turnaround, at, sizeof(at));
    scheduler_format_number(sim->utilization, util, sizeof(util));
    scheduler_format_number(sim->throughput, thru, sizeof(thru));

    fprintf(fp,
            "<!doctype html><html><head><meta charset=\"UTF-8\">"
            "<title>CPU Scheduling Report</title>"
            "<style>body{font:14px Arial,sans-serif;padding:32px;color:#152038}"
            "h1{color:#5142b5}table{width:100%%;border-collapse:collapse;margin-top:22px}"
            "td,th{padding:10px;border:1px solid #dce2ed;text-align:left}"
            "th{background:#f0efff}.metrics{display:flex;gap:24px;margin:20px 0}"
            ".metric{padding:12px;background:#f6f7fc;border-radius:8px}</style></head><body>"
            "<h1>CPU Scheduling Visualizer</h1>"
            "<p>Simulation report &middot; %s &middot; %s</p>"
            "<div class=\"metrics\">"
            "<div class=\"metric\">Average waiting: %s</div>"
            "<div class=\"metric\">Average turnaround: %s</div>"
            "<div class=\"metric\">CPU utilization: %s%%</div>"
            "<div class=\"metric\">Throughput: %s</div>"
            "</div><h2>Per-process results</h2>"
            "<table><thead><tr><th>PID</th><th>Arrival</th><th>Burst</th>"
            "<th>Completion</th><th>Turnaround</th><th>Waiting</th>"
            "<th>Response</th><th>Priority</th></tr></thead><tbody>",
            info->full_name, now_str, aw, at, util, thru);

    for (size_t i = 0; i < sim->results_len; i++) {
        const ProcessResult *r = &sim->results[i];
        char a[32], b[32], c[32], t[32], w[32], resp[32], prio[32];
        scheduler_format_number(r->process.arrival, a, sizeof(a));
        scheduler_format_number(r->process.burst, b, sizeof(b));
        scheduler_format_number(r->completion, c, sizeof(c));
        scheduler_format_number(r->turnaround, t, sizeof(t));
        scheduler_format_number(r->waiting, w, sizeof(w));
        scheduler_format_number(r->response, resp, sizeof(resp));
        scheduler_format_number(r->process.priority, prio, sizeof(prio));

        fputs("<tr><td>", fp);
        write_html_escaped(fp, r->process.id);
        fprintf(fp, "</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>",
                a, b, c, t, w, resp, prio);
    }

    fprintf(fp,
            "</tbody></table>"
            "<p style=\"margin-top:32px;color:#68738a\">"
            "Turnaround = completion &minus; arrival &middot; "
            "Waiting = turnaround &minus; burst &middot; "
            "Response = first start &minus; arrival</p>"
            "<script>window.onload=function(){window.print();};</script>"
            "</body></html>\n");

    fclose(fp);
    return true;
}

static char *clean_csv_token(char *tok) {
    if (!tok) return NULL;
    while (*tok && isspace((unsigned char)*tok)) tok++;
    size_t len = strlen(tok);
    while (len > 0 && isspace((unsigned char)tok[len - 1])) tok[--len] = '\0';
    if (len >= 2 && tok[0] == '"' && tok[len - 1] == '"') {
        tok[len - 1] = '\0';
        tok++;
    }
    return tok;
}

bool scheduler_import_csv(const char *filepath, Process **out_procs, size_t *out_count,
                          char *err_buf, size_t err_cap) {
    if (!filepath || !out_procs || !out_count) return false;
    FILE *fp = fopen(filepath, "r");
    if (!fp) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Cannot open '%s'.", filepath);
        return false;
    }

    Process *list = NULL;
    size_t count = 0;
    size_t cap = 0;
    char line[512];
    size_t line_no = 0;

    while (fgets(line, sizeof(line), fp)) {
        line_no++;
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (len == 0) continue;

        char *cols[8] = {0};
        int ncols = 0;
        char *tok = strtok(line, ",");
        while (tok && ncols < 8) {
            cols[ncols++] = clean_csv_token(tok);
            tok = strtok(NULL, ",");
        }
        if (ncols < 3) {
            if (line_no == 1) continue;
            free(list);
            fclose(fp);
            if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Invalid CSV row at line %lu.", (unsigned long)line_no);
            return false;
        }

        const char *p1 = cols[0];
        const char *p2 = cols[1];
        const char *p3 = cols[2];
        const char *p_prio = (ncols >= 8) ? cols[7] : (ncols >= 4 ? cols[3] : NULL);

        char *end2 = NULL, *end3 = NULL, *end4 = NULL;
        double arrival = strtod(p2, &end2);
        double burst = strtod(p3, &end3);
        double priority = p_prio ? strtod(p_prio, &end4) : 1.0;
        if (end2 == p2 || end3 == p3) {
            if (line_no == 1) continue;
            free(list);
            fclose(fp);
            if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Non-numeric value at line %lu.", (unsigned long)line_no);
            return false;
        }

        if (count == cap) {
            size_t new_cap = cap == 0 ? 8 : cap * 2;
            Process *grown = (Process *)realloc(list, new_cap * sizeof(Process));
            if (!grown) {
                free(list);
                fclose(fp);
                return false;
            }
            list = grown;
            cap = new_cap;
        }

        Process *dst = &list[count++];
        snprintf(dst->id, sizeof(dst->id), "%s", p1);
        dst->arrival = arrival < 0.0 ? 0.0 : arrival;
        dst->burst = burst < 1.0 ? 1.0 : burst;
        dst->priority = priority;
    }

    fclose(fp);
    if (!scheduler_validate_processes(list, count, err_buf, err_cap)) {
        free(list);
        return false;
    }
    *out_procs = list;
    *out_count = count;
    return true;
}
