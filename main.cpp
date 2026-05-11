#include "scheduler.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace std;

struct DataPoint {
    int num_processes;
    double fcfs_avg_waiting, fcfs_avg_turnaround, fcfs_avg_response;
    double srtf_avg_waiting, srtf_avg_turnaround, srtf_avg_response;
    double rr_avg_waiting, rr_avg_turnaround, rr_avg_response;
    double mlfq_avg_waiting, mlfq_avg_turnaround, mlfq_avg_response;
};

double compute_median(vector<double> values) {
    sort(values.begin(), values.end());
    return values[values.size() / 2];
}

vector<DataPoint> run_experiments() {
    // Keep console output manageable during large experiment runs.
    set_scheduler_verbose(false);

    // Required process counts (20 points, step of 50).
    const vector<int> process_counts = {
        10, 60, 110, 160, 210, 260, 310, 360, 410, 460,
        510, 560, 610, 660, 710, 760, 810, 860, 910, 960
    };

    const int runs_per_n = 11;             // Odd count so median is exact middle.
    const int base_seed = 12345;           // Base seed; each run uses a different derived seed.
    const double lambda_arrival = 0.5;     // Mean inter-arrival = 1/lambda = 2.0
    const double lambda_burst = 0.3;       // Mean burst = 1/lambda ~= 3.33

    vector<DataPoint> results;
    results.reserve(process_counts.size());

    cout << "\n=== Experiment Configuration ===\n";
    cout << "lambda_arrival = " << lambda_arrival << " (avg inter-arrival ~2.0)\n";
    cout << "lambda_burst   = " << lambda_burst << " (avg burst ~3.33)\n";
    cout << "Runs per n     = " << runs_per_n << " (median smoothing)\n";
    cout << "X-axis spacing = 50 between points (wide-gap smoothing)\n";

    for (size_t idx = 0; idx < process_counts.size(); ++idx) {
        int n = process_counts[idx];

        vector<double> fcfs_waiting_values;
        vector<double> fcfs_turnaround_values;
        vector<double> fcfs_response_values;

        vector<double> srtf_waiting_values;
        vector<double> srtf_turnaround_values;
        vector<double> srtf_response_values;

        vector<double> rr_waiting_values;
        vector<double> rr_turnaround_values;
        vector<double> rr_response_values;

        vector<double> mlfq_waiting_values;
        vector<double> mlfq_turnaround_values;
        vector<double> mlfq_response_values;

        fcfs_waiting_values.reserve(runs_per_n);
        fcfs_turnaround_values.reserve(runs_per_n);
        fcfs_response_values.reserve(runs_per_n);

        srtf_waiting_values.reserve(runs_per_n);
        srtf_turnaround_values.reserve(runs_per_n);
        srtf_response_values.reserve(runs_per_n);
        
        rr_waiting_values.reserve(runs_per_n);
        rr_turnaround_values.reserve(runs_per_n);
        rr_response_values.reserve(runs_per_n);
        
        mlfq_waiting_values.reserve(runs_per_n);
        mlfq_turnaround_values.reserve(runs_per_n);
        mlfq_response_values.reserve(runs_per_n);

        for (int run = 0; run < runs_per_n; ++run) {

            // Different seed for every run so samples are not repeated.
            mt19937 rng(base_seed + static_cast<int>(idx) * 1000 + run);

            // Generate one fresh process set for this run.
            vector<Process> generated = generate_processes(n, lambda_arrival, lambda_burst, rng);

            // Independent deep copies (vector copy duplicates all Process values).
            vector<Process> fcfs_copy = generated;
            vector<Process> srtf_copy = generated;
            vector<Process> rr_copy = generated;
            vector<Process> mlfq_copy = generated;

            RRParams rr_params;
            rr_params.quantum = 6;

            MLFQParams mlfq_params;
            mlfq_params.queues.push_back({SchedulingType::RR, 4});
            mlfq_params.queues.push_back({SchedulingType::RR, 8});
            mlfq_params.queues.push_back({SchedulingType::SRTF, 0});

            Results fcfs_result = run_fcfs(fcfs_copy, nullptr);
            Results srtf_result = run_srtf(srtf_copy, nullptr);
            Results rr_result = run_rr(rr_copy, &rr_params);
            Results mlfq_result = run_mlfq(mlfq_copy, &mlfq_params);

            fcfs_waiting_values.push_back(fcfs_result.avg_waiting_time);
            fcfs_turnaround_values.push_back(fcfs_result.avg_turnaround_time);
            fcfs_response_values.push_back(fcfs_result.avg_response_time);

            srtf_waiting_values.push_back(srtf_result.avg_waiting_time);
            srtf_turnaround_values.push_back(srtf_result.avg_turnaround_time);
            srtf_response_values.push_back(srtf_result.avg_response_time);

            rr_waiting_values.push_back(rr_result.avg_waiting_time);
            rr_turnaround_values.push_back(rr_result.avg_turnaround_time);
            rr_response_values.push_back(rr_result.avg_response_time);

            mlfq_waiting_values.push_back(mlfq_result.avg_waiting_time);
            mlfq_turnaround_values.push_back(mlfq_result.avg_turnaround_time);
            mlfq_response_values.push_back(mlfq_result.avg_response_time);

        }

        DataPoint point;
        point.num_processes = n;
        point.fcfs_avg_waiting = compute_median(fcfs_waiting_values);
        point.fcfs_avg_turnaround = compute_median(fcfs_turnaround_values);
        point.fcfs_avg_response = compute_median(fcfs_response_values);
        point.srtf_avg_waiting = compute_median(srtf_waiting_values);
        point.srtf_avg_turnaround = compute_median(srtf_turnaround_values);
        point.srtf_avg_response = compute_median(srtf_response_values);
        point.rr_avg_waiting = compute_median(rr_waiting_values);
        point.rr_avg_turnaround = compute_median(rr_turnaround_values);
        point.rr_avg_response = compute_median(rr_response_values);
        point.mlfq_avg_waiting = compute_median(mlfq_waiting_values);
        point.mlfq_avg_turnaround = compute_median(mlfq_turnaround_values);
        point.mlfq_avg_response = compute_median(mlfq_response_values);

        results.push_back(point);
    }

    // Re-enable detailed per-process prints for future manual checks.
    set_scheduler_verbose(true);

    return results;
}

void export_results_to_csv(const vector<DataPoint>& results, const string& filename) {
    ofstream file(filename);

    file << "num_processes,fcfs_avg_waiting,fcfs_avg_turnaround,fcfs_avg_response,"
         << "srtf_avg_waiting,srtf_avg_turnaround,srtf_avg_response,"
         << "rr_avg_waiting,rr_avg_turnaround,rr_avg_response,"
         << "mlfq_avg_waiting,mlfq_avg_turnaround,mlfq_avg_response\n";

    for (size_t i = 0; i < results.size(); ++i) {
        file << results[i].num_processes << ","
             << results[i].fcfs_avg_waiting << ","
             << results[i].fcfs_avg_turnaround << ","
             << results[i].fcfs_avg_response << ","
             << results[i].srtf_avg_waiting << ","
             << results[i].srtf_avg_turnaround << ","
             << results[i].srtf_avg_response << ","
             << results[i].rr_avg_waiting << ","
             << results[i].rr_avg_turnaround << ","
             << results[i].rr_avg_response << ","
             << results[i].mlfq_avg_waiting << ","
             << results[i].mlfq_avg_turnaround << ","
             << results[i].mlfq_avg_response << "\n";
    }

    file.close();

    // Also print CSV content to console for quick verification.
    cout << "\n=== CSV Output (" << filename << ") ===\n";
    cout << "num_processes,fcfs_avg_waiting,fcfs_avg_turnaround,fcfs_avg_response,"
         << "srtf_avg_waiting,srtf_avg_turnaround,srtf_avg_response,"
         << "rr_avg_waiting,rr_avg_turnaround,rr_avg_response,"
         << "mlfq_avg_waiting,mlfq_avg_turnaround,mlfq_avg_response\n";

    for (size_t i = 0; i < results.size(); ++i) {
        cout << results[i].num_processes << ","
             << results[i].fcfs_avg_waiting << ","
             << results[i].fcfs_avg_turnaround << ","
             << results[i].fcfs_avg_response << ","
             << results[i].srtf_avg_waiting << ","
             << results[i].srtf_avg_turnaround << ","
             << results[i].srtf_avg_response << ","
             << results[i].rr_avg_waiting << ","
             << results[i].rr_avg_turnaround << ","
             << results[i].rr_avg_response << ","
             << results[i].mlfq_avg_waiting << ","
             << results[i].mlfq_avg_turnaround << ","
             << results[i].mlfq_avg_response << "\n";
             
    }
}

void print_averages(const string& name, const Results& results) {
    cout << "\n--- " << name << " Averages ---\n";
    cout << "Average waiting time   : " << results.avg_waiting_time << '\n';
    cout << "Average turnaround time: " << results.avg_turnaround_time << '\n';
    cout << "Average response time  : " << results.avg_response_time << '\n';
}

int main() {
    auto make_process = [](int id, float arrival, float burst, int burst_count) {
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
    };

    // Hardcoded textbook-style test case.
    // This list is the "original process list" used as input for all algorithms.
    vector<Process> original_processes = {
        make_process(1, 0.0f, 8.0f, 3),
        make_process(2, 1.0f, 4.0f, 3),
        make_process(3, 2.0f, 9.0f, 3),
        make_process(4, 3.0f, 5.0f, 3)
    };

    RRParams rr_params;
    rr_params.quantum = 6;

    MLFQParams mlfq_params;
    mlfq_params.queues.push_back(
        {SchedulingType::RR, 4}
    );
    mlfq_params.queues.push_back(
        {SchedulingType::RR, 8}
    );
    mlfq_params.queues.push_back(
        {SchedulingType::SRTF, 0}
    );

    // Each function receives its own deep copy (pass-by-value already copies vector contents).
    Results fcfs_results = run_fcfs(original_processes, nullptr);
    Results srtf_results = run_srtf(original_processes, nullptr);
    Results rr_results = run_rr(original_processes, &rr_params);
    Results mlfq_results = run_mlfq(original_processes, &mlfq_params);

    print_averages("FCFS", fcfs_results);
    print_averages("SRTF", srtf_results);
    print_averages("RR", rr_results);
    print_averages("MLFQ", mlfq_results);

    // Run the larger randomized experiment after the textbook correctness check.
    vector<DataPoint> results = run_experiments();

    // Export medians to CSV and print CSV rows to the console.
    export_results_to_csv(results, "results.csv");

    return 0;
}
