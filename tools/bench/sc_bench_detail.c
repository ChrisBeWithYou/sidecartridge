/* What is in the slowest blocks of the benchmark. See sc_bench.h. */
#include "sc_bench.h"

#include <stdlib.h>
#include <string.h>

#define RUNS 3   /* plain, and as many looked into */
#define TOP  5

/* The TOP longest of n times, longest first. */
static void longest(const double *t, uint32_t n, uint32_t top[TOP])
{
    int have = 0;
    for (uint32_t i = 0; i < n; ++i) {
        int k = have < TOP ? have++ : TOP;
        for (; k > 0 && t[top[k - 1]] < t[i]; --k)
            if (k < TOP)
                top[k] = top[k - 1];
        if (k < TOP)
            top[k] = i;
    }
}

static int by_size(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static void sums(FILE *to, const char *what, const double *t, double *sorted, uint32_t n, double budget)
{
    double sum = 0.0;
    memcpy(sorted, t, n * sizeof *t);
    qsort(sorted, n, sizeof *sorted, by_size);
    for (uint32_t i = 0; i < n; ++i)
        sum += t[i];
    const double p99 = sorted[(size_t)((double)(n - 1) * 0.99)];
    fprintf(to, "  %-8s avg %7.1f us = %5.1f%%, p99 %7.1f us = %5.1f%%, worst %7.1f us = %5.1f%%", what,
            sum / n, 100.0 * sum / n / budget, p99, 100.0 * p99 / budget, sorted[n - 1],
            100.0 * sorted[n - 1] / budget);
}

static void split(FILE *to, const float us[SC_BENCH_PARTS])
{
    fprintf(to, "           ");
    for (int i = 0; i < SC_BENCH_PARTS; ++i)
        fprintf(to, " %s %.1f", sc_bench_part_name(i), (double)us[i]);
    fprintf(to, "\n");
}

/* The middle of the road: of the blocks with a press, or of those without. */
static void mean(FILE *to, const double *t, const sc_bench_block *in, uint32_t n, bool pressed)
{
    float us[SC_BENCH_PARTS] = { 0.0f };
    double all = 0.0, spans = 0.0, starts = 0.0, voices = 0.0;
    uint32_t m = 0;
    for (uint32_t i = 0; i < n; ++i)
        m += (in[i].pressed != 0) == pressed;
    if (m == 0)
        return;
    for (uint32_t i = 0; i < n; ++i) {
        if ((in[i].pressed != 0) != pressed)
            continue;
        for (int part = 0; part < SC_BENCH_PARTS; ++part)
            us[part] += in[i].us[part] / (float)m;
        all += t[i] / m;
        spans += in[i].spans / (double)m;
        starts += in[i].starts / (double)m;
        voices += in[i].voice_spans / (double)m;
    }
    fprintf(to, "  mean of the %u blocks %s a press: %.1f us; %.1f starts, %.1f spans, %.1f voice spans\n", (unsigned)m,
            pressed ? "with" : "without", all, starts, spans, voices);
    split(to, us);
}

bool sc_bench_detail(sc_bench_variant v, uint32_t rate, uint32_t block, double seconds,
                     double (*now_us)(void), double (*own_us)(void), FILE *to)
{
    const sc_config cfg = { rate, block };
    const sc_bench_case k = { v, SC_MAX_CHORDS, SC_MAX_SEATS, 0 };
    const size_t bytes = sc_engine_size(&cfg), cap = (size_t)(seconds * rate / block) + 2;
    void *mem = malloc(bytes);
    float *scratch = malloc(2u * block * sizeof *scratch);
    double *plain = malloc(RUNS * cap * sizeof *plain), *best = malloc(3u * cap * sizeof *best);
    float *own = malloc(RUNS * cap * sizeof *own); /* the processor time of the plain runs */
    sc_bench_block *in = malloc(2u * cap * sizeof *in);
    sc_bench_result r = { 0 };
    uint32_t n = 0, top[TOP] = { 0 };
    bool ok = mem && scratch && plain && best && own && in && seconds * rate >= (double)block * TOP;
    double *seen = best ? best + cap : NULL, *t = best ? best + 2 * cap : NULL; /* of the runs looked into; for work */
    sc_bench_block *now = in ? in + cap : NULL;

    for (int run = 0; ok && run < RUNS; ++run) {
        n = sc_bench_look(&k, rate, block, seconds, mem, bytes, scratch, plain + run * cap, now, false, cap, now_us,
                          own_us, &r);
        for (uint32_t i = 0; i < n; ++i)
            own[run * cap + i] = now[i].own_us;
        ok = n > 0 && sc_bench_look(&k, rate, block, seconds, mem, bytes, scratch, t, now, true, cap, now_us, NULL,
                                    &r) == n;
        for (uint32_t i = 0; ok && i < n; ++i) {
            if (run == 0 || plain[run * cap + i] < best[i])
                best[i] = plain[run * cap + i];
            if (run == 0 || t[i] < seen[i]) {
                seen[i] = t[i];
                in[i] = now[i];
            }
        }
    }
    if (ok) {
        char what[16];
        fprintf(to, "bench: %s, %u blocks of %u frames (%.0f us)\n", r.name, (unsigned)n, (unsigned)block, r.budget_us);
        for (int run = 0; run < RUNS; ++run) {
            const double *const p = plain + run * cap;
            snprintf(what, sizeof what, "run %d", run + 1);
            sums(to, what, p, t, n, r.budget_us);
            longest(p, n, top);
            fprintf(to, own_us ? "; slowest blocks (all, own time)" : "; slowest blocks");
            for (int i = 0; i < TOP; ++i) {
                fprintf(to, " %u (%.0f%%", (unsigned)top[i], 100.0 * p[top[i]] / r.budget_us);
                if (own_us)
                    fprintf(to, ", %.0f%%", 100.0 * (double)own[run * cap + top[i]] / r.budget_us);
                fprintf(to, ")");
            }
            fprintf(to, "\n");
            if (own_us) { /* what is left when the time others had the processor is taken out */
                uint32_t away = 0;
                for (uint32_t i = 0; i < n; ++i) {
                    t[i] = (double)own[run * cap + i];
                    away += p[i] - t[i] > 0.05 * r.budget_us;
                }
                longest(t, n, top);
                fprintf(to, "           kept waiting over 5%% of a block in %u blocks; most time of its own",
                        (unsigned)away);
                for (int i = 0; i < TOP; ++i)
                    fprintf(to, " %u (%.0f%%)", (unsigned)top[i], 100.0 * t[top[i]] / r.budget_us);
                fprintf(to, "\n");
            }
        }
        sums(to, "fastest", best, t, n, r.budget_us);
        fprintf(to, "; every block by its fastest run\n");
        sums(to, "looked", seen, t, n, r.budget_us);
        fprintf(to, "; the same with the clock read in between\n");

        mean(to, best, in, n, false);
        mean(to, best, in, n, true);
        longest(best, n, top);
        for (int i = 0; i < TOP; ++i) {
            const uint32_t b = top[i];
            const sc_bench_block *l = &in[b];
            fprintf(to, "  block %4u: bar %u beat %u tick %u: %.1f us = %.1f%% (runs", (unsigned)b,
                    (unsigned)l->bar + 1, (unsigned)l->beat + 1, (unsigned)l->tick, best[b],
                    100.0 * best[b] / r.budget_us);
            for (int run = 0; run < RUNS; ++run)
                fprintf(to, " %.0f", plain[run * cap + b]);
            fprintf(to, "); %u starts, %u stolen, %u ends, %u spans, %u voice spans%s%s%s\n", (unsigned)l->starts,
                    (unsigned)l->stolen, (unsigned)l->ends, (unsigned)l->spans, (unsigned)l->voice_spans,
                    l->pressed ? ", chord pressed" : "", l->struck ? ", live note struck" : "",
                    l->songs ? ", new song" : "");
            split(to, l->us);
        }
        fflush(to);
    }
    free(mem);
    free(scratch);
    free(plain);
    free(best);
    free(own);
    free(in);
    return ok;
}
