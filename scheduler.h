#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <stdbool.h>
#include <stddef.h>

#define MAX_PID_LEN 64

typedef enum {
    ALGO_FCFS = 0,
    ALGO_SJF = 1,
    ALGO_RR = 2,
    ALGO_PRIORITY = 3,
    ALGO_COUNT = 4
} Algorithm;

typedef struct {
    char id[MAX_PID_LEN];
    double arrival;
    double burst;
    double priority;
} Process;

typedef struct {
    bool is_idle;
    char pid[MAX_PID_LEN];
    double start;
    double end;
} Segment;

typedef struct {
    Process process;
    double completion;
    double turnaround;
    double waiting;
    double response;
    double first_start;
} ProcessResult;

typedef struct {
    Algorithm algorithm;
    Segment *timeline;
    size_t timeline_len;
    size_t timeline_cap;
    ProcessResult *results;
    size_t results_len;
    double avg_waiting;
    double avg_turnaround;
    double avg_response;
    double utilization;
    double throughput;
    double total_time;
    int context_switches;
    int quantum;
    bool has_quantum;
} Simulation;

typedef struct {
    int quantum;
    bool low_priority_first;
} ScheduleOptions;

typedef struct {
    const char *short_name;
    const char *full_name;
    const char *kind;
    const char *description;
} AlgorithmInfo;

const AlgorithmInfo *scheduler_algo_info(Algorithm algo);
bool scheduler_validate_processes(const Process *processes, size_t count,
                                  char *err_buf, size_t err_cap);
Simulation scheduler_run(const Process *processes, size_t count,
                         Algorithm algo, ScheduleOptions options);
void scheduler_free_simulation(Simulation *sim);
size_t scheduler_get_rr_ready_queue(const Process *processes, size_t count,
                                    const Simulation *sim, double time,
                                    char out_ids[][MAX_PID_LEN], size_t max_out);
double scheduler_remaining_burst(const Process *process, const Simulation *sim, double time);
void scheduler_format_number(double value, char *buf, size_t cap);

bool scheduler_export_csv(const Simulation *sim, const char *filepath,
                          char *err_buf, size_t err_cap);
bool scheduler_export_html(const Simulation *sim, const char *filepath,
                           char *err_buf, size_t err_cap);
bool scheduler_import_csv(const char *filepath, Process **out_procs, size_t *out_count,
                          char *err_buf, size_t err_cap);

#endif /* SCHEDULER_H */
