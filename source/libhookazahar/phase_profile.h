/* Per-thread, single-writer profiler. No shared lock in Begin/End.
 * Shared snapshot fields are atomic: a sequence check alone does not make
 * non-atomic concurrent C reads legal. The monitor never changes writer data. */
#include <pthread.h>
#include <stdint.h>
#include <unistd.h>
#if defined(__aarch64__) && defined(__GLIBC__) && __GLIBC_PREREQ(2, 34)
__asm__(".symver pthread_create,pthread_create@GLIBC_2.17");
__asm__(".symver pthread_join,pthread_join@GLIBC_2.17");
__asm__(".symver pthread_getcpuclockid,pthread_getcpuclockid@GLIBC_2.17");
#endif
#define RG_LOAD(p) __atomic_load_n((p), __ATOMIC_RELAXED)
#define RG_STORE(p, v) __atomic_store_n((p), (v), __ATOMIC_RELAXED)
#define RG_ADD(p, v) RG_STORE((p), RG_LOAD(p) + (v))
enum { RG_METRICS = 256, RG_SAMPLES = 32, RG_ACTIVE = 32, RG_THREADS = 16, RG_CACHE = 256 };
_Static_assert(__atomic_always_lock_free(8, 0), "Profiler requires lock-free 64-bit atomics");
typedef struct {
    const char *name;
    const char *parent;
    uint64_t count, wall, cpu, self_wall, self_cpu, completed_wall, slow33, slow100;
    uint64_t maximum[2], epoch[2];
} RgMetric;
typedef struct {
    unsigned token, metric;
    int parent, span;
    uint64_t start, cpu_start, child_wall, child_cpu;
} RgActive;
typedef struct {
    const char *name;
    const char *parent;
    uint64_t count, wall, estimated_wall, estimated_calls;
    unsigned period;
} RgSample;
typedef struct {
    unsigned state, sequence, used_metrics;
    clockid_t clock;
    uint64_t registered_at; /* immutable after state is published */
    uint64_t dropped, invalid;
    RgMetric metrics[RG_METRICS];
    RgActive active[RG_ACTIVE];
    RgSample samples[RG_SAMPLES];
} RgThread;
typedef struct {
    RgMetric metrics[RG_METRICS];
    RgActive active[RG_ACTIVE];
    RgSample samples[RG_SAMPLES];
    uint64_t now, cpu_now, dropped, invalid;
} RgSnapshot;
static RgThread rg_threads[RG_THREADS];
static RgSnapshot rg_previous[RG_THREADS]; /* only accessed by monitor */
static __thread struct {
    RgThread *thread;
    unsigned id, generation, metric_count;
    int top, registration_failed;
    const char *names[RG_METRICS], *parents[RG_METRICS], *cache_names[RG_CACHE], *cache_parents[RG_CACHE];
    unsigned cache_metric[RG_CACHE];
} rg_local;
static pthread_mutex_t rg_lock = PTHREAD_MUTEX_INITIALIZER; /* monitor shutdown only */
static pthread_cond_t rg_wake = PTHREAD_COND_INITIALIZER;
static pthread_t rg_monitor;
static int rg_enabled, rg_running, rg_stop, rg_cpu_enabled;
static unsigned rg_epoch, rg_registration_dropped;
static unsigned rg_sample_period = 1024;
static unsigned rg_detail_period = 32;
static uint64_t rg_now(clockid_t clock) {
    struct timespec t;
    return clock_gettime(clock, &t) ? 0 : (uint64_t)t.tv_sec * 1000000000ULL + t.tv_nsec;
}
static RgThread *rg_get_thread(void) {
    if (rg_local.thread) return rg_local.thread;
    if (rg_local.registration_failed) return NULL;
    for (unsigned i = 0; i < RG_THREADS; ++i) {
        unsigned empty = 0;
        if (!__atomic_compare_exchange_n(&rg_threads[i].state, &empty, 1, 0,
                                        __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) continue;
        RgThread *t = &rg_threads[i];
        t->registered_at = rg_now(CLOCK_MONOTONIC);
        t->clock = (clockid_t)-1;
        if (rg_cpu_enabled && pthread_getcpuclockid(pthread_self(), &t->clock))
            t->clock = (clockid_t)-1;
        rg_local.thread = t;
        rg_local.id = i;
        rg_local.top = -1;
        __atomic_store_n(&t->state, 2, __ATOMIC_RELEASE);
        return t;
    }
    __atomic_fetch_add(&rg_registration_dropped, 1, __ATOMIC_RELAXED);
    rg_local.registration_failed = 1;
    return NULL;
}
/* Sequence operations are local to one writer; release/acquire fences make
 * the all-atomic snapshot consistent without forcing that writer to wait. */
static void rg_write_begin(RgThread *t) {
    RG_ADD(&t->sequence, 1);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}
static void rg_write_end(RgThread *t) {
    __atomic_store_n(&t->sequence, RG_LOAD(&t->sequence) + 1, __ATOMIC_RELEASE);
}
/* Called once per C++ sample site/thread; the unselected hot path stays in TLS
 * in the caller and makes no hook or clock calls. Zero disables observation. */
unsigned RGDS_ProfileSamplePeriod(void) {
    return __atomic_load_n(&rg_enabled, __ATOMIC_RELAXED) ? rg_sample_period : 0;
}
unsigned RGDS_ProfileDetailPeriod(void) {
    return __atomic_load_n(&rg_enabled, __ATOMIC_RELAXED) ? rg_detail_period : 0;
}
void RGDS_ProfileObserve(const char *name, unsigned long long elapsed_ns, unsigned period) {
    if (!__atomic_load_n(&rg_enabled, __ATOMIC_RELAXED) || !name || !period) return;
    RgThread *t = rg_get_thread();
    if (!t) return;
    const char *parent = rg_local.top >= 0 ?
        RG_LOAD(&t->metrics[RG_LOAD(&t->active[rg_local.top].metric)].name) : "none";
    unsigned i;
    for (i = 0; i < RG_SAMPLES; ++i) {
        const char *known = RG_LOAD(&t->samples[i].name);
        if (!known || ((known == name || !strcmp(known, name)) &&
                       RG_LOAD(&t->samples[i].parent) == parent)) break;
    }
    if (i == RG_SAMPLES) { RG_ADD(&t->dropped, 1); return; }
    rg_write_begin(t);
    RgSample *s = &t->samples[i];
    RG_STORE(&s->name, name); RG_STORE(&s->parent, parent); RG_STORE(&s->period, period);
    RG_ADD(&s->count, 1); RG_ADD(&s->wall, elapsed_ns);
    RG_ADD(&s->estimated_wall, (uint64_t)elapsed_ns * period);
    RG_ADD(&s->estimated_calls, period);
    rg_write_end(t);
}
unsigned RGDS_ProfileBegin(const char *name) {
    if (!__atomic_load_n(&rg_enabled, __ATOMIC_RELAXED) || !name) return 0;
    RgThread *t = rg_get_thread();
    if (!t) return 0;
    const char *parent = !strncmp(name, "detail.", 7) && rg_local.top >= 0 ?
        RG_LOAD(&t->metrics[RG_LOAD(&t->active[rg_local.top].metric)].name) : "aggregate";
    unsigned hash = (((uintptr_t)name >> 3) ^ ((uintptr_t)parent >> 4)) & (RG_CACHE - 1), m;
    if (rg_local.cache_names[hash] == name && rg_local.cache_parents[hash] == parent)
        m = rg_local.cache_metric[hash];
    else {
        for (m = 0; m < rg_local.metric_count; ++m)
            if ((rg_local.names[m] == name || !strcmp(rg_local.names[m], name)) &&
                (rg_local.parents[m] == parent || !strcmp(rg_local.parents[m], parent))) break;
        if (m == RG_METRICS) { RG_ADD(&t->dropped, 1); return 0; }
        if (m == rg_local.metric_count) {
            rg_local.names[m] = name; rg_local.parents[m] = parent; ++rg_local.metric_count;
        }
        rg_local.cache_names[hash] = name;
        rg_local.cache_parents[hash] = parent;
        rg_local.cache_metric[hash] = m;
    }
    unsigned s;
    for (s = 0; s < RG_ACTIVE && RG_LOAD(&t->active[s].token); ++s) {}
    if (s == RG_ACTIVE) { RG_ADD(&t->dropped, 1); return 0; }
    rg_write_begin(t);
    RG_STORE(&t->metrics[m].name, rg_local.names[m]);
    RG_STORE(&t->metrics[m].parent, rg_local.parents[m]);
    RG_STORE(&t->used_metrics, rg_local.metric_count);
    RgActive *a = &t->active[s];
    unsigned gen = (++rg_local.generation & 0x7fffffU);
    if (!gen) gen = (++rg_local.generation & 0x7fffffU);
    unsigned token = (gen << 9) | (rg_local.id << 5) | s;
    /* frame.system crosses RunLoop scopes and is an observational span,
       not a child to subtract from the call stack. */
    int span = !strcmp(rg_local.names[m], "frame.system");
    RG_STORE(&a->metric, m);
    RG_STORE(&a->parent, span ? -1 : rg_local.top);
    RG_STORE(&a->span, span);
    RG_STORE(&a->child_wall, 0); RG_STORE(&a->child_cpu, 0);
    RG_STORE(&a->start, rg_now(CLOCK_MONOTONIC));
    RG_STORE(&a->cpu_start, rg_cpu_enabled ? rg_now(CLOCK_THREAD_CPUTIME_ID) : 0);
    RG_STORE(&a->token, token);
    if (!span) rg_local.top = (int)s;
    rg_write_end(t);
    return token;
}
static uint64_t rg_sub(uint64_t a, uint64_t b) { return a >= b ? a - b : 0; }
void RGDS_ProfileEnd(unsigned token) {
    if (!token) return;
    RgThread *t = rg_local.thread;
    if (!t || ((token >> 5) & 15) != rg_local.id) return;
    unsigned s = token & 31;
    RgActive *a = &t->active[s];
    if (RG_LOAD(&a->token) != token) return; /* stale tokens cannot close a reused slot */
    rg_write_begin(t);
    uint64_t wall = rg_sub(rg_now(CLOCK_MONOTONIC), RG_LOAD(&a->start));
    uint64_t cpu = rg_cpu_enabled ? rg_sub(rg_now(CLOCK_THREAD_CPUTIME_ID), RG_LOAD(&a->cpu_start)) : 0;
    if (cpu > wall) cpu = wall;
    RgMetric *m = &t->metrics[RG_LOAD(&a->metric)];
    RG_ADD(&m->count, 1); RG_ADD(&m->wall, wall); RG_ADD(&m->cpu, cpu);
    RG_ADD(&m->completed_wall, wall);
    RG_ADD(&m->slow33, wall > 33000000); RG_ADD(&m->slow100, wall > 100000000);
    unsigned epoch = __atomic_load_n(&rg_epoch, __ATOMIC_RELAXED), bank = epoch & 1;
    if (RG_LOAD(&m->epoch[bank]) != (uint64_t)epoch + 1) {
        RG_STORE(&m->epoch[bank], (uint64_t)epoch + 1); RG_STORE(&m->maximum[bank], 0);
    }
    if (wall > RG_LOAD(&m->maximum[bank])) RG_STORE(&m->maximum[bank], wall);
    if (!RG_LOAD(&a->span)) {
        int parent = RG_LOAD(&a->parent);
        RG_ADD(&m->self_wall, rg_sub(wall, RG_LOAD(&a->child_wall)));
        RG_ADD(&m->self_cpu, rg_sub(cpu, RG_LOAD(&a->child_cpu)));
        if (rg_local.top != (int)s) {
            RG_ADD(&t->invalid, 1);
            for (unsigned c = 0; c < RG_ACTIVE; ++c)
                if (RG_LOAD(&t->active[c].token) && RG_LOAD(&t->active[c].parent) == (int)s)
                    RG_STORE(&t->active[c].parent, parent);
        } else rg_local.top = parent;
        if (parent >= 0) {
            RG_ADD(&t->active[parent].child_wall, wall);
            RG_ADD(&t->active[parent].child_cpu, cpu);
        }
    }
    RG_STORE(&a->token, 0);
    rg_write_end(t);
}
#define RG_COPY(dst, src, field) (dst)->field = RG_LOAD(&(src)->field)
static int rg_snapshot(RgThread *t, RgSnapshot *out) {
    memset(out, 0, sizeof(*out));
    for (unsigned attempt = 0; attempt < 1000; ++attempt) {
        unsigned seq = __atomic_load_n(&t->sequence, __ATOMIC_ACQUIRE);
        if (seq & 1) continue;
        unsigned used = RG_LOAD(&t->used_metrics);
        for (unsigned m = 0; m < used; ++m) {
            RgMetric *d = &out->metrics[m], *s = &t->metrics[m];
            RG_COPY(d,s,name); RG_COPY(d,s,parent); RG_COPY(d,s,count); RG_COPY(d,s,wall); RG_COPY(d,s,cpu);
            RG_COPY(d,s,self_wall); RG_COPY(d,s,self_cpu); RG_COPY(d,s,completed_wall);
            RG_COPY(d,s,slow33); RG_COPY(d,s,slow100);
            for (unsigned b = 0; b < 2; ++b) {
                d->maximum[b] = RG_LOAD(&s->maximum[b]); d->epoch[b] = RG_LOAD(&s->epoch[b]);
            }
        }
        for (unsigned i = 0; i < RG_ACTIVE; ++i) {
            RgActive *d = &out->active[i], *s = &t->active[i];
            RG_COPY(d,s,token); RG_COPY(d,s,metric); RG_COPY(d,s,parent); RG_COPY(d,s,span);
            RG_COPY(d,s,start); RG_COPY(d,s,cpu_start); RG_COPY(d,s,child_wall); RG_COPY(d,s,child_cpu);
        }
        for (unsigned i = 0; i < RG_SAMPLES; ++i) {
            RgSample *d = &out->samples[i], *s = &t->samples[i];
            RG_COPY(d,s,name); RG_COPY(d,s,parent); RG_COPY(d,s,count); RG_COPY(d,s,wall);
            RG_COPY(d,s,estimated_wall); RG_COPY(d,s,estimated_calls); RG_COPY(d,s,period);
        }
        out->dropped = RG_LOAD(&t->dropped); out->invalid = RG_LOAD(&t->invalid);
        out->now = rg_now(CLOCK_MONOTONIC);
        out->cpu_now = rg_cpu_enabled && t->clock != (clockid_t)-1 ? rg_now(t->clock) : 0;
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (seq == __atomic_load_n(&t->sequence, __ATOMIC_RELAXED)) return 1;
    }
    return 0; /* report the skip instead of blocking either writer or monitor */
}
/* Include the running part of unfinished scopes. Subtract only direct children;
 * their inclusive duration already contains their descendants. */
static void rg_include_active(RgSnapshot *s) {
    for (unsigned i = 0; i < RG_ACTIVE; ++i) {
        RgActive *a = &s->active[i];
        if (!a->token) continue;
        uint64_t wall = rg_sub(s->now, a->start);
        uint64_t cpu = s->cpu_now ? rg_sub(s->cpu_now, a->cpu_start) : 0;
        if (cpu > wall) cpu = wall;
        RgMetric *m = &s->metrics[a->metric];
        m->wall += wall; m->cpu += cpu;
        if (a->span) continue;
        uint64_t child_wall = a->child_wall, child_cpu = a->child_cpu;
        for (unsigned c = 0; c < RG_ACTIVE; ++c) {
            RgActive *child = &s->active[c];
            if (!child->token || child->span || child->parent != (int)i) continue;
            child_wall += rg_sub(s->now, child->start);
            child_cpu += s->cpu_now ? rg_sub(s->cpu_now, child->cpu_start) : 0;
        }
        m->self_wall += rg_sub(wall, child_wall); m->self_cpu += rg_sub(cpu, child_cpu);
    }
}
static void rg_report(unsigned interval, unsigned epoch, uint64_t now, uint64_t previous) {
    fprintf(stderr, "RG DS phases: interval=%u monotonic_s=%.3f window_s=%.3f inclusive=1 tls=1 cpu_clock=%d registration_dropped=%u\n",
            interval, now / 1e9, (now - previous) / 1e9, rg_cpu_enabled,
            __atomic_load_n(&rg_registration_dropped, __ATOMIC_RELAXED));
    for (unsigned t = 0; t < RG_THREADS; ++t) {
        if (__atomic_load_n(&rg_threads[t].state, __ATOMIC_ACQUIRE) != 2) continue;
        RgSnapshot current;
        if (!rg_snapshot(&rg_threads[t], &current)) {
            fprintf(stderr, "RG DS phases: interval=%u thread=%u snapshot_skipped=1\n", interval, t);
            continue;
        }
        RgSnapshot *old = &rg_previous[t];
        double window = (current.now - (old->now ? old->now : rg_threads[t].registered_at)) / 1e9;
        for (unsigned i = 0; i < RG_ACTIVE; ++i) if (current.active[i].token)
            fprintf(stderr, "RG DS active: interval=%u thread=%u phase=%.80s age_ms=%.3f\n",
                    interval, t, current.metrics[current.active[i].metric].name,
                    rg_sub(current.now, current.active[i].start) / 1e6);
        rg_include_active(&current);
        for (unsigned i = 0; i < RG_SAMPLES; ++i) {
            RgSample *s = &current.samples[i], *p = &old->samples[i];
            if (!s->name || s->count == p->count) continue;
            fprintf(stderr, "RG DS sample: interval=%u thread=%u thread_window_s=%.6f phase=%.80s parent=%.80s sample_period=%u samples=%llu sampled_wall_ms=%.6f estimated_wall_ms=%.6f estimated_calls=%llu\n",
                    interval, t, window, s->name, s->parent, s->period,
                    (unsigned long long)(s->count - p->count), (s->wall - p->wall) / 1e6,
                    (s->estimated_wall - p->estimated_wall) / 1e6,
                    (unsigned long long)(s->estimated_calls - p->estimated_calls));
        }
        for (unsigned i = 0; i < RG_METRICS; ++i) {
            RgMetric *m = &current.metrics[i], *p = &old->metrics[i];
            if (!m->name) continue;
            uint64_t count = m->count - p->count, wall = rg_sub(m->wall, p->wall);
            if (!count && !wall) continue;
            uint64_t cpu = rg_sub(m->cpu, p->cpu); if (cpu > wall) cpu = wall;
            unsigned b = epoch & 1;
            double maximum = m->epoch[b] == (uint64_t)epoch + 1 ? m->maximum[b] / 1e6 : 0;
            int exclusive = !current.invalid && strcmp(m->name, "frame.system");
            int has_active = 0;
            for (unsigned a = 0; a < RG_ACTIVE; ++a) has_active |= current.active[a].token != 0;
            int cpu_ok = rg_cpu_enabled && (current.cpu_now || !has_active);
            unsigned sampling = !strncmp(m->name, "detail.", 7) ? rg_detail_period : 1;
            fprintf(stderr, "RG DS phase: interval=%u thread=%u thread_window_s=%.6f phase=%.80s parent=%.80s completed=%llu wall_ms=%.3f cpu_ms=%.3f offcpu_ms=%.3f self_wall_ms=%.3f self_cpu_ms=%.3f completed_avg_ms=%.3f completed_max_ms=%.3f over33=%llu over100=%llu dropped=%llu invalid_nesting=%llu sampling_period=%u estimated_wall_ms=%.3f estimated_self_wall_ms=%.3f\n",
                    interval, t, window, m->name, m->parent, (unsigned long long)count, wall / 1e6,
                    cpu_ok ? cpu / 1e6 : -1.0, cpu_ok ? (wall - cpu) / 1e6 : -1.0,
                    exclusive ? rg_sub(m->self_wall, p->self_wall) / 1e6 : -1.0,
                    exclusive && cpu_ok ? rg_sub(m->self_cpu, p->self_cpu) / 1e6 : -1.0,
                    count ? (m->completed_wall - p->completed_wall) / 1e6 / count : 0,
                    maximum, (unsigned long long)(m->slow33 - p->slow33),
                    (unsigned long long)(m->slow100 - p->slow100),
                    (unsigned long long)current.dropped, (unsigned long long)current.invalid,
                    sampling, wall / 1e6 * sampling,
                    exclusive ? rg_sub(m->self_wall, p->self_wall) / 1e6 * sampling : -1.0);
        }
        *old = current;
    }
}
static void *rg_watch(void *unused) {
    (void)unused;
    uint64_t previous = rg_now(CLOCK_MONOTONIC);
    unsigned interval = 0;
    pthread_mutex_lock(&rg_lock);
    while (!rg_stop) {
        struct timespec deadline;
        clock_gettime(CLOCK_REALTIME, &deadline); deadline.tv_sec += 5;
        int rc = 0;
        while (!rg_stop && rc == 0) rc = pthread_cond_timedwait(&rg_wake, &rg_lock, &deadline);
        if (rg_stop) break;
        pthread_mutex_unlock(&rg_lock);
        uint64_t now = rg_now(CLOCK_MONOTONIC);
        unsigned epoch = __atomic_fetch_add(&rg_epoch, 1, __ATOMIC_RELAXED);
        rg_report(++interval, epoch, now, previous); previous = now;
        pthread_mutex_lock(&rg_lock);
    }
    pthread_mutex_unlock(&rg_lock);
    return NULL;
}
static void rg_profile_start(void) {
    const char *value = getenv("AZAHAR_PROFILE");
    if (!value || strcmp(value, "1") || rg_running) return;
    const char *cpu = getenv("AZAHAR_PROFILE_CPU");
    rg_cpu_enabled = cpu && !strcmp(cpu, "1");
    const char *options[] = {"AZAHAR_PROFILE_MEM_SAMPLE", "AZAHAR_PROFILE_DETAIL_SAMPLE"};
    unsigned *periods[] = {&rg_sample_period, &rg_detail_period};
    for (unsigned option = 0; option < 2; ++option) {
        const char *sample = getenv(options[option]);
        if (!sample) continue;
        const char *end = sample;
        unsigned value = 0;
        while (*end >= '0' && *end <= '9') {
            value = value * 10 + (unsigned)(*end++ - '0');
            if (value > 65536) break;
        }
        if (end != sample && !*end && value <= 65536 && (!value || !(value & (value - 1))))
            *periods[option] = value;
        else fprintf(stderr, "RG DS phases: invalid %s; using %u\n", options[option], *periods[option]);
    }
    fprintf(stderr, "RG DS phases: profiler=tls-breakdown-v2 metric_slots=%u memory_sample_period=%u detail_sample_period=%u cpu_clock=%d\n",
            RG_METRICS, rg_sample_period, rg_detail_period, rg_cpu_enabled);
    __atomic_store_n(&rg_enabled, 1, __ATOMIC_RELAXED);
    if (pthread_create(&rg_monitor, NULL, rg_watch, NULL)) {
        __atomic_store_n(&rg_enabled, 0, __ATOMIC_RELAXED);
        fprintf(stderr, "RG DS phases: monitor creation failed\n");
    } else rg_running = 1;
}
__attribute__((destructor)) static void rg_profile_stop(void) {
    if (!rg_running) return;
    __atomic_store_n(&rg_enabled, 0, __ATOMIC_RELAXED);
    pthread_mutex_lock(&rg_lock); rg_stop = 1;
    pthread_cond_signal(&rg_wake); pthread_mutex_unlock(&rg_lock);
    pthread_join(rg_monitor, NULL); rg_running = 0;
}
