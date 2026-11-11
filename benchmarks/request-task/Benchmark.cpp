#include "Operations.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
constexpr std::size_t repetitions = 12;
constexpr double sample_seconds = 0.015;
constexpr std::size_t warmup_iterations = 1000;
constexpr std::size_t maximum_iterations = 1'000'000;
constexpr unsigned percentage_scale = 100;
// Volatile observable checksum prevents removal of measured operations.
volatile std::uint64_t checksum = 0;

double elapsed(request_task_benchmark::Operation operation, unsigned depth,
               unsigned error_percent, std::size_t iterations) {
    std::uint64_t sum = 0;
    const auto start = Clock::now();
    for (std::size_t index = 0; index < iterations; ++index) {
        sum += operation(depth, index % percentage_scale < error_percent);
    }
    const auto duration = std::chrono::duration<double>(Clock::now() - start).count();
    checksum = sum;
    return duration;
}
}

int main() {
    using namespace request_task_benchmark;
    const std::array operations{legacy, manual, checked, exceptions, short_circuit, experiment_manual};
    for (unsigned depth : {1u, 4u, 16u}) {
        for (bool fails : {false, true}) {
            const auto expected = legacy(depth, fails);
            for (auto operation : operations) {
                if (operation(depth, fails) != expected) {
                    throw std::logic_error("benchmark implementations disagree");
                }
            }
        }
    }
    std::puts("depth,error_percent,legacy_ns,manual_ns,value_ns,exception_ns,unpack_ns,experiment_manual_ns,manual_vs_legacy,value_vs_manual,exception_vs_value,unpack_vs_manual,unpack_vs_experiment_manual,iterations");
    for (unsigned depth : {1u, 4u, 16u}) {
        for (unsigned error_percent : {0u, 1u, 100u}) {
            std::array<double, operations.size()> calibration{};
            for (std::size_t mode = 0; mode < operations.size(); ++mode) {
                // Warm each implementation, including exception runtime startup.
                calibration[mode] = elapsed(operations[mode], depth, error_percent, warmup_iterations);
            }
            const auto slowest = *std::max_element(calibration.begin(), calibration.end());
            auto iterations = std::clamp(static_cast<std::size_t>(
                sample_seconds / slowest * warmup_iterations), warmup_iterations, maximum_iterations);
            // Whole cycles keep the mixed workload at exactly one percent errors.
            iterations -= iterations % percentage_scale;
            std::array<std::vector<double>, operations.size()> samples;
            for (std::size_t round = 0; round < repetitions; ++round) {
                for (std::size_t offset = 0; offset < operations.size(); ++offset) {
                    const auto mode = (round + offset) % operations.size();
                    samples[mode].push_back(elapsed(operations[mode], depth, error_percent, iterations));
                }
            }
            std::array<double, operations.size()> medians{};
            for (std::size_t mode = 0; mode < operations.size(); ++mode) {
                std::sort(samples[mode].begin(), samples[mode].end());
                medians[mode] = (samples[mode][(repetitions - 1) / 2] + samples[mode][repetitions / 2])
                    * 0.5 * 1e9 / iterations;
            }
            std::printf("%u,%u,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%zu\n", depth, error_percent,
                medians[0], medians[1], medians[2], medians[3], medians[4], medians[5], medians[1] / medians[0],
                medians[2] / medians[1], medians[3] / medians[2], medians[4] / medians[1], medians[4] / medians[5], iterations);
        }
    }
}
