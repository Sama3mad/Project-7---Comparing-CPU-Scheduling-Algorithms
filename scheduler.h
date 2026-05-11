#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <random>
#include <vector>
#include <queue>

// Represents one process in the scheduling simulation.
struct Process {
    int id;                  // Unique process ID
    float arrival_time;      // Time when process arrives in ready queue
    
    float burst_time;           // CONSTANT CPU burst size
    float total_cpu_time;       // Total CPU execution needed
    float remaining_time;       // Remaining total execution
    float remaining_burst_time; // Remaining current burst
    bool blocked;               // I/O state
    float io_finish_time;

    float start_time;        // First time process gets CPU
    float finish_time;       // Time when process fully finishes
    float waiting_time;      // turnaround_time - total_cpu_time
    float turnaround_time;   // finish_time - arrival_time
    float response_time;     // start_time - arrival_time
    bool started;            // True once process gets CPU at least once
};

// Returned by every scheduling algorithm.
struct Results {
    float avg_waiting_time;
    float avg_turnaround_time;
    float avg_response_time;
};


enum class SchedulingType {
    FCFS,
    RR,
    SRTF
};

struct RRParams {
    int quantum;
};

struct QueueConfig {
    SchedulingType type;
    int quantum;
};

struct MLFQParams {
    std::vector<QueueConfig> queues;
};


// Shared function signature for all scheduling algorithms.
Results run_fcfs(std::vector<Process> processes, void* params);
Results run_srtf(std::vector<Process> processes, void* params);
Results run_rr(std::vector<Process> processes, void* params);
Results run_mlfq(std::vector<Process> processes, void* params);
void set_scheduler_verbose(bool enabled);

// Generates processes using exponential distributions for arrival and burst times.
std::vector<Process> generate_processes(int n, double lambda_arrival, double lambda_burst,
                                        std::mt19937& rng);

#endif
