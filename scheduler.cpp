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
const float IO_TIME = 3.0f;
static bool g_scheduler_verbose = true;

void set_scheduler_verbose(bool enabled) {
    g_scheduler_verbose = enabled;
}

// Resets all calculated runtime fields before each algorithm run.
static void reset_runtime_fields(vector<Process>& processes) {
    for (size_t i = 0; i < processes.size(); ++i) {
        processes[i].remaining_burst_time = processes[i].burst_time;
        processes[i].blocked = false;
        processes[i].io_finish_time = -1.0f;
        
        processes[i].remaining_time = processes[i].total_cpu_time;
        processes[i].start_time = -1.0f;
        processes[i].finish_time = 0.0f;
        processes[i].waiting_time = 0.0f;
        processes[i].turnaround_time = 0.0f;
        processes[i].response_time = 0.0f;
        processes[i].started = false;
    }
}

// Computes per-process turnaround / waiting / response metrics.
static void finalize_process_metrics(vector<Process>& processes) {
    for (size_t i = 0; i < processes.size(); ++i) {
        processes[i].turnaround_time = processes[i].finish_time - processes[i].arrival_time;
        processes[i].waiting_time = processes[i].turnaround_time - processes[i].total_cpu_time;
        processes[i].response_time = processes[i].start_time - processes[i].arrival_time;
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

Results run_rr(vector<Process> processes, void* params) {

    RRParams* rr_params = static_cast<RRParams*>(params);
    int quantum = rr_params->quantum;

    reset_runtime_fields(processes);

    queue<int> ready_queue;
    vector<int> blocked_list;

    int n = static_cast<int>(processes.size());

    int completed = 0;
    int next_arrival_index = 0;
    float current_time = 0.0f;

    while (completed < n) {

        // Add new arrivals
        while (next_arrival_index < n &&
               processes[next_arrival_index].arrival_time <= current_time + EPS) {

            ready_queue.push(next_arrival_index);

            next_arrival_index++;
        }

        // Unblock IO-completed processes
        vector<int> still_blocked;

        for (int index : blocked_list) {

            if (processes[index].io_finish_time <= current_time + EPS) {

                processes[index].blocked = false;
                processes[index].remaining_burst_time = processes[index].burst_time;
                ready_queue.push(index);
            }
            else {
                still_blocked.push_back(index);
            }
        }

        blocked_list = still_blocked;

        // CPU idle
        if (ready_queue.empty()) {

            float next_event = numeric_limits<float>::max();

            if (next_arrival_index < n) {
                next_event =
                    min(next_event,
                        processes[next_arrival_index].arrival_time);
            }

            for (int index : blocked_list) {
                next_event =
                    min(next_event,
                        processes[index].io_finish_time);
            }

            current_time = next_event;

            continue;
        }

        // Run process
        int index = ready_queue.front();

        ready_queue.pop();

        Process& p = processes[index];

        if (!p.started) {
            p.started = true;
            p.start_time = current_time;
        }

        float run_time =
            min({
                static_cast<float>(quantum), p.remaining_time, p.remaining_burst_time
            });

        p.remaining_time -= run_time;
        p.remaining_burst_time -= run_time;
        current_time += run_time;

        // Add arrivals during execution
        while (next_arrival_index < n &&
               processes[next_arrival_index].arrival_time <= current_time + EPS) {

            ready_queue.push(next_arrival_index);
            next_arrival_index++;
        }

        // Process finished
        if (p.remaining_time <= EPS) {
            p.remaining_time = 0.0f;
            p.finish_time = current_time;
            completed++;
        }

        // CPU burst finished -> IO
        else if (p.remaining_burst_time <= EPS) {
            p.blocked = true;
            p.io_finish_time = current_time + IO_TIME;
            blocked_list.push_back(index);
        }

        // Quantum expired -> back to ready queue
        else {
            ready_queue.push(index);
        }
    }

    finalize_process_metrics(processes);

    if (g_scheduler_verbose) {

        cout << "\n=== RR Per-Process Metrics ===\n";

        cout << "ID\tArrival\tBurst\tStart\tFinish\tWaiting\tTurnaround\tResponse\n";

        for (size_t i = 0; i < processes.size(); ++i) {

            cout << processes[i].id << '\t'
                 << processes[i].arrival_time << '\t'
                 << processes[i].burst_time << '\t'
                 << processes[i].start_time << '\t'
                 << processes[i].finish_time << '\t'
                 << processes[i].waiting_time << '\t'
                 << processes[i].turnaround_time << "\t\t"
                 << processes[i].response_time << '\n';
        }
    }

    return compute_averages(processes);
}

Results run_fcfs(vector<Process> processes, void* params) {
    (void)params;  // Explicitly ignore unused params.

    reset_runtime_fields(processes);
    queue<int> ready_queue;
    vector<int> blocked_list;

    int n = static_cast<int>(processes.size());
    int completed = 0;
    int next_arrival_index = 0;
    float current_time = 0.0f;

    while (completed < n) {
        // Add new arrivals.
        while (next_arrival_index < n &&
               processes[next_arrival_index].arrival_time <= current_time + EPS) {
            ready_queue.push(next_arrival_index);
            next_arrival_index++;
        }

        // Unblock IO-completed processes.
        vector<int> still_blocked;
        for (int index : blocked_list) {
            if (processes[index].io_finish_time <= current_time + EPS) {
                processes[index].blocked = false;
                processes[index].remaining_burst_time = processes[index].burst_time;
                ready_queue.push(index);
            } else {
                still_blocked.push_back(index);
            }
        }
        blocked_list = still_blocked;

        // CPU idle: jump to next arrival or IO completion.
        if (ready_queue.empty()) {
            float next_event = numeric_limits<float>::max();
            if (next_arrival_index < n) {
                next_event = min(next_event, processes[next_arrival_index].arrival_time);
            }
            for (int index : blocked_list) {
                next_event = min(next_event, processes[index].io_finish_time);
            }
            current_time = next_event;
            continue;
        }

        int index = ready_queue.front();
        ready_queue.pop();
        Process& p = processes[index];

        if (!p.started) {
            p.started = true;
            p.start_time = current_time;
        }

        float run_time = min(p.remaining_time, p.remaining_burst_time);
        p.remaining_time -= run_time;
        p.remaining_burst_time -= run_time;
        current_time += run_time;

        // Add arrivals that happened while CPU was busy.
        while (next_arrival_index < n &&
               processes[next_arrival_index].arrival_time <= current_time + EPS) {
            ready_queue.push(next_arrival_index);
            next_arrival_index++;
        }

        // Process completed.
        if (p.remaining_time <= EPS) {
            p.remaining_time = 0.0f;
            p.finish_time = current_time;
            completed++;
        }
        // Current CPU burst completed -> block for IO.
        else if (p.remaining_burst_time <= EPS) {
            p.blocked = true;
            p.io_finish_time = current_time + IO_TIME;
            blocked_list.push_back(index);
        }
    }

    finalize_process_metrics(processes);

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
    int next_arrival_index = 0;
    float current_time = 0.0f;
    vector<int> blocked_list;

    while (completed < total_processes) {
        // Collect ready set (arrived, not blocked, not finished).
        vector<int> ready;
        for (int i = 0; i < total_processes; ++i) {
            bool arrived = processes[i].arrival_time <= current_time + EPS;
            bool unfinished = processes[i].remaining_time > EPS;
            bool is_blocked = processes[i].blocked;
            if (arrived && unfinished && !is_blocked) {
                ready.push_back(i);
            }
        }

        // If no ready process, jump to nearest next event.
        if (ready.empty()) {
            float next_event = numeric_limits<float>::max();

            if (next_arrival_index < total_processes) {
                next_event = min(next_event, processes[next_arrival_index].arrival_time);
            }
            for (int index : blocked_list) {
                next_event = min(next_event, processes[index].io_finish_time);
            }

            current_time = next_event;

            // Apply unblocks at this event time.
            vector<int> still_blocked;
            for (int index : blocked_list) {
                if (processes[index].io_finish_time <= current_time + EPS) {
                    processes[index].blocked = false;
                    processes[index].remaining_burst_time = processes[index].burst_time;
                } else {
                    still_blocked.push_back(index);
                }
            }
            blocked_list = still_blocked;

            // Advance arrival pointer.
            while (next_arrival_index < total_processes &&
                   processes[next_arrival_index].arrival_time <= current_time + EPS) {
                next_arrival_index++;
            }
            continue;
        }

        // Pick shortest remaining current CPU burst.
        int chosen_index = ready[0];
        for (size_t k = 1; k < ready.size(); ++k) {
            int candidate = ready[k];
            if (processes[candidate].remaining_burst_time + EPS < processes[chosen_index].remaining_burst_time) {
                chosen_index = candidate;
            } else if (fabs(processes[candidate].remaining_burst_time - processes[chosen_index].remaining_burst_time) <= EPS) {
                if (processes[candidate].arrival_time + EPS < processes[chosen_index].arrival_time) {
                    chosen_index = candidate;
                } else if (fabs(processes[candidate].arrival_time - processes[chosen_index].arrival_time) <= EPS &&
                           processes[candidate].id < processes[chosen_index].id) {
                    chosen_index = candidate;
                }
            }
        }

        Process& p = processes[chosen_index];
        if (!p.started) {
            p.started = true;
            p.start_time = current_time;
        }

        // Default: run until current burst ends or process fully completes.
        float run_time = min(p.remaining_time, p.remaining_burst_time);

        // Preempt on earlier arrivals with shorter burst.
        for (int i = next_arrival_index; i < total_processes; ++i) {
            float until_arrival = processes[i].arrival_time - current_time;
            if (until_arrival <= EPS || until_arrival + EPS >= run_time) {
                continue;
            }

            float current_remaining_after_arrival = p.remaining_burst_time - until_arrival;
            float arriving_remaining = processes[i].remaining_burst_time;
            if (arriving_remaining + EPS < current_remaining_after_arrival) {
                run_time = until_arrival;
            }
        }

        // Preempt on earlier IO unblocks with shorter burst.
        for (int index : blocked_list) {
            float until_unblock = processes[index].io_finish_time - current_time;
            if (until_unblock <= EPS || until_unblock + EPS >= run_time) {
                continue;
            }

            float current_remaining_after_unblock = p.remaining_burst_time - until_unblock;
            float unblocked_remaining = processes[index].burst_time;
            if (unblocked_remaining + EPS < current_remaining_after_unblock) {
                run_time = until_unblock;
            }
        }

        p.remaining_time -= run_time;
        p.remaining_burst_time -= run_time;
        current_time += run_time;

        // Advance arrival pointer and unblock finished IO.
        while (next_arrival_index < total_processes &&
               processes[next_arrival_index].arrival_time <= current_time + EPS) {
            next_arrival_index++;
        }

        vector<int> still_blocked;
        for (int index : blocked_list) {
            if (processes[index].io_finish_time <= current_time + EPS) {
                processes[index].blocked = false;
                processes[index].remaining_burst_time = processes[index].burst_time;
            } else {
                still_blocked.push_back(index);
            }
        }
        blocked_list = still_blocked;

        if (p.remaining_time <= EPS) {
            p.remaining_time = 0.0f;
            p.finish_time = current_time;
            completed++;
        } else if (p.remaining_burst_time <= EPS) {
            p.blocked = true;
            p.io_finish_time = current_time + IO_TIME;
            blocked_list.push_back(chosen_index);
        }
    }

    // After all complete, compute final times for each process.
    finalize_process_metrics(processes);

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

Results run_mlfq(vector<Process> processes, void* params) {

    MLFQParams* mlfq_params = static_cast<MLFQParams*>(params);
    const vector<QueueConfig>& configs =  mlfq_params->queues;

    int num_queues = static_cast<int>(configs.size());

    reset_runtime_fields(processes);

    int n = static_cast<int>(processes.size());
    int completed = 0;
    float current_time = 0.0f;
    int next_arrival_index = 0;


    vector<queue<int>> queues(num_queues);  // One ready queue per level
    vector<pair<int,int>> blocked_list;     // Pairs of (process index, originating queue) for blocked processes

    while (completed < n) {

        // Add newly arrived processes to TOP queue
        while (next_arrival_index < n &&
               processes[next_arrival_index].arrival_time <= current_time + EPS) {

            queues[0].push(next_arrival_index);
            next_arrival_index++;
        }

        // Unblock IO-completed processes and return them to their original queues
        vector<pair<int,int>> still_blocked;
        for (auto blocked : blocked_list) {
            int index = blocked.first;
            int level = blocked.second;
            if (processes[index].io_finish_time <= current_time + EPS) {

                processes[index].blocked = false;
                processes[index].remaining_burst_time = processes[index].burst_time;
                queues[level].push(index);
            }
            else {
                still_blocked.push_back(blocked);
            }
        }
        blocked_list = still_blocked;

        // Find highest-priority non-empty queue
        int active_queue = -1;

        for (int q = 0; q < num_queues; ++q) {
            if (!queues[q].empty()) {
                active_queue = q;
                break;
            }
        }

        // CPU idle
        if (active_queue == -1) {
            float next_event = numeric_limits<float>::max();

            if (next_arrival_index < n) {
                next_event = min(next_event, processes[next_arrival_index].arrival_time);
            }

            for (const auto& blocked : blocked_list) {
                next_event = min(next_event, processes[blocked.first].io_finish_time);
            }

            current_time = next_event;
            continue;
        }

        QueueConfig config = configs[active_queue];

        int chosen_index = -1;

        // FCFS / RR selection

        if (config.type == SchedulingType::FCFS ||
            config.type == SchedulingType::RR) {

            chosen_index = queues[active_queue].front();
            queues[active_queue].pop();
        }

        // SRTF selection

        else if (config.type == SchedulingType::SRTF) {

            vector<int> temp;

            while (!queues[active_queue].empty()) {
                temp.push_back(queues[active_queue].front());
                queues[active_queue].pop();
            }

            chosen_index = temp[0];

            for (size_t i = 1; i < temp.size(); ++i) {

                int candidate = temp[i];

                if (processes[candidate].remaining_burst_time + EPS < processes[chosen_index].remaining_burst_time) {

                    chosen_index = candidate;
                }
            }

            // Rebuild queue except chosen process.
            for (size_t i = 0; i < temp.size(); ++i) {
                if (temp[i] != chosen_index) {
                    queues[active_queue].push(temp[i]);
                }
            }
        }

        Process& p = processes[chosen_index];

        // First execution.
        if (!p.started) {
            p.started = true;
            p.start_time = current_time;
        }

        // Execute
        float run_time = 0.0f;
        bool involuntary_yield = false;

        if (config.type == SchedulingType::FCFS) {
            run_time = min(p.remaining_time, p.remaining_burst_time);
        }

        else if (config.type == SchedulingType::RR) {

            run_time =
                min({
                    static_cast<float>(config.quantum),
                    p.remaining_time,
                    p.remaining_burst_time
                });

            // Quantum expired.
            if (fabs(run_time - config.quantum) <= EPS &&
                p.remaining_time - run_time > EPS &&
                p.remaining_burst_time - run_time > EPS) {

                involuntary_yield = true;
            }
        }

        else if (config.type == SchedulingType::SRTF) {

            // Defaulut: run until process finishes / CPU burst finishes
            run_time = min(p.remaining_time, p.remaining_burst_time);

            // Check all future arrival events
            for (int i = next_arrival_index; i < n; ++i) {

                float arrival_time = processes[i].arrival_time;
                float until_arrival = arrival_time - current_time;

                // Ignore past events.
                if (until_arrival <= EPS) {
                    continue;
                }

                // Arrival happens after current execution ends.
                if (until_arrival + EPS >= run_time) {
                    continue;
                }

                bool should_preempt = false;

                // New arrivals always enter queue 0

                // Higher-priority queue appeared
                if (active_queue > 0) {

                    run_time = until_arrival;
                    involuntary_yield = true;
                    break;
                }

                // Same queue -> SRTF comparison
                else {

                    float current_remaining_after_event = p.remaining_burst_time - until_arrival;
                    float arriving_remaining = processes[i].remaining_burst_time;

                    if (arriving_remaining + EPS < current_remaining_after_event) {
                        should_preempt = true;
                    }
                }

                // If this arrival triggers preemption, shorten execution to earliest such event
                if (should_preempt) {

                    run_time = until_arrival;
                    involuntary_yield = true;
                }
            }

            // Check IO UNBLOCK events
            for (const auto& blocked : blocked_list) {

                int blocked_index = blocked.first;
                int blocked_queue = blocked.second;

                float unblock_time = processes[blocked_index].io_finish_time;
                float until_unblock = unblock_time - current_time;

                // Ignore past/unreachable events.
                if (until_unblock <= EPS) {
                    continue;
                }

                // Event occurs before current execution ends.
                if (until_unblock + EPS < run_time) {

                    bool should_preempt = false;

                    // Higher-priority queue becomes ready.
                    if (blocked_queue < active_queue) {
                        should_preempt = true;
                    }

                    // Same queue -> compare remaining times.
                    else if (blocked_queue == active_queue) {

                        float current_remaining_after_event = p.remaining_burst_time - until_unblock;
                        float unblocked_remaining = processes[blocked_index].burst_time;

                        if (unblocked_remaining + EPS < current_remaining_after_event) {
                            should_preempt = true;
                        }
                    }

                    // If this event should trigger reevaluation, shorten runtime to stop exactly at event
                    if (should_preempt) {

                        run_time = until_unblock;
                        involuntary_yield = true;
                    }
                }
            }
        }


        p.remaining_time -= run_time;
        p.remaining_burst_time -= run_time;
        current_time += run_time;

        // Add arrivals during execution
        while (next_arrival_index < n &&
            processes[next_arrival_index].arrival_time <= current_time + EPS) {

            queues[0].push(next_arrival_index);

            next_arrival_index++;
        }

        // Process finished
        if (p.remaining_time <= EPS) {

            p.remaining_time = 0.0f;

            p.finish_time = current_time;

            completed++;
        }

        // CPU burst finished -> IO
        else if (p.remaining_burst_time <= EPS) {

            p.blocked = true;
            p.io_finish_time = current_time + IO_TIME;
            blocked_list.push_back({chosen_index, active_queue});
        }

        // Forced removal from CPU
        else {

            int destination_queue = active_queue;

            if (involuntary_yield &&
                active_queue < num_queues - 1) {

                destination_queue++;
            }

            queues[destination_queue].push(chosen_index);
        }
    }

    finalize_process_metrics(processes);

    if (g_scheduler_verbose) {

        cout << "\n=== MLFQ Per-Process Metrics ===\n";

        cout << "ID\tArrival\tBurst\tStart\tFinish\tWaiting\tTurnaround\tResponse\n";

        for (size_t i = 0; i < processes.size(); ++i) {

            cout << processes[i].id << '\t'
                 << processes[i].arrival_time << '\t'
                 << processes[i].burst_time << '\t'
                 << processes[i].start_time << '\t'
                 << processes[i].finish_time << '\t'
                 << processes[i].waiting_time << '\t'
                 << processes[i].turnaround_time << "\t\t"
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

    uniform_int_distribution<int> burst_count_dist(2, 10);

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
        p.start_time = -1.0f;
        p.finish_time = 0.0f;
        p.waiting_time = 0.0f;
        p.turnaround_time = 0.0f;
        p.response_time = 0.0f;
        p.started = false;

        int burst_count = burst_count_dist(rng);

        p.burst_time = static_cast<float>(sampled_burst);
        p.total_cpu_time = p.burst_time * burst_count;
        p.remaining_time = p.total_cpu_time;
        p.remaining_burst_time = p.burst_time;

        processes.push_back(p);
    }

        sort(processes.begin(), processes.end(),
         [](const Process& a, const Process& b) {
             if (fabs(a.arrival_time - b.arrival_time) > EPS) {
                 return a.arrival_time < b.arrival_time;
             }
             return a.id < b.id;
         });


    return processes;
}
