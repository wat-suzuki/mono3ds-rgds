#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <SDL.h>
#include <SDL_syswm.h>

#include "phase_profile.h"

enum { SCREEN_TOP, SCREEN_BOTTOM, SCREEN_COUNT };

static struct {
	SDL_Window *window;
	Uint32 window_id;
	unsigned swaps;
} screens[SCREEN_COUNT];

static int (*real_init)(Uint32);
static SDL_Window *(*real_create_window)(const char *, int, int, int, int, Uint32);
static void (*real_destroy_window)(SDL_Window *);
static void (*real_swap_window)(SDL_Window *);
static int (*real_poll_event)(SDL_Event *);
static SDL_AudioDeviceID (*real_open_audio)(const char *, int, const SDL_AudioSpec *, SDL_AudioSpec *, int);
static void (*real_close_audio)(SDL_AudioDeviceID);
static struct OutputAudio {
	SDL_AudioDeviceID device;
	SDL_AudioCallback callback;
	void *userdata;
	struct OutputAudio *next;
} *output_audio;
/* Shared by the video/input thread and SDL's audio callback threads. */
static SDL_atomic_t output_percent;
static int output_volume_ready;
static struct {
	int held; /* bit 0: plus, bit 1: minus */
	Uint32 repeat_at;
} volume_keys;

static void change_volume(int delta) {
	int percent = SDL_AtomicGet(&output_percent) + delta;
	if (percent < 0) percent = 0;
	if (percent > 100) percent = 100;
	SDL_AtomicSet(&output_percent, percent);
	SDL_Log("mono3DS RGDS audio volume=%d%%", percent);
}

static void repeat_volume_keys(void) {
	if (!output_volume_ready || !volume_keys.held) return;
	Uint32 now = SDL_GetTicks();
	if ((Sint32)(now - volume_keys.repeat_at) < 0) return;
	if (volume_keys.held == 1) change_volume(5);
	else if (volume_keys.held == 2) change_volume(-5);
	volume_keys.repeat_at = now + 100;
}

static void change_brightness(int direction) {
	static const char *const panels[] = {
		"/sys/class/backlight/backlight",
		"/sys/class/backlight/backlight1",
	};
	for (size_t i = 0; i < SDL_arraysize(panels); ++i) {
		char path[PATH_MAX];
		int maximum, current;
		snprintf(path, sizeof(path), "%s/max_brightness", panels[i]);
		FILE *file = fopen(path, "r");
		if (!file) continue;
		const int has_maximum = fscanf(file, "%d", &maximum) == 1 && maximum > 0;
		fclose(file);
		if (!has_maximum) continue;

		snprintf(path, sizeof(path), "%s/brightness", panels[i]);
		file = fopen(path, "r");
		if (!file) continue;
		const int has_current = fscanf(file, "%d", &current) == 1;
		fclose(file);
		if (!has_current) continue;

		const int step = maximum / 10 + (maximum % 10 != 0);
		const int next = (int)SDL_clamp((Sint64)current + direction * step, 1, maximum);
		if (next == current) continue;

		char value[32];
		const int length = snprintf(value, sizeof(value), "%d\n", next);
		const int fd = open(path, O_WRONLY | O_CLOEXEC);
		if (fd < 0 || write(fd, value, length) != length) {
			SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "RG DS: could not set %s", path);
		} else {
			SDL_Log("RG DS brightness %s=%d/%d", panels[i], next, maximum);
		}
		if (fd >= 0) close(fd);
	}
}

enum { RGDS_L1 = 4, RGDS_R1 = 5, RGDS_MENU = 8 };
static struct {
	SDL_JoystickID device;
	int menu_held;
	unsigned shoulders;
} brightness_keys;

static void handle_brightness_key(const SDL_Event *event) {
	if ((event->type == SDL_JOYDEVICEREMOVED && event->jdevice.which == brightness_keys.device) ||
	    (event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_FOCUS_LOST)) {
		brightness_keys.menu_held = 0;
		brightness_keys.shoulders = 0;
	}
	if (event->type != SDL_JOYBUTTONDOWN && event->type != SDL_JOYBUTTONUP) return;

	const int down = event->type == SDL_JOYBUTTONDOWN;
	const int button = event->jbutton.button;
	if (button == RGDS_MENU && down && !brightness_keys.menu_held) {
		brightness_keys.device = event->jbutton.which;
		brightness_keys.menu_held = 1;
	}
	if (!brightness_keys.menu_held || event->jbutton.which != brightness_keys.device) return;
	if (button == RGDS_MENU && !down) {
		brightness_keys.menu_held = 0;
		brightness_keys.shoulders = 0;
	} else if (button == RGDS_L1 || button == RGDS_R1) {
		const unsigned mask = 1u << button;
		if (!down) {
			brightness_keys.shoulders &= ~mask;
		} else if (!(brightness_keys.shoulders & mask)) {
			brightness_keys.shoulders |= mask;
			change_brightness(button == RGDS_R1 ? 1 : -1);
		}
	}
}

#include "rgds_menu.h"
#include "rgds_screenshot.h"

static int power_held, power_quit_sent;
static Uint32 power_started;
static void handle_power_key(const SDL_Event *event) {
    if ((event->type != SDL_KEYDOWN && event->type != SDL_KEYUP) ||
        (event->key.keysym.scancode != SDL_SCANCODE_POWER && event->key.keysym.sym != SDLK_POWER)) return;
    if (event->type == SDL_KEYDOWN && !power_held) {
        power_held = 1; power_started = SDL_GetTicks();
        SDL_Log("mono3DS power: pressed; hold 2 seconds to shut down");
    } else if (event->type == SDL_KEYUP) {
        power_held = 0;
        SDL_Log("mono3DS power: released");
    }
}
static int power_quit(SDL_Event *event) {
    if (!event || !power_held || power_quit_sent ||
        (Uint32)(SDL_GetTicks() - power_started) < 2000) return 0;
    /* Let Azahar unwind, save caches and exit before loop.sh powers off. */
    if (unlink("/tmp/exec_loop") != 0 && access("/tmp/exec_loop", F_OK) == 0) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "mono3DS power: cannot stop launcher loop");
        return 0;
    }
    memset(event, 0, sizeof(*event)); event->type = SDL_QUIT;
    power_quit_sent = 1;
    SDL_Log("mono3DS power: shutdown requested; delivering SDL_QUIT");
    return 1;
}

static void handle_volume_key(const SDL_Event *event) {
	handle_power_key(event);
	int key = 0, down = 0;
	/* RG DS exposes its physical volume keys as joystick buttons. */
	if (event->type == SDL_JOYBUTTONDOWN || event->type == SDL_JOYBUTTONUP) {
		if (event->jbutton.button == 16) key = 1;
		else if (event->jbutton.button == 15) key = 2;
		down = event->type == SDL_JOYBUTTONDOWN;
	} else if (event->type == SDL_KEYDOWN || event->type == SDL_KEYUP) {
		if (event->key.keysym.sym == SDLK_VOLUMEUP) key = 1;
		else if (event->key.keysym.sym == SDLK_VOLUMEDOWN) key = 2;
		down = event->type == SDL_KEYDOWN;
	} else if ((event->type == SDL_WINDOWEVENT &&
	            event->window.event == SDL_WINDOWEVENT_FOCUS_LOST) ||
	           event->type == SDL_JOYDEVICEREMOVED) {
		volume_keys.held = 0;
	}
	if (!key) return;
	if (down) {
		if (!(volume_keys.held & key)) {
			if (output_volume_ready) change_volume(key == 1 ? 5 : -5);
			volume_keys.held |= key;
			volume_keys.repeat_at = SDL_GetTicks() + 400;
		}
	} else volume_keys.held &= ~key;
}
static int use_vulkan;
static int skip_swaps;
static struct {
	Uint64 frequency;
	Uint64 started;
	Uint64 swap_ticks[SCREEN_COUNT];
	unsigned requests[SCREEN_COUNT];
} swap_profile;

/* SDL_PollEvent runs on the SDL video thread. Only defer a new pump after the
 * previous pump has been drained. Queued touch/button releases must drain together. */
static struct {
	Uint64 frequency, interval, next_pump, start, poll_ticks, last_call, longest_gap;
	unsigned calls, pumps, events;
	int detail;
	double process_start, thread_start;
	char gpu_dir[PATH_MAX];
	char dmc_dir[PATH_MAX];
} input_profile;

static void init_vulkan_poll(void) {
	const char *ms = getenv("AZAHAR_INPUT_POLL_MS");
	const char *detail = getenv("AZAHAR_PERF_DETAIL");
	memset(&input_profile, 0, sizeof(input_profile));
	input_profile.detail = detail && !strcmp(detail, "1");
	unsigned interval_ms = 0;
	if (ms && !strcmp(ms, "2")) interval_ms = 2;
	else if (ms && !strcmp(ms, "4")) interval_ms = 4;
	else if (ms && strcmp(ms, "0")) SDL_LogWarn(SDL_LOG_CATEGORY_INPUT,
		"Ignoring invalid AZAHAR_INPUT_POLL_MS=%s (expected 0, 2 or 4)", ms);
	if (!interval_ms && !input_profile.detail && !rg_enabled) return;
	input_profile.frequency = SDL_GetPerformanceFrequency();
	input_profile.interval = input_profile.frequency * interval_ms / 1000;
	if (input_profile.detail) {
		glob_t paths = {0};
		if (glob("/sys/class/devfreq/*gpu*", 0, NULL, &paths) == 0)
			SDL_strlcpy(input_profile.gpu_dir, paths.gl_pathv[0], sizeof(input_profile.gpu_dir));
		globfree(&paths);
		memset(&paths, 0, sizeof(paths));
		if (glob("/sys/class/devfreq/*dmc*", 0, NULL, &paths) == 0)
			SDL_strlcpy(input_profile.dmc_dir, paths.gl_pathv[0], sizeof(input_profile.dmc_dir));
		globfree(&paths);
	}
	SDL_Log("RG DS Vulkan tuning: empty_poll_ms=%u detail=%d gpu_devfreq=%s", interval_ms,
		input_profile.detail, input_profile.gpu_dir[0] ? input_profile.gpu_dir : "?");
}

__attribute__((constructor))
static void init_hook(void) {
	setvbuf(stdout, NULL, _IONBF, 0);
	setvbuf(stderr, NULL, _IONBF, 0);

	real_init = dlsym(RTLD_NEXT, "SDL_Init");
	real_quit = dlsym(RTLD_NEXT, "SDL_Quit");
	real_create_window = dlsym(RTLD_NEXT, "SDL_CreateWindow");
	real_destroy_window = dlsym(RTLD_NEXT, "SDL_DestroyWindow");
	real_swap_window = dlsym(RTLD_NEXT, "SDL_GL_SwapWindow");
	real_poll_event = dlsym(RTLD_NEXT, "SDL_PollEvent");
	real_joystick_get_button = dlsym(RTLD_NEXT, "SDL_JoystickGetButton");
	real_open_audio = dlsym(RTLD_NEXT, "SDL_OpenAudioDevice");
	real_close_audio = dlsym(RTLD_NEXT, "SDL_CloseAudioDevice");
	const char *graphics_api = getenv("AZAHAR_GRAPHICS_API");
	use_vulkan = graphics_api && !strcmp(graphics_api, "vulkan");
	const char *no_present = getenv("AZAHAR_NO_PRESENT");
	skip_swaps = no_present && !strcmp(no_present, "1");
	rg_profile_start();
}

static void output_callback(void *userdata, Uint8 *stream, int length) {
	const struct OutputAudio *audio = userdata;
	memset(stream, 0, length);
	unsigned phase = RGDS_ProfileBegin("audio.callback");
	audio->callback(audio->userdata, stream, length);
	const int percent = SDL_AtomicGet(&output_percent);
	Sint16 *samples = (Sint16 *)stream;
	for (int i = 0; i < length / (int)sizeof(*samples); ++i)
		samples[i] = (Sint16)((Sint32)samples[i] * percent / 100);
	RGDS_ProfileEnd(phase);
}

SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int capture,
		const SDL_AudioSpec *desired, SDL_AudioSpec *obtained, int changes) {
	if (!real_open_audio || !real_close_audio) {
		SDL_SetError("RG DS could not resolve the SDL2 audio entry points");
		return 0;
	}
	const char *raw = getenv("AZAHAR_AUDIO_VOLUME");
	if (capture || !desired) return real_open_audio(device, capture, desired, obtained, changes);
	char *end;
	if (!raw) raw = "100";
	const long percent = SDL_strtol(raw, &end, 10);
	if (end == raw || *end || percent < 0 || percent > 100) {
		SDL_SetError("AZAHAR_AUDIO_VOLUME must be an integer from 0 to 100");
		SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "%s", SDL_GetError());
		return 0;
	}
	if (!desired->callback || desired->format != AUDIO_S16SYS) {
		SDL_SetError("RG DS volume requires SDL callback audio with native signed 16-bit samples");
		return 0;
	}
	if (!output_volume_ready) {
		SDL_AtomicSet(&output_percent, (int)percent);
		output_volume_ready = 1;
		SDL_Log("mono3DS RGDS audio volume=%ld%% (buttons enabled, step=5%%)", percent);
	}
	struct OutputAudio *audio = calloc(1, sizeof(*audio));
	if (!audio) {
		SDL_OutOfMemory();
		return 0;
	}
	audio->callback = desired->callback;
	audio->userdata = desired->userdata;
	SDL_AudioSpec request = *desired;
	request.callback = output_callback;
	request.userdata = audio;
	/* The callback must receive the requested sample representation. */
	audio->device = real_open_audio(device, capture, &request, obtained,
		changes & ~SDL_AUDIO_ALLOW_FORMAT_CHANGE);
	if (!audio->device) {
		free(audio);
		return 0;
	}
	audio->next = output_audio;
	output_audio = audio;
	return audio->device;
}

void SDL_CloseAudioDevice(SDL_AudioDeviceID device) {
	if (!real_close_audio) return;
	real_close_audio(device);
	/* SDL has joined this device's callback thread before its state is released. */
	struct OutputAudio **link = &output_audio;
	while (*link && (*link)->device != device) link = &(*link)->next;
	if (*link) {
		struct OutputAudio *audio = *link;
		*link = audio->next;
		free(audio);
	}
}

int SDL_Init(Uint32 flags) {
	if (!real_init || !real_create_window || !real_destroy_window || !real_swap_window || !real_poll_event)
		return SDL_SetError("RG DS hook could not resolve the SDL2 entry points");
	if (flags & SDL_INIT_VIDEO) {
		/* Azahar handles native finger events directly. */
		SDL_SetHintWithPriority(SDL_HINT_TOUCH_MOUSE_EVENTS, "0", SDL_HINT_OVERRIDE);
		SDL_version runtime;
		SDL_GetVersion(&runtime);
		SDL_LogSetPriority(SDL_LOG_CATEGORY_VIDEO, SDL_LOG_PRIORITY_INFO);
		SDL_Log("RG DS SDL %u.%u.%u: video initialization starting",
			runtime.major, runtime.minor, runtime.patch);
	}
	int result = real_init(flags);
	if (result == 0 && (flags & SDL_INIT_VIDEO)) {
		SDL_Log("RG DS video driver=%s displays=%d", SDL_GetCurrentVideoDriver(),
			SDL_GetNumVideoDisplays());
		if (use_vulkan) {
			init_vulkan_poll();
			if (skip_swaps) SDL_Log("RG DS: AZAHAR_NO_PRESENT only controls GLES swaps");
			return result;
		}
		if (skip_swaps) SDL_Log("RG DS diagnostic: KMSDRM swaps disabled");
		const char *perf = getenv("AZAHAR_PERF");
		if (perf && !strcmp(perf, "1")) {
			memset(&swap_profile, 0, sizeof(swap_profile));
			swap_profile.frequency = SDL_GetPerformanceFrequency();
			SDL_Log("RG DS swap perf: enabled (swaps=%s)", skip_swaps ? "skipped" : "on");
		}
	}
	return result;
}

static int check_drm_master(SDL_Window *window, int screen) {
#if defined(SDL_VIDEO_DRIVER_KMSDRM)
	SDL_SysWMinfo info = {.version = {2, 0, 15}};
	if (!SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_KMSDRM ||
	    info.info.kmsdrm.drm_fd < 0)
		return SDL_SetError("RG DS screen %d: SDL did not expose a KMSDRM fd", screen);

	/* Query SDL's existing fd. Opening a second primary-node fd can acquire master. */
	void *libdrm = dlopen("libdrm.so.2", RTLD_LAZY | RTLD_LOCAL);
	int (*is_master)(int) = libdrm ? dlsym(libdrm, "drmIsMaster") : NULL;
	int master = is_master ? is_master(info.info.kmsdrm.drm_fd) : -1;
	if (libdrm) dlclose(libdrm);
	SDL_Log("RG DS screen %d: /dev/dri/card%d fd=%d master=%s", screen,
		info.info.kmsdrm.dev_index, info.info.kmsdrm.drm_fd,
		master > 0 ? "yes" : master == 0 ? "no" : "unknown");
	if (master == 0)
		return SDL_SetError("RG DS screen %d: SDL DRM fd has no DRM Master; check the active display owner", screen);
	return 0;
#else
	(void)window;
	SDL_LogWarn(SDL_LOG_CATEGORY_VIDEO, "RG DS screen %d: SDL headers lack KMSDRM window info", screen);
	return 0;
#endif
}

SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags) {
	int screen;
	if (title && !strcmp(title, "Azahar - Top")) screen = SCREEN_TOP;
	else if (title && !strcmp(title, "Azahar - Bottom")) screen = SCREEN_BOTTOM;
	else return real_create_window(title, x, y, w, h, flags);

	const Uint32 expected_flag = use_vulkan ? SDL_WINDOW_VULKAN : SDL_WINDOW_OPENGL;
	if ((flags & (SDL_WINDOW_OPENGL | SDL_WINDOW_VULKAN)) != expected_flag) {
		SDL_SetError("RG DS screen %d: AZAHAR_GRAPHICS_API=%s requires %s; check the Azahar build",
			screen, use_vulkan ? "vulkan" : "gles",
			use_vulkan ? "SDL_WINDOW_VULKAN" : "SDL_WINDOW_OPENGL");
		return NULL;
	}

	const char *driver = SDL_GetCurrentVideoDriver();
	if (!driver || SDL_strcasecmp(driver, "kmsdrm")) {
		SDL_SetError("RG DS requires KMSDRM (active driver: %s)", driver ? driver : "none");
		return NULL;
	}
	SDL_Rect bounds;
	if (SDL_GetDisplayBounds(screen, &bounds) != 0) return NULL;
	SDL_Log("RG DS screen %d: creating '%s' at %d,%d %dx%d (%s)", screen, title,
		bounds.x, bounds.y, bounds.w, bounds.h, use_vulkan ? "Vulkan" : "GLES");
	SDL_Window *window = real_create_window(title, bounds.x, bounds.y, bounds.w, bounds.h, flags);
	if (!window) return NULL;

	const int display = SDL_GetWindowDisplayIndex(window);
	if (display != screen) {
		real_destroy_window(window);
		SDL_SetError("RG DS screen %d: SDL selected display %d", screen, display);
		return NULL;
	}
	/* Vulkan WSI owns the display fd because SDL skips its GBM/EGL initialization. */
	if (!use_vulkan && check_drm_master(window, screen) != 0) {
		char error[256];
		SDL_strlcpy(error, SDL_GetError(), sizeof(error));
		real_destroy_window(window);
		SDL_SetError("%s", error);
		return NULL;
	}
	screens[screen].window = window;
	screens[screen].window_id = SDL_GetWindowID(window);
	screens[screen].swaps = 0;
	return window;
}

void SDL_DestroyWindow(SDL_Window *window) {
	for (int screen = 0; screen < SCREEN_COUNT; ++screen) {
		if (window == screens[screen].window) {
			screens[screen].window = NULL;
			screens[screen].window_id = 0;
		}
	}
	real_destroy_window(window);
}

static void apply_swap_interval(int screen) {
	const char *value = getenv("AZAHAR_SWAP_INTERVAL");
	if (!value || !*value) return;
	int interval;
	if (!strcmp(value, "0")) interval = 0;
	else if (!strcmp(value, "1")) interval = 1;
	else if (!strcmp(value, "-1")) interval = -1;
	else {
		SDL_LogWarn(SDL_LOG_CATEGORY_VIDEO, "Ignoring invalid AZAHAR_SWAP_INTERVAL=%s", value);
		return;
	}
	if (SDL_GL_SetSwapInterval(interval) != 0) {
		SDL_LogWarn(SDL_LOG_CATEGORY_VIDEO, "RG DS screen %d: setting swap interval failed: %s",
			screen, SDL_GetError());
	}
}

static void read_sys_value(char value[32], const char *path) {
	FILE *file = fopen(path, "r");
	if (!file) return;
	if (fgets(value, 32, file)) value[strcspn(value, "\r\n")] = '\0';
	else strcpy(value, "?");
	fclose(file);
}

static double cpu_seconds(clockid_t id) {
	struct timespec now;
	return clock_gettime(id, &now) == 0 ? now.tv_sec + now.tv_nsec * 1e-9 : -1.0;
}

static void report_input(Uint64 now) {
	double process = cpu_seconds(CLOCK_PROCESS_CPUTIME_ID);
	double thread = cpu_seconds(CLOCK_THREAD_CPUTIME_ID);
	double ticks_per_ms = input_profile.frequency / 1000.0;
	double elapsed = (double)(now - input_profile.start) / input_profile.frequency;
	char cpu[32] = "?", gpu[32] = "?", load[32] = "?", temp[32] = "?", zone[32] = "?", dmc[32] = "?";
	read_sys_value(cpu, "/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq");
	read_sys_value(zone, "/sys/class/thermal/thermal_zone0/type");
	read_sys_value(temp, "/sys/class/thermal/thermal_zone0/temp");
	if (input_profile.gpu_dir[0]) {
		char path[PATH_MAX + 16];
		snprintf(path, sizeof(path), "%s/cur_freq", input_profile.gpu_dir);
		read_sys_value(gpu, path);
		snprintf(path, sizeof(path), "%s/load", input_profile.gpu_dir);
		read_sys_value(load, path);
	}
	if (input_profile.dmc_dir[0]) {
		char path[PATH_MAX + 16];
		snprintf(path, sizeof(path), "%s/cur_freq", input_profile.dmc_dir);
		read_sys_value(dmc, path);
	}
	SDL_Log("RG DS detail: window_s=%.2f poll_calls=%u real_polls=%u events=%u poll_total_ms=%.2f "
		"max_poll_gap_ms=%.1f process_cpu_pct=%.1f poll_thread_cpu_pct=%.1f "
		"cpu0_khz=%s gpu_hz=%s dmc_hz=%s gpu_load_raw=%s zone0=%s temp_mC=%s", elapsed,
		input_profile.calls, input_profile.pumps, input_profile.events,
		input_profile.poll_ticks / ticks_per_ms, input_profile.longest_gap / ticks_per_ms,
		process < 0 || input_profile.process_start < 0 ? -1 : 100 * (process - input_profile.process_start) / elapsed,
		thread < 0 || input_profile.thread_start < 0 ? -1 : 100 * (thread - input_profile.thread_start) / elapsed,
		cpu, gpu, dmc, load, zone, temp);
	input_profile.start = now;
	input_profile.process_start = process;
	input_profile.thread_start = thread;
	input_profile.calls = input_profile.pumps = input_profile.events = 0;
	input_profile.poll_ticks = input_profile.longest_gap = 0;
}

static void handle_input_event(SDL_Event *event) {
	handle_volume_key(event);
	handle_brightness_key(event);
	if (menu_event(event)) {
		event->type = SDL_USEREVENT;
		return;
	}
	if ((event->type == SDL_FINGERDOWN || event->type == SDL_FINGERMOTION ||
	     event->type == SDL_FINGERUP) && screens[SCREEN_BOTTOM].window_id &&
	    event->tfinger.touchId != SDL_MOUSE_TOUCHID) {
		/* KMSDRM/evdev can emit windowless touches. The RG DS digitizer is on the bottom panel. */
		event->tfinger.windowID = screens[SCREEN_BOTTOM].window_id;
	}
}

int SDL_PollEvent(SDL_Event *event) {
	if (power_quit(event)) return 1;
	repeat_volume_keys();
	if (!input_profile.frequency || !event) {
		int result = real_poll_event(event);
		if (result > 0 && event) handle_input_event(event);
		return result;
	}
	const Uint64 now = SDL_GetPerformanceCounter();
	if (input_profile.detail) {
		if (!input_profile.start) {
			input_profile.start = now;
			input_profile.process_start = cpu_seconds(CLOCK_PROCESS_CPUTIME_ID);
			input_profile.thread_start = cpu_seconds(CLOCK_THREAD_CPUTIME_ID);
		} else {
			const Uint64 gap = now - input_profile.last_call;
			if (gap > input_profile.longest_gap) input_profile.longest_gap = gap;
			if (now - input_profile.start >= input_profile.frequency * 5) report_input(now);
		}
		input_profile.last_call = now;
		++input_profile.calls;
	}
	if (now < input_profile.next_pump) return 0;
	const Uint64 begin = input_profile.detail ? SDL_GetPerformanceCounter() : 0;
	unsigned phase = RGDS_ProfileBegin("input.sdl_poll");
	const int result = real_poll_event(event);
	RGDS_ProfileEnd(phase);
	if (result > 0) handle_input_event(event);
	if (input_profile.detail) {
		input_profile.poll_ticks += SDL_GetPerformanceCounter() - begin;
		++input_profile.pumps;
		if (result > 0) ++input_profile.events;
	}
	if (!result) input_profile.next_pump = now + input_profile.interval;
	return result;
}

static void record_swap(int screen, Uint64 begin, Uint64 end) {
	if (!swap_profile.started) swap_profile.started = begin;
	++swap_profile.requests[screen];
	if (!skip_swaps) swap_profile.swap_ticks[screen] += end - begin;

	const double elapsed = (double)(end - swap_profile.started) / swap_profile.frequency;
	if (screen != SCREEN_BOTTOM || elapsed < 5.0) return;

	double average_ms[SCREEN_COUNT] = {0};
	for (int i = 0; i < SCREEN_COUNT; ++i) {
		if (swap_profile.requests[i]) {
			average_ms[i] = 1000.0 * swap_profile.swap_ticks[i] / swap_profile.frequency /
				swap_profile.requests[i];
		}
	}
	char cpu_khz[32] = "?";
	char cpu_max_khz[32] = "?";
	read_sys_value(cpu_khz, "/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq");
	read_sys_value(cpu_max_khz, "/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq");
	SDL_Log("RG DS swap perf: swaps=%s top_requests_hz=%.1f bottom_requests_hz=%.1f "
		"top_swap_ms=%.2f bottom_swap_ms=%.2f cpu0=%s/%s kHz",
		skip_swaps ? "skipped" : "on", swap_profile.requests[SCREEN_TOP] / elapsed,
		swap_profile.requests[SCREEN_BOTTOM] / elapsed, average_ms[SCREEN_TOP],
		average_ms[SCREEN_BOTTOM], cpu_khz, cpu_max_khz);
	swap_profile.started = end;
	memset(swap_profile.swap_ticks, 0, sizeof(swap_profile.swap_ticks));
	memset(swap_profile.requests, 0, sizeof(swap_profile.requests));
}

void SDL_GL_SwapWindow(SDL_Window *window) {
	int screen = SCREEN_TOP;
	while (screen < SCREEN_COUNT && screens[screen].window != window) ++screen;
	if (screen == SCREEN_COUNT || !window) {
		real_swap_window(window);
		return;
	}
	if (SDL_GL_GetCurrentWindow() != window || !SDL_GL_GetCurrentContext()) {
		SDL_SetError("RG DS screen %d: swap called without its current GL context", screen);
		SDL_LogError(SDL_LOG_CATEGORY_VIDEO, "%s", SDL_GetError());
		return;
	}
	const int trace_swap = screens[screen].swaps < 2;
	if (!skip_swaps && screens[screen].swaps == 0) apply_swap_interval(screen);
	if (trace_swap) {
		++screens[screen].swaps;
		SDL_Log("RG DS screen %d: swap %u %s", screen, screens[screen].swaps,
			skip_swaps ? "skipped" : "starting");
	}
	const Uint64 started = swap_profile.frequency ? SDL_GetPerformanceCounter() : 0;
	if (!skip_swaps) {
		SDL_ClearError();
		unsigned phase = RGDS_ProfileBegin(screen == SCREEN_BOTTOM ? "gles.bottom.swap" : "gles.top.swap");
		real_swap_window(window);
		RGDS_ProfileEnd(phase);
	}
	if (swap_profile.frequency) record_swap(screen, started, SDL_GetPerformanceCounter());
	if (trace_swap && !skip_swaps) {
		const char *error = SDL_GetError();
		SDL_Log("RG DS screen %d: swap %u returned%s%s", screen, screens[screen].swaps,
			*error ? ": " : "", error);
	}
}
