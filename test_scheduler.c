#include "scheduler.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int near_eq(double a, double b) {
    return fabs(a - b) < 1e-6;
}

static void test_fcfs_sample(void) {
    Process procs[4] = {
        {"P1", 0, 7, 3},
        {"P2", 2, 4, 1},
        {"P3", 4, 1, 4},
        {"P4", 5, 4, 2}
    };
    Simulation sim = scheduler_run(procs, 4, ALGO_FCFS, (ScheduleOptions){2, false});
    assert(sim.results_len == 4);
    assert(near_eq(sim.results[0].completion, 7));
    assert(near_eq(sim.results[1].completion, 11));
    assert(near_eq(sim.results[2].completion, 12));
    assert(near_eq(sim.results[3].completion, 16));
    assert(near_eq(sim.avg_waiting, 4.75));
    assert(near_eq(sim.utilization, 100.0));
    assert(sim.context_switches == 3);
    scheduler_free_simulation(&sim);
}

static void test_sjf_sample(void) {
    Process procs[4] = {
        {"P1", 0, 7, 3},
        {"P2", 2, 4, 1},
        {"P3", 4, 1, 4},
        {"P4", 5, 4, 2}
    };
    Simulation sim = scheduler_run(procs, 4, ALGO_SJF, (ScheduleOptions){2, false});
    assert(sim.results_len == 4);
    assert(near_eq(sim.results[0].completion, 7));
    assert(near_eq(sim.results[2].completion, 8));
    assert(near_eq(sim.results[1].completion, 12));
    assert(near_eq(sim.results[3].completion, 16));
    assert(near_eq(sim.avg_waiting, 4.0));
    scheduler_free_simulation(&sim);
}

static void test_priority_directions(void) {
    Process procs[4] = {
        {"P1", 0, 7, 3},
        {"P2", 2, 4, 1},
        {"P3", 4, 1, 4},
        {"P4", 5, 4, 2}
    };
    Simulation sim_hi = scheduler_run(procs, 4, ALGO_PRIORITY, (ScheduleOptions){2, false});
    assert(near_eq(sim_hi.results[0].completion, 7));
    assert(near_eq(sim_hi.results[1].completion, 11));
    assert(near_eq(sim_hi.results[3].completion, 15));
    assert(near_eq(sim_hi.results[2].completion, 16));
    assert(near_eq(sim_hi.avg_waiting, 5.5));
    scheduler_free_simulation(&sim_hi);

    Simulation sim_lo = scheduler_run(procs, 4, ALGO_PRIORITY, (ScheduleOptions){2, true});
    assert(near_eq(sim_lo.results[0].completion, 7));
    assert(near_eq(sim_lo.results[2].completion, 8));
    assert(near_eq(sim_lo.results[3].completion, 12));
    assert(near_eq(sim_lo.results[1].completion, 16));
    scheduler_free_simulation(&sim_lo);
}

static void test_rr_and_ready_queue(void) {
    Process procs[4] = {
        {"P1", 0, 7, 3},
        {"P2", 2, 4, 1},
        {"P3", 4, 1, 4},
        {"P4", 5, 4, 2}
    };
    Simulation sim = scheduler_run(procs, 4, ALGO_RR, (ScheduleOptions){2, false});
    assert(sim.has_quantum && sim.quantum == 2);
    assert(near_eq(sim.results[0].completion, 16));
    assert(near_eq(sim.results[1].completion, 9));
    assert(near_eq(sim.results[2].completion, 7));
    assert(near_eq(sim.results[3].completion, 15));

    char q_ids[4][MAX_PID_LEN];
    size_t q_len = scheduler_get_rr_ready_queue(procs, 4, &sim, 4.0, q_ids, 4);
    assert(q_len == 2);
    assert(strcmp(q_ids[0], "P3") == 0);
    assert(strcmp(q_ids[1], "P2") == 0);

    q_len = scheduler_get_rr_ready_queue(procs, 4, &sim, 6.0, q_ids, 4);
    assert(q_len == 3);
    assert(strcmp(q_ids[0], "P2") == 0);
    assert(strcmp(q_ids[1], "P4") == 0);
    assert(strcmp(q_ids[2], "P1") == 0);

    scheduler_free_simulation(&sim);
}

static void test_idle_and_exports(void) {
    Process procs[2] = {
        {"P1", 2, 3, 1},
        {"P2", 8, 2, 1}
    };
    Simulation sim = scheduler_run(procs, 2, ALGO_FCFS, (ScheduleOptions){2, false});
    assert(sim.timeline_len == 4);
    assert(sim.timeline[0].is_idle && near_eq(sim.timeline[0].end, 2));
    assert(near_eq(sim.utilization, 50.0));
    assert(sim.context_switches == 1);

    char err[256];
    assert(scheduler_export_csv(&sim, "tmp_test.csv", err, sizeof(err)));
    assert(scheduler_export_html(&sim, "tmp_test.html", err, sizeof(err)));

    Process *imported = NULL;
    size_t imp_count = 0;
    assert(scheduler_import_csv("tmp_test.csv", &imported, &imp_count, err, sizeof(err)));
    assert(imp_count == 2);
    assert(strcmp(imported[0].id, "P1") == 0);
    assert(near_eq(imported[1].arrival, 8));

    free(imported);
    remove("tmp_test.csv");
    remove("tmp_test.html");
    scheduler_free_simulation(&sim);
}

int main(void) {
    test_fcfs_sample();
    test_sjf_sample();
    test_priority_directions();
    test_rr_and_ready_queue();
    test_idle_and_exports();
    printf("All tests passed!\n");
    return 0;
}
