#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef unsigned char Uint8;
typedef unsigned int Uint32;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct { int x, y, w, h; } SDL_Rect;
typedef union { void *alignment; Uint8 padding[56]; Uint32 type; } SDL_Event;

enum {
	SDL_INIT_VIDEO = 0x00000020,
	SDL_INIT_JOYSTICK = 0x00000200,
	SDL_INIT_GAMECONTROLLER = 0x00002000,
	SDL_INIT_EVENTS = 0x00004000,
	SDL_WINDOW_OPENGL = 0x00000002,
	SDL_WINDOW_SHOWN = 0x00000004,
	SDL_RENDERER_ACCELERATED = 0x00000002,
	SDL_KEYDOWN = 0x00000300,
	SDL_JOYBUTTONDOWN = 0x00000603,
	SDL_CONTROLLERBUTTONDOWN = 0x00000651,
	SDL_QUIT = 0x00000100,
};

typedef int (*SDL_Init_fn)(Uint32);
typedef void (*SDL_Quit_fn)(void);
typedef SDL_Window *(*SDL_CreateWindow_fn)(const char *, int, int, int, int, Uint32);
typedef SDL_Renderer *(*SDL_CreateRenderer_fn)(SDL_Window *, int, Uint32);
typedef int (*SDL_SetRenderDrawColor_fn)(SDL_Renderer *, Uint8, Uint8, Uint8, Uint8);
typedef int (*SDL_RenderClear_fn)(SDL_Renderer *);
typedef int (*SDL_RenderFillRect_fn)(SDL_Renderer *, const SDL_Rect *);
typedef void (*SDL_RenderPresent_fn)(SDL_Renderer *);
typedef void (*SDL_Delay_fn)(Uint32);
typedef void (*SDL_DestroyRenderer_fn)(SDL_Renderer *);
typedef void (*SDL_DestroyWindow_fn)(SDL_Window *);
typedef int (*SDL_PollEvent_fn)(SDL_Event *);

static SDL_Init_fn sdl_init;
static SDL_Quit_fn sdl_quit;
static SDL_CreateWindow_fn sdl_create_window;
static SDL_CreateRenderer_fn sdl_create_renderer;
static SDL_SetRenderDrawColor_fn sdl_set_color;
static SDL_RenderClear_fn sdl_clear;
static SDL_RenderFillRect_fn sdl_fill;
static SDL_RenderPresent_fn sdl_present;
static SDL_Delay_fn sdl_delay;
static SDL_DestroyRenderer_fn sdl_destroy_renderer;
static SDL_DestroyWindow_fn sdl_destroy_window;
static SDL_PollEvent_fn sdl_poll_event;

static const unsigned char font[37][7] = {
	{14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
	{30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
	{14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
	{7,2,2,2,18,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
	{17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
	{30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
	{15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
	{17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
	{17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
	{14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
	{30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
	{14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
	{14,17,17,15,1,1,14}, {0,0,0,0,0,0,0},
};

static void *load_symbol(void *library, const char *name) {
	void *symbol = dlsym(library, name);
	if (!symbol) fprintf(stderr, "setup-ui: missing SDL symbol %s\n", name);
	return symbol;
}

#define LOAD(member, symbol) do { *(void **)(&member) = load_symbol(library, symbol); if (!member) return 0; } while (0)
static int load_sdl(void **out_library) {
	void *library = dlopen("libSDL2-2.0.so.0", RTLD_NOW | RTLD_GLOBAL);
	if (!library) {
		fprintf(stderr, "setup-ui: SDL2 load failed: %s\n", dlerror());
		return 0;
	}
	LOAD(sdl_init, "SDL_Init");
	LOAD(sdl_quit, "SDL_Quit");
	LOAD(sdl_create_window, "SDL_CreateWindow");
	LOAD(sdl_create_renderer, "SDL_CreateRenderer");
	LOAD(sdl_set_color, "SDL_SetRenderDrawColor");
	LOAD(sdl_clear, "SDL_RenderClear");
	LOAD(sdl_fill, "SDL_RenderFillRect");
	LOAD(sdl_present, "SDL_RenderPresent");
	LOAD(sdl_delay, "SDL_Delay");
	LOAD(sdl_destroy_renderer, "SDL_DestroyRenderer");
	LOAD(sdl_destroy_window, "SDL_DestroyWindow");
	LOAD(sdl_poll_event, "SDL_PollEvent");
	*out_library = library;
	return 1;
}
#undef LOAD

static void set_color(SDL_Renderer *renderer, Uint8 r, Uint8 g, Uint8 b) {
	(void)sdl_set_color(renderer, r, g, b, 255);
}

static const unsigned char *glyph(char ch) {
	if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
	if (ch >= 'A' && ch <= 'Z') return font[ch - 'A'];
	if (ch >= '0' && ch <= '9') return font[26 + ch - '0'];
	static const unsigned char blank[7] = {0};
	static const unsigned char dash[7] = {0,0,0,31,0,0,0};
	static const unsigned char dot[7] = {0,0,0,0,0,12,12};
	static const unsigned char colon[7] = {0,12,12,0,12,12,0};
	static const unsigned char percent[7] = {17,2,4,8,16,17,0};
	if (ch == '-') return dash;
	if (ch == '.') return dot;
	if (ch == ':') return colon;
	if (ch == '%') return percent;
	return blank;
}

static void draw_text_case(SDL_Renderer *renderer, const char *text, int x, int y, int scale,
        Uint8 r, Uint8 g, Uint8 b, int preserve_case) {
	static const unsigned char lower_m[7] = {0,0,26,21,21,21,21};
	static const unsigned char lower_n[7] = {0,0,30,17,17,17,17};
	static const unsigned char lower_o[7] = {0,0,14,17,17,17,14};
	set_color(renderer, r, g, b);
	for (; *text; text++, x += 6 * scale) {
		const unsigned char *rows = glyph(*text);
		if (preserve_case) {
			if (*text == 'm') rows = lower_m;
			else if (*text == 'n') rows = lower_n;
			else if (*text == 'o') rows = lower_o;
		}
		for (int row = 0; row < 7; row++) {
			for (int col = 0; col < 5; col++) {
				if (!(rows[row] & (1u << (4 - col)))) continue;
				SDL_Rect pixel = {x + col * scale, y + row * scale, scale, scale};
				(void)sdl_fill(renderer, &pixel);
			}
		}
	}
}

static void draw_text(SDL_Renderer *renderer, const char *text, int x, int y, int scale,
        Uint8 r, Uint8 g, Uint8 b) {
	draw_text_case(renderer, text, x, y, scale, r, g, b, 0);
}

static int read_progress(const char *path, int *percent, char *message, size_t size) {
	FILE *file = fopen(path, "r");
	if (!file) return 0;
	char line[16];
	int ok = fgets(line, sizeof(line), file) != NULL;
	if (ok) *percent = atoi(line);
	if (ok) ok = fgets(message, (int)size, file) != NULL;
	fclose(file);
	if (!ok) return 0;
	message[strcspn(message, "\r\n")] = '\0';
	return 1;
}

static void draw_screen(SDL_Renderer *renderer, int percent, const char *message) {
	set_color(renderer, 12, 19, 31);
	(void)sdl_clear(renderer);
	draw_text_case(renderer, "mono3DS RGDS", 212, 62, 3, 242, 245, 250, 1);
	draw_text(renderer, "FIRST BOOT SETUP", 176, 108, 3, 242, 245, 250);
	int text_scale = strlen(message) > 48 ? 1 : 2;
	int text_width = (int)strlen(message) * 6 * text_scale;
	int text_x = (640 - text_width) / 2;
	if (text_x < 12) text_x = 12;
	draw_text(renderer, message, text_x, 182, text_scale, 222, 231, 242);
	SDL_Rect border = {32, 284, 576, 36};
	set_color(renderer, 85, 103, 124);
	(void)sdl_fill(renderer, &border);
	SDL_Rect interior = {36, 288, 568, 28};
	set_color(renderer, 18, 28, 43);
	(void)sdl_fill(renderer, &interior);
	if (percent < 0) percent = 0;
	if (percent > 100) percent = 100;
	if (percent > 0) {
		SDL_Rect fill = {38, 290, 564 * percent / 100, 24};
		set_color(renderer, 51, 196, 130);
		(void)sdl_fill(renderer, &fill);
	}
	char label[16];
	snprintf(label, sizeof(label), "%d%%", percent);
	draw_text(renderer, label, 286, 354, 3, 242, 245, 250);
	sdl_present(renderer);
}

int main(int argc, char **argv) {
	if (argc != 3 && argc != 4) return 2;
	const char *progress_path = argv[1];
	const char *done_path = argv[2];
	const char *ack_path = argc == 4 ? argv[3] : NULL;
	(void)setenv("SDL_VIDEODRIVER", "kmsdrm", 1);
	void *library = NULL;
	if (!load_sdl(&library)) return 1;
	if (sdl_init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
		fprintf(stderr, "setup-ui: SDL video init failed\n");
		return 1;
	}
	SDL_Window *windows[2] = {0};
	SDL_Renderer *renderers[2] = {0};
	int count = 0;
	for (int screen = 0; screen < 2; screen++) {
		windows[screen] = sdl_create_window("mono3DS RGDS Setup", screen * 640, 0, 640, 480,
			SDL_WINDOW_SHOWN | SDL_WINDOW_OPENGL);
		if (!windows[screen]) break;
		renderers[screen] = sdl_create_renderer(windows[screen], -1, SDL_RENDERER_ACCELERATED);
		if (!renderers[screen]) renderers[screen] = sdl_create_renderer(windows[screen], -1, 0);
		if (!renderers[screen]) break;
		count++;
	}
	if (!count) {
		fprintf(stderr, "setup-ui: could not create a KMSDRM renderer\n");
		sdl_quit();
		return 1;
	}
	int percent = 0;
	char message[128] = "Starting first boot setup";
	int done = 0;
	int done_wait = 0;
	for (;;) {
		int next_percent = percent;
		char next_message[128];
		if (read_progress(progress_path, &next_percent, next_message, sizeof(next_message))) {
			if (next_percent != percent || strcmp(next_message, message)) {
				percent = next_percent;
				snprintf(message, sizeof(message), "%s", next_message);
				for (int i = 0; i < count; i++) draw_screen(renderers[i], percent, message);
			}
		}
		if (!done && access(done_path, F_OK) == 0) done = 1;
		if (!done) {
			SDL_Event event;
			while (sdl_poll_event(&event)) { }
		}
		if (done && ack_path) {
			SDL_Event event;
			while (sdl_poll_event(&event)) {
				if (event.type == SDL_KEYDOWN || event.type == SDL_JOYBUTTONDOWN ||
				    event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_QUIT) {
					FILE *ack = fopen(ack_path, "w");
					if (ack) fclose(ack);
					goto finished;
				}
			}
		} else if (done) {
			done_wait += 200;
			if (done_wait >= 3000) break;
		}
		sdl_delay(200);
	}

finished:
	for (int i = 0; i < 2; i++) {
		if (renderers[i]) sdl_destroy_renderer(renderers[i]);
		if (windows[i]) sdl_destroy_window(windows[i]);
	}
	sdl_quit();
	dlclose(library);
	return 0;
}
