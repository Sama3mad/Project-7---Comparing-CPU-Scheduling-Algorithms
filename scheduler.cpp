#include "scheduler.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <vector>

using namespace std;

// Small epsilon for float comparisons.
const float EPS = 1e-6f;
static bool g_scheduler_verbose = true;

void set_scheduler_verbose(bool enabled) {
    g_scheduler_verbose = enabled;
}

// Resets all calculated runtime fields before each algorithm run.
static void reset_runtime_fields(vector<Process>& processes) {
    for (size_t i = 0; i < processes.size(); ++i) {
        processes[i].remaining_time = processes[i].burst_time;
        processes[i].start_time = -1.0f;
        processes[i].finish_time = 0.0f;
        processes[i].waiting_time = 0.0f;
        processes[i].turnaround_time = 0.0f;
        processes[i].response_time = 0.0f;
        processes[i].started = false;
    }
}

// Computes average waiting / turnaround / response times.
static Results compute_averages(const vector<Process>& processes) {
    Results result{0.0f, 0.0f, 0.0f};

    if (processes.empty()) {
        return result;
    }

    float total_waiting = 0.0f;
    float total_turnaround = 0.0f;
    float total_response = 0.0f;

    for (size_t i = 0; i < processes.size(); ++i) {
        total_waiting += processes[i].waiting_time;
        total_turnaround += processes[i].turnaround_time;
        total_response += processes[i].response_time;
    }

    float n = static_cast<float>(processes.size());
    result.avg_waiting_time = total_waiting / n;
    result.avg_turnaround_time = total_turnaround / n;
    result.avg_response_time = total_response / n;
    return result;
}

Results run_fcfs(vector<Process> processes, void* params) {
    (void)params;  // Explicitly ignore unused params.

    reset_runtime_fields(processes);

    // Step 1: Sort by arrival time, then ID (tie-break).
    sort(processes.begin(), processes.end(), [](const Process& a, const Process& b) {
        if (fabs(a.arrival_time - b.arrival_time) > EPS) {
            return a.arrival_time < b.arrival_time;
        }
        return a.id < b.id;
    });

    float current_time = 0.0f;

    // Step 2+3: Run each process to completion in sorted order.
    for (size_t i = 0; i < processes.size(); ++i) {
        // If CPU is idle, jump to arrival time.
        if (current_time + EPS < processes[i].arrival_time) {
            current_time = processes[i].arrival_time;
        }

        processes[i].start_time = current_time;
        processes[i].started = true;

        processes[i].finish_time = current_time + processes[i].burst_time;
        current_time = processes[i].finish_time;

        processes[i].turnaround_time = processes[i].finish_time - processes[i].arrival_time;
        processes[i].waiting_time = processes[i].turnaround_time - processes[i].burst_time;
        processes[i].response_time = processes[i].start_time - processes[i].arrival_time;
    }

    // Print per-process details for manual verification.
    if (g_scheduler_verbose) {
        cout << "\n=== FCFS Per-Process Metrics ===\n";
        cout << "ID\tArrival\tBurst\tStart\tFinish\tWaiting\tTurnaround\tResponse\n";
        for (size_t i = 0; i < processes.size(); ++i) {
            cout << processes[i].id << '\t' << processes[i].arrival_time << '\t' << processes[i].burst_time
                 << '\t' << processes[i].start_time << '\t' << processes[i].finish_time << '\t'
                 << processes[i].waiting_time << '\t' << processes[i].turnaround_time << "\t\t"
                 << processes[i].response_time << '\n';
        }
    }

    return compute_averages(processes);
}

Results run_srtf(vector<Process> processes, void* params) {
    (void)params;  // Explicitly ignore unused params.

    reset_runtime_fields(processes);

    const int total_processes = static_cast<int>(processes.size());
    int completed = 0;
    float current_time = 0.0f;

    while (completed < total_processes) {
        int chosen_index = -1;

        // Find arrived process with smallest remaining time.
        for (int i = 0; i < total_processes; ++i) {
            bool arrived = processes[i].arrival_time <= current_time + EPS;
            bool unfinished = processes[i].remaining_time > EPS;

            if (!arrived || !unfinished) {
                continue;
            }

            if (chosen_index == -1) {
                chosen_index = i;
                continue;
            }

            // Primary: smaller remaining time
            if (processes[i].remaining_time + EPS < processes[chosen_index].remaining_time) {
                chosen_index = i;
            } else if (fabs(processes[i].remaining_time - processes[chosen_index].remaining_time) <= EPS) {
                // Tie #1: lower arrival time
                if (processes[i].arrival_time + EPS < processes[chosen_index].arrival_time) {
                    chosen_index = i;
                } else if (fabs(processes[i].arrival_time - processes[chosen_index].arrival_time) <= EPS) {
                    // Tie #2: lower ID
                    if (processes[i].id < processes[chosen_index].id) {
                        chosen_index = i;
                    }
                }
            }
        }

        // If nobody has arrived yet, jump time to next arrival.
        if (chosen_index == -1) {
            float next_arrival = numeric_limits<float>::max();
            for (int i = 0; i < total_processes; ++i) {
                if (processes[i].remaining_time > EPS && processes[i].arrival_time < next_arrival) {
                    next_arrival = processes[i].arrival_time;
                }
            }
            current_time = next_arrival;
            continue;
        }

        // Record first CPU time for response-time calculation.
        if (!processes[chosen_index].started) {
            processes[chosen_index].started = true;
            processes[chosen_index].start_time = current_time;
        }

        // Find nearest future arrival to decide how long we can run before a preemption check.
        float next_arrival = numeric_limits<float>::max();
        for (int i = 0; i < total_processes; ++i) {
            bool is_future = processes[i].arrival_time > current_time + EPS;
            bool unfinished = processes[i].remaining_time > EPS;
            if (is_future && unfinished && processes[i].arrival_time < next_arrival) {
                next_arrival = processes[i].arrival_time;
            }
        }

        // Run until either process finishes or next process arrives.
        float run_time = processes[chosen_index].remaining_time;
        if (next_arrival < numeric_limits<float>::max()) {
            float time_until_next_arrival = next_arrival - current_time;
            if (time_until_next_arrival + EPS < run_time) {
                run_time = time_until_next_arrival;
            }
        }

        processes[chosen_index].remaining_time -= run_time;
        current_time += run_time;

        // If it finished now, record finish time.
        if (processes[chosen_index].remaining_time <= EPS) {
            processes[chosen_index].remaining_time = 0.0f;
            processes[chosen_index].finish_time = current_time;
            completed++;
        }
    }

    // After all complete, compute final times for each process.
    for (int i = 0; i < total_processes; ++i) {
        processes[i].turnaround_time = processes[i].finish_time - processes[i].arrival_time;
        processes[i].waiting_time = processes[i].turnaround_time - processes[i].burst_time;
        processes[i].response_time = processes[i].start_time - processes[i].arrival_time;
    }

    // Print per-process details for manual verification.
    if (g_scheduler_verbose) {
        cout << "\n=== SRTF (Preemptive SJF) Per-Process Metrics ===\n";
        cout << "ID\tArrival\tBurst\tStart\tFinish\tWaiting\tTurnaround\tResponse\n";
        for (size_t i = 0; i < processes.size(); ++i) {
            cout << processes[i].id << '\t' << processes[i].arrival_time << '\t' << processes[i].burst_time
                 << '\t' << processes[i].start_time << '\t' << processes[i].finish_time << '\t'
                 << processes[i].waiting_time << '\t' << processes[i].turnaround_time << "\t\t"
                 << processes[i].response_time << '\n';
        }
    }

    return compute_averages(processes);
}

vector<Process> generate_processes(int n, double lambda_arrival, double lambda_burst,
                                   mt19937& rng) {
    vector<Process> processes;
    processes.reserve(static_cast<size_t>(n));

    // Exponential distribution for inter-arrival times.
    exponential_distribution<double> arrival_distribution(lambda_arrival);

    // Exponential distribution for burst times.
    exponential_distribution<double> burst_distribution(lambda_burst);

    double current_arrival_time = 0.0;

    for (int i = 0; i < n; ++i) {
        // Arrival times are cumulative sums of inter-arrival samples.
        double inter_arrival = arrival_distribution(rng);
        current_arrival_time += inter_arrival;

        // Burst time is sampled independently for each process.
        double sampled_burst = burst_distribution(rng);

        // Ensure burst time is never zero (minimum 0.1 as requested).
        if (sampled_burst < 0.1) {
            sampled_burst = 0.1;
        }

        Process p;
        p.id = i + 1;
        p.arrival_time = static_cast<float>(current_arrival_time);
        p.burst_time = static_cast<float>(sampled_burst);
        p.remaining_time = p.burst_time;
        p.start_time = -1.0f;
        p.finish_time = 0.0f;
        p.waiting_time = 0.0f;
        p.turnaround_time = 0.0f;
        p.response_time = 0.0f;
        p.started = false;

        processes.push_back(p);
    }

    return processes;
}
