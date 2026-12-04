/* Build with SDL2 headers/libraries and -ldl -pthread; no device needed.
 * The SDL mocks exercise the actual hook, including callback sample scaling. */
#include "../sdl_hook.c"

static Uint32 test_ticks;
static SDL_AudioSpec test_request;
static SDL_Event test_event;
static int test_pending, test_closed;

Uint32 SDL_GetTicks(void) { return test_ticks; }
Uint64 SDL_GetPerformanceCounter(void) { return (Uint64)test_ticks * 1000; }
Uint64 SDL_GetPerformanceFrequency(void) { return 1000000; }
int SDL_AtomicGet(SDL_atomic_t *value) { return __atomic_load_n(&value->value, __ATOMIC_SEQ_CST); }
int SDL_AtomicSet(SDL_atomic_t *value, int next) {
    return __atomic_exchange_n(&value->value, next, __ATOMIC_SEQ_CST);
}
void SDL_Log(const char *format, ...) { (void)format; }
void SDL_LogError(int category, const char *format, ...) { (void)category; (void)format; }
int SDL_SetError(const char *format, ...) { (void)format; return -1; }
const char *SDL_GetError(void) { return "test error"; }
long SDL_strtol(const char *text, char **end, int base) { return strtol(text, end, base); }

static SDL_AudioDeviceID mock_open(const char *name, int capture,
        const SDL_AudioSpec *desired, SDL_AudioSpec *obtained, int changes) {
    (void)name; (void)capture; (void)obtained; (void)changes;
    test_request = *desired;
    return 1;
}
static void mock_close(SDL_AudioDeviceID device) { (void)device; test_closed++; }
static int mock_poll(SDL_Event *event) {
    if (!test_pending) return 0;
    if (event) { *event = test_event; test_pending = 0; }
    return 1;
}
static void samples(void *userdata, Uint8 *stream, int length) {
    (void)userdata; (void)length;
    Sint16 *out = (Sint16 *)stream;
    out[0] = 20000; out[1] = -20000;
}
static void button(int number, int down) {
    SDL_Event result;
    memset(&test_event, 0, sizeof(test_event));
    test_event.type = down ? SDL_JOYBUTTONDOWN : SDL_JOYBUTTONUP;
    test_event.jbutton.button = (Uint8)number;
    test_pending = 1;
    SDL_PollEvent(&result);
}

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)
int run_audio_controls_tests(void) {
    real_open_audio = mock_open;
    real_close_audio = mock_close;
    real_poll_event = mock_poll;
    output_volume_ready = 0;
    rg_enabled = 0;
    memset(&input_profile, 0, sizeof(input_profile));
    memset(&volume_keys, 0, sizeof(volume_keys));
    setenv("AZAHAR_AUDIO_VOLUME", "10", 1);
    SDL_AudioSpec spec = {0};
    spec.format = AUDIO_S16SYS;
    spec.callback = samples;
    CHECK(SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0) == 1);
    CHECK(test_request.callback == output_callback);
    Sint16 out[2];
    test_request.callback(test_request.userdata, (Uint8 *)out, sizeof(out));
    CHECK(out[0] == 2000 && out[1] == -2000);
    button(16, 1);
    CHECK(SDL_AtomicGet(&output_percent) == 15);
    button(16, 1); /* duplicate down must not add another step */
    CHECK(SDL_AtomicGet(&output_percent) == 15);
    test_ticks = 399;
    SDL_Event event;
    SDL_PollEvent(&event);
    CHECK(SDL_AtomicGet(&output_percent) == 15);
    test_ticks = 400;
    SDL_PollEvent(&event);
    CHECK(SDL_AtomicGet(&output_percent) == 20);
    button(16, 0);
    test_ticks = 800;
    SDL_PollEvent(&event);
    CHECK(SDL_AtomicGet(&output_percent) == 20);
    test_request.callback(test_request.userdata, (Uint8 *)out, sizeof(out));
    CHECK(out[0] == 4000 && out[1] == -4000);
    button(15, 1); button(15, 0);
    CHECK(SDL_AtomicGet(&output_percent) == 15);
    change_volume(-1000);
    test_request.callback(test_request.userdata, (Uint8 *)out, sizeof(out));
    CHECK(out[0] == 0 && out[1] == 0);
    change_volume(1000);
    CHECK(SDL_AtomicGet(&output_percent) == 100);
    button(16, 1); button(16, 0);
    CHECK(SDL_AtomicGet(&output_percent) == 100);
    test_request.callback(test_request.userdata, (Uint8 *)out, sizeof(out));
    CHECK(out[0] == 20000 && out[1] == -20000);
    /* Poll throttling must still handle buttons and held-key repetition. */
    input_profile.frequency = 1000000;
    input_profile.interval = 4000;
    button(15, 1);
    CHECK(SDL_AtomicGet(&output_percent) == 95);
    test_ticks += 400;
    SDL_PollEvent(&event);
    CHECK(SDL_AtomicGet(&output_percent) == 90);
    test_ticks += 4; /* A new pump follows the throttled empty poll. */
    button(15, 0);
    memset(&event, 0, sizeof(event));
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_VOLUMEDOWN;
    handle_volume_key(&event);
    CHECK(SDL_AtomicGet(&output_percent) == 85);
    event.type = SDL_WINDOWEVENT;
    event.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    handle_volume_key(&event);
    test_ticks += 1000;
    repeat_volume_keys();
    CHECK(SDL_AtomicGet(&output_percent) == 85);
    SDL_CloseAudioDevice(1);
    CHECK(output_audio == NULL && test_closed == 1);
    output_volume_ready = 0;
    unsetenv("AZAHAR_AUDIO_VOLUME");
    CHECK(SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0) == 1);
    CHECK(test_request.callback == output_callback);
    CHECK(SDL_AtomicGet(&output_percent) == 100);
    SDL_CloseAudioDevice(1);
    setenv("AZAHAR_AUDIO_VOLUME", "101", 1);
    CHECK(SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0) == 0);
    unsetenv("AZAHAR_AUDIO_VOLUME");
    return 0;
}

int main(void) { return run_audio_controls_tests(); }
