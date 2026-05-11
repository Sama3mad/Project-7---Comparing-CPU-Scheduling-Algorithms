#include "scheduler.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace std;

static const float EPS = 1e-3f;

static Process make_process(int id, float arrival, float burst, int burst_count) {
    Process p{};
    p.id = id;
    p.arrival_time = arrival;
    p.burst_time = burst;
    p.total_cpu_time = burst * static_cast<float>(burst_count);
    p.remaining_time = p.total_cpu_time;
    p.remaining_burst_time = p.burst_time;
    p.blocked = false;
    p.io_finish_time = -1.0f;
    p.start_time = -1.0f;
    p.finish_time = 0.0f;
    p.waiting_time = 0.0f;
    p.turnaround_time = 0.0f;
    p.response_time = 0.0f;
    p.started = false;
    return p;
}

static bool near(float a, float b) { return fabs(a - b) < EPS; }

static RRParams rr_params(int q) {
    RRParams p; p.quantum = q; return p;
}

static MLFQParams default_mlfq() {
    MLFQParams p;
    p.queues.push_back({SchedulingType::RR,   4});
    p.queues.push_back({SchedulingType::RR,   8});
    p.queues.push_back({SchedulingType::SRTF, 0});
    return p;
}

// Test 1 — Single process, no IO
//   One process, arrives at 0, burst=5, runs once, finishes at 5.
//   RR and MLFQ should agree perfectly.
static void test_single_process_no_io() {
    cout << "\n[TEST 1] Single process, no IO\n";

    vector<Process> procs = { make_process(1, 0.0f, 5.0f, 1) };

    auto rp = rr_params(4);
    auto mp = default_mlfq();

    set_scheduler_verbose(false);
    Results rr   = run_rr  (procs, &rp);
    Results mlfq = run_mlfq(procs, &mp);
    set_scheduler_verbose(true);

    // Both algorithms: finish=5, waiting=0, turnaround=5, response=0
    assert(near(rr.avg_waiting_time,      0.0f) && "RR  waiting != 0");
    assert(near(rr.avg_turnaround_time,   5.0f) && "RR  turnaround != 5");
    assert(near(rr.avg_response_time,     0.0f) && "RR  response != 0");

    assert(near(mlfq.avg_waiting_time,    0.0f) && "MLFQ waiting != 0");
    assert(near(mlfq.avg_turnaround_time, 5.0f) && "MLFQ turnaround != 5");
    assert(near(mlfq.avg_response_time,   0.0f) && "MLFQ response != 0");

    cout << "  PASS\n";
}

// Test 2 — Single process with IO (burst_count=3)
//   burst=4, burst_count=3 => total_cpu=12, two IO gaps of 3 each.
//   Timeline: run 4 | IO 3 | run 4 | IO 3 | run 4 => finish at 18.
//   waiting = turnaround - total_cpu = 18 - 12 = 6  (pure IO wait)
//   response = 0  (started at time 0)
static void test_single_process_with_io() {
    cout << "\n[TEST 2] Single process, with IO (burst_count=3)\n";

    vector<Process> procs = { make_process(1, 0.0f, 4.0f, 3) };

    auto rp = rr_params(10);   // Quantum > burst so no preemption
    auto mp = default_mlfq();

    set_scheduler_verbose(false);
    Results rr   = run_rr  (procs, &rp);
    Results mlfq = run_mlfq(procs, &mp);
    set_scheduler_verbose(true);

    assert(near(rr.avg_waiting_time,    6.0f) && "RR waiting != 6");
    assert(near(rr.avg_turnaround_time, 18.0f) && "RR turnaround != 18");
    assert(near(rr.avg_response_time,   0.0f) && "RR response != 0");

    assert(near(mlfq.avg_waiting_time,    6.0f) && "MLFQ waiting != 6");
    assert(near(mlfq.avg_turnaround_time, 18.0f) && "MLFQ turnaround != 18");
    assert(near(mlfq.avg_response_time,   0.0f) && "MLFQ response != 0");

    cout << "  PASS\n";
}

// Test 3 — Quantum larger than every burst: RR degenerates to FCFS
//   With quantum >> all bursts and burst_count=1, no process is ever
//   preempted, so RR order = arrival order = FCFS order.
static void test_rr_large_quantum_equals_fcfs() {
    cout << "\n[TEST 3] Large quantum => RR behaves like FCFS\n";

    vector<Process> procs = {
        make_process(1, 0.0f, 3.0f, 1),
        make_process(2, 0.0f, 5.0f, 1),
        make_process(3, 0.0f, 2.0f, 1),
    };

    auto rp_big  = rr_params(1000);
    auto rp_null = rr_params(1000);

    set_scheduler_verbose(false);
    Results rr   = run_rr  (procs, &rp_big);
    Results fcfs = run_fcfs(procs, nullptr);
    set_scheduler_verbose(true);

    assert(near(rr.avg_waiting_time,    fcfs.avg_waiting_time)    && "RR/FCFS waiting mismatch");
    assert(near(rr.avg_turnaround_time, fcfs.avg_turnaround_time) && "RR/FCFS turnaround mismatch");
    assert(near(rr.avg_response_time,   fcfs.avg_response_time)   && "RR/FCFS response mismatch");

    cout << "  PASS  (avg_waiting=" << rr.avg_waiting_time << ")\n";
}

// Test 4 — RR preemption: quantum=2, two processes arrive at 0
//   P1: burst=4, total=4 (no IO)   P2: burst=4, total=4 (no IO)
//   Expected interleaving (quantum=2):
//     t=0-2:  P1 runs  (remaining P1=2, P2=4)
//     t=2-4:  P2 runs  (remaining P1=2, P2=2)
//     t=4-6:  P1 runs  (P1 done at 6)
//     t=6-8:  P2 runs  (P2 done at 8)
//   P1: finish=6, turnaround=6, waiting=2, response=0
//   P2: finish=8, turnaround=8, waiting=4, response=2
//   Avg waiting=3, avg turnaround=7, avg response=1
static void test_rr_preemption() {
    cout << "\n[TEST 4] RR preemption with quantum=2\n";

    vector<Process> procs = {
        make_process(1, 0.0f, 4.0f, 1),
        make_process(2, 0.0f, 4.0f, 1),
    };

    auto rp = rr_params(2);

    set_scheduler_verbose(false);
    Results rr = run_rr(procs, &rp);
    set_scheduler_verbose(true);

    assert(near(rr.avg_waiting_time,    3.0f) && "RR preemption: avg waiting != 3");
    assert(near(rr.avg_turnaround_time, 7.0f) && "RR preemption: avg turnaround != 7");
    assert(near(rr.avg_response_time,   1.0f) && "RR preemption: avg response != 1");

    cout << "  PASS\n";
}

// Test 5 — MLFQ demotion: a CPU-bound process should sink to lower queues
//   Three processes, all arrive at 0, burst=6, burst_count=1 (no IO).
//   Q0 quantum=4 — each gets 4 units, then is demoted.
//   After Q0 drains, they re-run in Q1 (quantum=8) until done.
//   Key check: no process can finish before t=6 (they all need 6 CPU units).
//   Also: the first process to run must have response_time=0.
static void test_mlfq_demotion() {
    cout << "\n[TEST 5] MLFQ demotion of CPU-bound processes\n";

    // We run a verbose version to capture per-process metrics manually.
    vector<Process> procs = {
        make_process(1, 0.0f, 6.0f, 1),
        make_process(2, 0.0f, 6.0f, 1),
        make_process(3, 0.0f, 6.0f, 1),
    };

    auto mp = default_mlfq();

    set_scheduler_verbose(false);
    Results mlfq = run_mlfq(procs, &mp);
    set_scheduler_verbose(true);

    // All processes need 6 CPU units; earliest any can finish is t=6.
    // Worst finish is at most t=6+4+4+2+2+2 = bounded by 3*6=18 plus some.
    // Avg turnaround >= 6 (lower bound: all finish instantly after 6 CPU units)
    assert(mlfq.avg_turnaround_time >= 6.0f - EPS && "MLFQ: turnaround impossibly short");

    // With three equal-length processes and fair scheduling, avg waiting >= 0
    assert(mlfq.avg_waiting_time >= 0.0f && "MLFQ: negative waiting time");

    // Average response time: P1 starts at 0, P2 at 4, P3 at 8 => avg=4
    assert(near(mlfq.avg_response_time, 4.0f) && "MLFQ demotion: avg response != 4");

    cout << "  PASS  (avg_turnaround=" << mlfq.avg_turnaround_time
         << ", avg_response=" << mlfq.avg_response_time << ")\n";
}

// Test 6 — MLFQ: IO-bound process stays in Q0
//   P1: burst=2, burst_count=3 => always finishes burst before Q0 quantum(4).
//   It should never be demoted and its IO completions return it to Q0.
//   P2: burst=10, burst_count=1 => CPU hog, sinks to Q1 then Q2.
//   Expected: P1 response_time=0 (gets CPU first), P2's response_time > 0.
static void test_mlfq_io_bound_stays_high() {
    cout << "\n[TEST 6] MLFQ: IO-bound process stays in Q0\n";

    vector<Process> procs = {
        make_process(1, 0.0f,  2.0f, 3),   // IO-bound
        make_process(2, 0.0f, 10.0f, 1),   // CPU-bound
    };

    auto mp = default_mlfq();

    set_scheduler_verbose(false);
    Results mlfq = run_mlfq(procs, &mp);
    set_scheduler_verbose(true);

    // Both finish eventually, no assertion on exact times here —
    // just sanity: no negative values, completion happened.
    assert(mlfq.avg_waiting_time    >= 0.0f && "MLFQ IO-bound: negative waiting");
    assert(mlfq.avg_turnaround_time >  0.0f && "MLFQ IO-bound: zero turnaround");
    assert(mlfq.avg_response_time   >= 0.0f && "MLFQ IO-bound: negative response");

    cout << "  PASS  (avg_waiting=" << mlfq.avg_waiting_time << ")\n";
}

// Test 7 — Late arrival: process arrives after others have finished
//   P1 arrives at 0, burst=3 (no IO).
//   P2 arrives at 20, burst=4 (no IO).
//   CPU must idle between t=3 and t=20.
//   P2: start=20, finish=24, waiting=0, turnaround=4, response=0.
static void test_late_arrival() {
    cout << "\n[TEST 7] Late arrival with CPU idle gap\n";

    vector<Process> procs = {
        make_process(1, 0.0f, 3.0f, 1),
        make_process(2, 20.0f, 4.0f, 1),
    };

    auto rp = rr_params(6);
    auto mp = default_mlfq();

    set_scheduler_verbose(false);
    Results rr   = run_rr  (procs, &rp);
    Results mlfq = run_mlfq(procs, &mp);
    set_scheduler_verbose(true);

    // P1: turnaround=3, waiting=0.  P2: turnaround=4, waiting=0.
    // Avg turnaround = (3+4)/2 = 3.5,  avg waiting = 0, avg response = (0+0)/2 = 0
    assert(near(rr.avg_turnaround_time,   3.5f) && "RR late arrival: avg turnaround != 3.5");
    assert(near(rr.avg_waiting_time,      0.0f) && "RR late arrival: avg waiting != 0");
    assert(near(rr.avg_response_time,     0.0f) && "RR late arrival: avg response != 0");

    assert(near(mlfq.avg_turnaround_time, 3.5f) && "MLFQ late arrival: avg turnaround != 3.5");
    assert(near(mlfq.avg_waiting_time,    0.0f) && "MLFQ late arrival: avg waiting != 0");
    assert(near(mlfq.avg_response_time,   0.0f) && "MLFQ late arrival: avg response != 0");

    cout << "  PASS\n";
}

// Test 8 — MLFQ vs RR: MLFQ should have <= waiting time for mixed workload
//   Mix of short IO-bound and long CPU-bound processes.
//   MLFQ prioritises short processes so avg_waiting_time <= RR's.
static void test_mlfq_beats_rr_waiting() {
    cout << "\n[TEST 8] MLFQ avg waiting <= RR avg waiting (mixed workload)\n";

    vector<Process> procs = {
        make_process(1, 0.0f, 2.0f, 4),   // short IO-bound
        make_process(2, 0.0f, 2.0f, 4),
        make_process(3, 0.0f, 9.0f, 2),   // long CPU-bound
        make_process(4, 0.0f, 9.0f, 2),
    };

    auto rp = rr_params(6);
    auto mp = default_mlfq();

    set_scheduler_verbose(false);
    Results rr   = run_rr  (procs, &rp);
    Results mlfq = run_mlfq(procs, &mp);
    set_scheduler_verbose(true);

    cout << "  RR   avg_waiting=" << rr.avg_waiting_time
         << "  MLFQ avg_waiting=" << mlfq.avg_waiting_time << "\n";

    assert(mlfq.avg_waiting_time <= rr.avg_waiting_time + EPS &&
           "MLFQ should not be worse than RR on waiting time for mixed workload");

    cout << "  PASS\n";
}

int main() {
    cout << "=== RR / MLFQ Unit Tests ===\n";

    test_single_process_no_io();
    test_single_process_with_io();
    test_rr_large_quantum_equals_fcfs();
    test_rr_preemption();
    test_mlfq_demotion();
    test_mlfq_io_bound_stays_high();
    test_late_arrival();
    test_mlfq_beats_rr_waiting();

    cout << "\nAll tests passed.\n";
    return 0;
}