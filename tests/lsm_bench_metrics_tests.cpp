#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

#include "lsm/bench_metrics.hpp"

using namespace lsm::compositor;

static bool near(double a, double b) {
    return std::fabs(a - b) < 1e-9;
}

int main() {
    // Parity item 227: `lsm bench`
    // counts only frames that were
    // actually presented. The
    // Windows benchmark discarded
    // the create result and every
    // present result and reported
    // the loop count (120) as
    // `frames`, so a pass that
    // presented nothing claimed
    // success and exited 0 despite
    // item 151.
    std::vector<double> samples;
    // A failed present is not a
    // sample and not a frame.
    assert(!bench_record_sample(samples, false, 10.0));
    assert(samples.empty());
    assert(bench_record_sample(samples, true, 30.0));
    assert(!bench_record_sample(samples, false, 999.0));
    assert(bench_record_sample(samples, true, 10.0));
    assert(bench_record_sample(samples, true, 20.0));
    assert(samples.size() == 3);

    // No presented frame: zero
    // frames and zero figures, the
    // answer bench_exit_code turns
    // into exit 1.
    BenchMetrics none = bench_metrics({});
    assert(none.frames == 0);
    assert(none.avg_us == 0.0);
    assert(none.p50_us == 0.0);
    assert(none.p99_us == 0.0);

    // The figures aggregate the
    // presented samples alone,
    // keeping the previous Windows
    // mean / size/2 p50 / 99% p99
    // indices.
    BenchMetrics m = bench_metrics(samples);
    assert(m.frames == 3);
    assert(near(m.avg_us, 20.0));
    assert(near(m.p50_us, 20.0));
    // p99 index (3*99)/100 = 2, the largest sample
    // (item 268: this pinned 20.0 while assert() was
    // compiled out in Release CI).
    assert(near(m.p99_us, 30.0));

    std::vector<double> hundred;
    for (int i = 1; i <= 100; ++i)
        assert(bench_record_sample(
            hundred, true, static_cast<double>(i)));
    BenchMetrics h = bench_metrics(hundred);
    assert(h.frames == 100);
    assert(near(h.avg_us, 50.5));
    assert(near(h.p50_us, 51.0));
    assert(near(h.p99_us, 100.0));

    // One presented frame among
    // failures still counts once.
    std::vector<double> one;
    for (int i = 0; i < 119; ++i)
        bench_record_sample(one, false, 5.0);
    bench_record_sample(one, true, 42.0);
    BenchMetrics o = bench_metrics(one);
    assert(o.frames == 1);
    assert(near(o.avg_us, 42.0));
    assert(near(o.p50_us, 42.0));
    assert(near(o.p99_us, 42.0));

    // Parity item 234: the Linux
    // benchmark (60 frames) records
    // through the same predicate.
    // An all-failed pass is zero
    // frames and zero figures --
    // bench_exit_code answers 1 --
    // not the 60 frames the loop
    // used to claim; a partial
    // pass counts only the frames
    // that presented.
    std::vector<double> linux_all_fail;
    for (int i = 0; i < 60; ++i)
        bench_record_sample(
            linux_all_fail, false, 5.0);
    BenchMetrics lf =
        bench_metrics(linux_all_fail);
    assert(lf.frames == 0);
    assert(lf.avg_us == 0.0);
    assert(lf.p50_us == 0.0);
    assert(lf.p99_us == 0.0);
    std::vector<double> linux_partial;
    for (int i = 0; i < 60; ++i)
        bench_record_sample(
            linux_partial, i % 2 == 0,
            static_cast<double>(i + 1));
    BenchMetrics lp =
        bench_metrics(linux_partial);
    assert(lp.frames == 30);
    assert(near(lp.avg_us, 30.0));

    std::cout << "lsm_bench_metrics_tests ok\n";
    return 0;
}
