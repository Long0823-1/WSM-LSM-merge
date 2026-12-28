#pragma once
// Parity item 227: `lsm bench`
// counts only frames that were
// actually presented. Item 151
// made bench exit 1 when no frame
// was presented, and the Linux
// benchmark returns zero frames
// when its window cannot be
// created -- but the Windows
// benchmark discarded both the
// create result and every
// present result and reported
// `frames` as the number of loop
// iterations, so a pass that
// presented nothing still
// claimed 120 frames, printed
// latency figures for presents
// that never happened, and
// exited 0. A sample is recorded
// below only for a present that
// succeeded, and the metrics are
// aggregated from those samples
// alone: no presented frame is
// zero frames and zero figures,
// which the item 151 exit code
// already answers with 1. The
// aggregation keeps the previous
// Windows figures for the frames
// that did present (mean, the
// size/2 p50 and the 99% p99
// index); fps stays with the
// caller, whose denominator
// differs per pass.
// Parity item 234: the Linux
// benchmark now records through
// the same predicate; it used
// to discard every present
// result and count the loop
// iterations, so an all-failed
// Linux pass claimed its full
// frame count and exited 0.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lsm::compositor {

// Record one benchmark sample:
// only a present that succeeded
// is a presented frame. Returns
// whether the sample was kept.
inline bool bench_record_sample(
    std::vector<double>& samples_us,
    bool presented, double elapsed_us) {
    if (!presented) return false;
    samples_us.push_back(elapsed_us);
    return true;
}

struct BenchMetrics {
    uint64_t frames = 0;
    double avg_us = 0.0;
    double p50_us = 0.0;
    double p99_us = 0.0;
};

// Aggregate the presented-frame
// samples. No samples (window
// creation failed, or every
// present failed) is zero frames
// and zero figures, never a
// fabricated frame count.
inline BenchMetrics bench_metrics(
    std::vector<double> samples_us) {
    BenchMetrics m{};
    if (samples_us.empty()) return m;
    std::sort(samples_us.begin(), samples_us.end());
    double sum = 0.0;
    for (double v : samples_us) sum += v;
    m.frames = samples_us.size();
    m.avg_us = sum / static_cast<double>(samples_us.size());
    m.p50_us = samples_us[samples_us.size() / 2];
    m.p99_us = samples_us[(samples_us.size() * 99) / 100];
    return m;
}

}  // namespace lsm::compositor
