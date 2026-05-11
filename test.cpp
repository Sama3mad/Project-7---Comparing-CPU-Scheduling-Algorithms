#include "scheduler.h"

#include <cmath>
#include <functional>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using namespace std;

namespace {

const float EPS = 0.02f;

static Process make_simple_process(int id, float arrival, float burst) {
    Process p{};
    p.id = id;
    p.arrival_time = arrival;
    p.burst_time = burst;
    p.total_cpu_time = burst;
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

static bool approx_equal(float a, float b) {
    return fabs(a - b) <= EPS;
}

// On success: print expected vs actual (numbers are the last lines for each check).
static bool check_averages(const string& algo_label,
                           const Results& got,
                           float exp_wait,
                           float exp_turnaround,
                           float exp_response) {
    bool ok = true;
    if (!approx_equal(got.avg_waiting_time, exp_wait)) {
        cout << "    FAIL " << algo_label << " avg_waiting: expected " << exp_wait
             << ", got " << got.avg_waiting_time << '\n';
        ok = false;
    }
    if (!approx_equal(got.avg_turnaround_time, exp_turnaround)) {
        cout << "    FAIL " << algo_label << " avg_turnaround: expected " << exp_turnaround
             << ", got " << got.avg_turnaround_time << '\n';
        ok = false;
    }
    if (!approx_equal(got.avg_response_time, exp_response)) {
        cout << "    FAIL " << algo_label << " avg_response: expected " << exp_response
             << ", got " << got.avg_response_time << '\n';
        ok = false;
    }

    cout << fixed << setprecision(4);

    if (ok) {
        cout << "    PASSED " << algo_label << '\n';
        cout << "      Expected averages: waiting=" << exp_wait << "  turnaround=" << exp_turnaround
             << "  response=" << exp_response << '\n';
        cout << "      Program averages:  waiting=" << got.avg_waiting_time << "  turnaround="
             << got.avg_turnaround_time << "  response=" << got.avg_response_time << '\n';
    }

    cout << defaultfloat;
    return ok;
}

using TestFn = function<bool()>;

static bool test_01_demo_three_processes() {
    cout << "    Picture: P1 is a long job up front; the smaller ones show up while P1 still wants the CPU.\n";
    cout << "    With FCFS you get P1 0-8, then P2 8-11, then P3 11-12; the short ones wait in line.\n";
    cout << "    With SRTF the CPU keeps switching to whoever has the least work left, so things finish sooner on average.\n";

    vector<Process> processes = {
        make_simple_process(1, 0.0f, 8.0f),
        make_simple_process(2, 1.0f, 3.0f),
        make_simple_process(3, 2.0f, 1.0f)
    };
    Results fcfs = run_fcfs(processes, nullptr);
    Results srtf = run_srtf(processes, nullptr);

    bool a = check_averages("FCFS", fcfs, 16.0f / 3.0f, 28.0f / 3.0f, 16.0f / 3.0f);
    bool b = check_averages("SRTF", srtf, 5.0f / 3.0f, 17.0f / 3.0f, 0.0f);
    return a && b;
}

static bool test_02_single_process_late_arrival() {
    cout << "    Just one process. Nothing happens until time 5, then it runs for 2 units and is done at 7.\n";
    cout << "    With only one job, FCFS and SRTF should spit out the same answer; there is nothing to reorder.\n";

    vector<Process> processes = {make_simple_process(1, 5.0f, 2.0f)};
    Results fcfs = run_fcfs(processes, nullptr);
    Results srtf = run_srtf(processes, nullptr);

    bool a = check_averages("FCFS", fcfs, 0.0f, 2.0f, 0.0f);
    bool b = check_averages("SRTF", srtf, 0.0f, 2.0f, 0.0f);
    return a && b;
}

static bool test_03_two_same_arrival_fcfs_long_first() {
    cout << "    Two jobs land at the same time. P1 is listed first, so FCFS runs all of P1's burst before P2.\n";
    cout << "    So you see P1 from 0 to 4, then P2 from 4 to 5.\n";

    vector<Process> processes = {
        make_simple_process(1, 0.0f, 4.0f),
        make_simple_process(2, 0.0f, 1.0f)
    };
    Results fcfs = run_fcfs(processes, nullptr);
    return check_averages("FCFS", fcfs, 2.0f, 4.5f, 2.0f);
}

static bool test_04_two_same_arrival_srtf_short_first() {
    cout << "    Same two jobs as the last test, but now SRTF grabs whoever has less CPU left.\n";
    cout << "    P2 (length 1) goes 0-1, then P1 finishes 1-5.\n";

    vector<Process> processes = {
        make_simple_process(1, 0.0f, 4.0f),
        make_simple_process(2, 0.0f, 1.0f)
    };
    Results srtf = run_srtf(processes, nullptr);
    return check_averages("SRTF", srtf, 0.5f, 3.0f, 0.5f);
}

static bool test_05_two_processes_separated_fcfs_and_srtf() {
    cout << "    P1 is done by time 2; P2 does not even show up until time 10. Lots of idle CPU in the middle.\n";
    cout << "    They never fight for the processor, so FCFS and SRTF should look identical.\n";

    vector<Process> processes = {
        make_simple_process(1, 0.0f, 2.0f),
        make_simple_process(2, 10.0f, 1.0f)
    };
    Results fcfs = run_fcfs(processes, nullptr);
    Results srtf = run_srtf(processes, nullptr);

    bool a = check_averages("FCFS", fcfs, 0.0f, 1.5f, 0.0f);
    bool b = check_averages("SRTF", srtf, 0.0f, 1.5f, 0.0f);
    return a && b;
}

static bool test_06_three_unit_bursts_staggered() {
    cout << "    Three one-unit bursts at times 0, 1, and 2. Only one person is ever ready at once.\n";
    cout << "    So FCFS and SRTF end up doing the exact same thing.\n";

    vector<Process> processes = {
        make_simple_process(1, 0.0f, 1.0f),
        make_simple_process(2, 1.0f, 1.0f),
        make_simple_process(3, 2.0f, 1.0f)
    };
    Results fcfs = run_fcfs(processes, nullptr);
    Results srtf = run_srtf(processes, nullptr);

    bool a = check_averages("FCFS", fcfs, 0.0f, 1.0f, 0.0f);
    bool b = check_averages("SRTF", srtf, 0.0f, 1.0f, 0.0f);
    return a && b;
}

static bool test_07_three_same_arrival_srtf_by_length() {
    cout << "    Everyone arrives at time 0 with bursts 10, 5, and 1.\n";
    cout << "    SRTF should chew through the 1, then the 5, then the 10.\n";

    vector<Process> processes = {
        make_simple_process(1, 0.0f, 10.0f),
        make_simple_process(2, 0.0f, 5.0f),
        make_simple_process(3, 0.0f, 1.0f)
    };
    Results srtf = run_srtf(processes, nullptr);
    return check_averages("SRTF", srtf, 7.0f / 3.0f, 23.0f / 3.0f, 7.0f / 3.0f);
}

static bool test_08_three_same_arrival_fcfs_queue_order() {
    cout << "    Same three jobs as before, but FCFS just walks the queue: P1, then P2, then P3.\n";
    cout << "    So you get P1 0-10, P2 10-15, P3 15-16; the big one blocks the small ones.\n";

    vector<Process> processes = {
        make_simple_process(1, 0.0f, 10.0f),
        make_simple_process(2, 0.0f, 5.0f),
        make_simple_process(3, 0.0f, 1.0f)
    };
    Results fcfs = run_fcfs(processes, nullptr);
    return check_averages("FCFS", fcfs, 25.0f / 3.0f, 41.0f / 3.0f, 25.0f / 3.0f);
}

}  // namespace

int main() {
    set_scheduler_verbose(false);

    const vector<pair<string, TestFn>> tests = {
        {"01 - Demo P1(0,8) P2(1,3) P3(2,1) - FCFS + SRTF", test_01_demo_three_processes},
        {"02 - One job arrives late (t=5), burst 2 - FCFS + SRTF", test_02_single_process_late_arrival},
        {"03 - Two jobs arrive at t=0: bursts 4,1 - FCFS (long first in queue)", test_03_two_same_arrival_fcfs_long_first},
        {"04 - Two jobs arrive at t=0: bursts 4,1 - SRTF (short first)", test_04_two_same_arrival_srtf_short_first},
        {"05 - Jobs far apart in time - FCFS + SRTF (same)", test_05_two_processes_separated_fcfs_and_srtf},
        {"06 - Three jobs, bursts 1,1,1 at t=0,1,2 - FCFS + SRTF (same)", test_06_three_unit_bursts_staggered},
        {"07 - Three jobs all at t=0: bursts 10,5,1 - SRTF only", test_07_three_same_arrival_srtf_by_length},
        {"08 - Three jobs all at t=0: bursts 10,5,1 - FCFS (queue order)", test_08_three_same_arrival_fcfs_queue_order},
    };

    cout << "========================================\n";
    cout << "  FCFS / SRTF - multiple correctness tests\n";
    cout << "========================================\n\n";

    int passed = 0;
    int total = static_cast<int>(tests.size());

    for (int i = 0; i < total; ++i) {
        const string& title = tests[i].first;
        cout << "[TEST " << (i + 1) << "/" << total << "] " << title << '\n';
        if (tests[i].second()) {
            cout << "  >>> Case passed: everything above lines up.\n\n";
            passed++;
        } else {
            cout << "  >>> Case failed: scroll up for the FAIL lines.\n\n";
        }
    }

    cout << "========================================\n";
    cout << "  Summary: " << passed << " / " << total << " test cases passed\n";
    if (passed == total) {
        cout << "  ALL TESTS PASSED\n";
        cout << "========================================\n";
        return 0;
    }
    cout << "  SOME TESTS FAILED\n";
    cout << "========================================\n";
    return 1;
}
