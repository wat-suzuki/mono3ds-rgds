// Optional preload probes; this body is copied into the application and Dynarmic.
#ifndef RGDS_PROFILE_SCOPE_IMPLEMENTATION
#define RGDS_PROFILE_SCOPE_IMPLEMENTATION
#include <chrono>
#include <cstdint>
extern "C" unsigned RGDS_ProfileBegin(const char*) __attribute__((weak));
extern "C" void RGDS_ProfileEnd(unsigned) __attribute__((weak));
extern "C" unsigned RGDS_ProfileSamplePeriod() __attribute__((weak));
extern "C" unsigned RGDS_ProfileDetailPeriod() __attribute__((weak));
extern "C" void RGDS_ProfileObserve(const char*, unsigned long long, unsigned) __attribute__((weak));
namespace RGDS {
class Scope {
public:
    explicit Scope(const char* name)
        : token{RGDS_ProfileBegin && RGDS_ProfileEnd ? RGDS_ProfileBegin(name) : 0} {}
    ~Scope() { if (token) RGDS_ProfileEnd(token); }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
private:
    unsigned token;
};
// One instance per probe site/thread. Configuration is immutable during a run.
// Pseudorandom selection avoids always timing the same item of a periodic loop.
class SampleState {
public:
    SampleState(unsigned seed, unsigned period_)
        : period{period_},
          random{0x9e3779b9U ^ (seed * 0x85ebca6bU)} {
        if (!random) random = 1;
    }
    bool Select() {
        if (!period) return false;
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        return (random & (period - 1)) == 0;
    }
    unsigned Period() const { return period; }
private:
    unsigned period;
    std::uint32_t random;
};
inline thread_local bool detail_active = false;
class DetailWindow {
public:
    DetailWindow() : previous{detail_active} {
        static thread_local SampleState state{7919, RGDS_ProfileDetailPeriod ? RGDS_ProfileDetailPeriod() : 0};
        detail_active = state.Select();
        if (detail_active && RGDS_ProfileBegin && RGDS_ProfileEnd)
            token = RGDS_ProfileBegin("detail.core.runloop");
    }
    ~DetailWindow() {
        if (token) RGDS_ProfileEnd(token);
        detail_active = previous;
    }
    DetailWindow(const DetailWindow&) = delete;
    DetailWindow& operator=(const DetailWindow&) = delete;
private:
    bool previous;
    unsigned token = 0;
};
class DetailScope {
public:
    explicit DetailScope(const char* name)
        : token{detail_active && RGDS_ProfileBegin && RGDS_ProfileEnd ? RGDS_ProfileBegin(name) : 0} {}
    ~DetailScope() { if (token) RGDS_ProfileEnd(token); }
    DetailScope(const DetailScope&) = delete;
    DetailScope& operator=(const DetailScope&) = delete;
private:
    unsigned token;
};
class SampleScope {
public:
    SampleScope(const char* name_, SampleState& state)
        : name{name_}, period{state.Select() ? state.Period() : 0} {
        if (period) started = std::chrono::steady_clock::now();
    }
    ~SampleScope() {
        if (!period) return;
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - started).count();
        RGDS_ProfileObserve(name, static_cast<unsigned long long>(elapsed), period);
    }
    SampleScope(const SampleScope&) = delete;
    SampleScope& operator=(const SampleScope&) = delete;
private:
    const char* name;
    unsigned period;
    std::chrono::steady_clock::time_point started{};
};
} // namespace RGDS
#define RGDS_PROFILE_SAMPLE(name) \
    static thread_local RGDS::SampleState rgds_sample_state{__LINE__, \
        RGDS_ProfileSamplePeriod && RGDS_ProfileObserve ? RGDS_ProfileSamplePeriod() : 0}; \
    const RGDS::SampleScope rgds_sample_scope{name, rgds_sample_state}
#endif
