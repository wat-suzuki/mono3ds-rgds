#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../phase_profile.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d\n", __LINE__); return __LINE__; } } while (0)
static void pause_ms(long ms) {
    struct timespec pause = {ms / 1000, (ms % 1000) * 1000000};
    nanosleep(&pause, NULL);
}
static RgMetric *find(RgSnapshot *s, const char *name) {
    for (int m = 0; m < RG_METRICS; ++m)
        if (s->metrics[m].name && !strcmp(s->metrics[m].name, name)) return &s->metrics[m];
    return NULL;
}
static unsigned blocked_thread;
static void *blocked_worker(void *unused) {
    (void)unused;
    unsigned token = RGDS_ProfileBegin("test.blocked");
    blocked_thread = rg_local.id;
    pause_ms(10);
    unsigned child = RGDS_ProfileBegin("test.blocked.child");
    pause_ms(11000);
    RGDS_ProfileEnd(child);
    RGDS_ProfileEnd(token);
    return NULL;
}
static int stress_done;
static void *stress_worker(void *unused) {
    (void)unused;
    for (unsigned i = 0; i < 100000; ++i) {
        unsigned a = RGDS_ProfileBegin("test.stress.outer");
        unsigned b = RGDS_ProfileBegin("test.stress.inner");
        RGDS_ProfileEnd(b); RGDS_ProfileEnd(a);
    }
    __atomic_store_n(&stress_done, 1, __ATOMIC_RELEASE);
    return NULL;
}
int run_profile_tests(void) {
    CHECK(RGDS_ProfileBegin("disabled") == 0);
    CHECK(RGDS_ProfileSamplePeriod() == 0 && RGDS_ProfileDetailPeriod() == 0);
    setenv("AZAHAR_PROFILE", "1", 1);
    rg_profile_start();
    CHECK(rg_running);
    CHECK(RGDS_ProfileSamplePeriod() == 1024 && RGDS_ProfileDetailPeriod() == 32);
    unsigned outer = RGDS_ProfileBegin("test.outer");
    pause_ms(10);
    unsigned inner = RGDS_ProfileBegin("test.inner");
    pause_ms(20);
    RGDS_ProfileEnd(inner);
    pause_ms(10);
    RGDS_ProfileEnd(outer);
    RgSnapshot s;
    CHECK(rg_snapshot(rg_local.thread, &s)); rg_include_active(&s);
    RgMetric *a = find(&s, "test.outer"), *b = find(&s, "test.inner");
    CHECK(a && b && a->count == 1 && b->count == 1);
    CHECK(a->wall >= 35000000 && b->wall >= 18000000);
    CHECK(a->self_wall + b->wall == a->wall);
    CHECK(s.invalid == 0);
    /* A stale token must not close a subsequently reused slot. */
    unsigned next = RGDS_ProfileBegin("test.reused");
    RGDS_ProfileEnd(outer);
    CHECK(RG_LOAD(&rg_local.thread->active[next & 31].token) == next);
    RGDS_ProfileEnd(next);
    /* Frame spans cross multiple calls without disturbing nesting. */
    unsigned frame = RGDS_ProfileBegin("frame.system");
    outer = RGDS_ProfileBegin("test.loop"); RGDS_ProfileEnd(outer);
    outer = RGDS_ProfileBegin("test.loop"); RGDS_ProfileEnd(frame); RGDS_ProfileEnd(outer);
    CHECK(rg_snapshot(rg_local.thread, &s) && s.invalid == 0);
    /* Observations carry estimates and parent labels, without removing a
       sampled duration from the exact parent/child timing tree. */
    unsigned sample_parent = RGDS_ProfileBegin("test.sample_parent");
    RGDS_ProfileObserve("test.read_sample", 5000, 1024);
    RGDS_ProfileObserve("test.read_sample", 7000, 1024);
    RGDS_ProfileEnd(sample_parent);
    CHECK(rg_snapshot(rg_local.thread, &s));
    CHECK(s.samples[0].count == 2 && s.samples[0].wall == 12000);
    CHECK(s.samples[0].estimated_wall == 12288000 && s.samples[0].estimated_calls == 2048);
    CHECK(!strcmp(s.samples[0].parent, "test.sample_parent"));
    a = find(&s, "test.sample_parent"); CHECK(a && a->self_wall == a->wall);
    /* The same detailed phase under two parents remains distinguishable. */
    for (int i = 0; i < 2; ++i) {
        unsigned parent = RGDS_ProfileBegin(i ? "test.parent_b" : "test.parent_a");
        unsigned child = RGDS_ProfileBegin("detail.test.child");
        RGDS_ProfileEnd(child); RGDS_ProfileEnd(parent);
    }
    CHECK(rg_snapshot(rg_local.thread, &s));
    unsigned variants = 0;
    for (unsigned m = 0; m < RG_METRICS; ++m)
        if (s.metrics[m].name && !strcmp(s.metrics[m].name, "detail.test.child")) ++variants;
    CHECK(variants == 2);
    /* The complete batch has more names than the previous 64-slot profiler. */
    static char extra_names[150][32];
    for (unsigned i = 0; i < 150; ++i) {
        snprintf(extra_names[i], sizeof(extra_names[i]), "test.extra.%u", i);
        unsigned token = RGDS_ProfileBegin(extra_names[i]); CHECK(token);
        RGDS_ProfileEnd(token);
    }
    CHECK(!RG_LOAD(&rg_local.thread->dropped));
    /* A separate thread can be snapshotted while continually writing. */
    pthread_t stress;
    CHECK(pthread_create(&stress, NULL, stress_worker, NULL) == 0);
    while (!__atomic_load_n(&stress_done, __ATOMIC_ACQUIRE)) {
        for (unsigned t = 0; t < RG_THREADS; ++t)
            if (__atomic_load_n(&rg_threads[t].state, __ATOMIC_ACQUIRE) == 2)
                if (rg_snapshot(&rg_threads[t], &s)) {
                    rg_include_active(&s);
                    a = find(&s, "test.stress.outer"); b = find(&s, "test.stress.inner");
                    if (a && b) {
                        CHECK(b->count >= a->count && b->count <= a->count + 1);
                        CHECK(a->self_wall + b->wall == a->wall);
                    }
                }
    }
    pthread_join(stress, NULL);
    int found_stress = 0;
    for (unsigned t = 0; t < RG_THREADS; ++t) {
        if (__atomic_load_n(&rg_threads[t].state, __ATOMIC_ACQUIRE) != 2) continue;
        CHECK(rg_snapshot(&rg_threads[t], &s));
        a = find(&s, "test.stress.outer");
        if (a) { CHECK(a->count == 100000 && s.invalid == 0 && s.dropped == 0); found_stress = 1; }
    }
    CHECK(found_stress);
    pthread_t worker;
    CHECK(pthread_create(&worker, NULL, blocked_worker, NULL) == 0);
    pthread_join(worker, NULL);
    rg_profile_stop();
    CHECK(!rg_running);
    CHECK(RGDS_ProfileSamplePeriod() == 0 && RGDS_ProfileDetailPeriod() == 0);
    CHECK(rg_snapshot(&rg_threads[blocked_thread], &s)); rg_include_active(&s);
    a = find(&s, "test.blocked");
    b = find(&rg_previous[blocked_thread], "test.blocked");
    CHECK(a && b && a->count == 1 && a->wall > 10500000000ULL);
    CHECK(b->count == 0 && b->wall > 9000000000ULL); /* two live reports */
    CHECK(b->self_wall >= 8000000 && b->self_wall < 1000000000ULL);
    RgMetric *child = find(&rg_previous[blocked_thread], "test.blocked.child");
    CHECK(child && b->self_wall + child->wall == b->wall);
    CHECK(rg_sub(a->wall, b->wall) < 3000000000ULL);
    CHECK(!s.dropped && !s.invalid && !rg_registration_dropped);
    if (rg_cpu_enabled) CHECK(a->cpu < 1000000000ULL);
    return 0;
}
int main(void) { return run_profile_tests(); }

int run_sample_config_test(void) {
    setenv("AZAHAR_PROFILE", "1", 1);
    rg_profile_start();
    unsigned result = RGDS_ProfileSamplePeriod();
    rg_profile_stop();
    return (int)result;
}
