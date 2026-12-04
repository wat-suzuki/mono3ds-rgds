/* Included by sdl_hook.c. All menu work runs on the SDL event thread. */
#include <sys/stat.h>
#include <unistd.h>

enum { MENU_SAVE = 1, MENU_LOAD, MENU_RESET, MENU_SCREENSHOT };
enum { RGDS_A = 0 };
/* Store the joystick instance plus one. Zero means A is available to the guest. */
static SDL_atomic_t screenshot_joystick;
static SDL_atomic_t screenshot_saving;
static struct {
	int device, active, dirty, held, chord, row, action, waiting, hat;
	const char *rom;
	char **games;
	size_t count, index;
	const char *status;
} menu = {.device = -1};

static void menu_free_games(void) {
	for (size_t i = 0; i < menu.count; ++i) free(menu.games[i]);
	free(menu.games);
	menu.games = NULL;
	menu.count = menu.index = 0;
}

static int menu_add_game(const char *path) {
	char *absolute = realpath(path, NULL);
	struct stat info;
	if (!absolute || stat(absolute, &info) || !S_ISREG(info.st_mode) ||
	    strchr(absolute, '\n')) {
		free(absolute);
		return 0;
	}
	for (size_t i = 0; i < menu.count; ++i) {
		if (!strcmp(absolute, menu.games[i])) {
			free(absolute);
			return 1;
		}
	}
	char **games = realloc(menu.games, (menu.count + 1) * sizeof(*games));
	if (!games) {
		free(absolute);
		return 0;
	}
	menu.games = games;
	menu.games[menu.count++] = absolute;
	return 1;
}

static void menu_open(void) {
	menu_free_games();
	if (!menu_add_game(menu.rom)) return;
	const char *root = getenv("SDCARD_PATH");
	static const char *const extensions[] = {"3ds", "cci", "cxi", "app"};
	for (size_t i = 0; root && i < SDL_arraysize(extensions); ++i) {
		char pattern[PATH_MAX];
		if (snprintf(pattern, sizeof(pattern), "%s/games/*.%s", root, extensions[i]) >=
		    (int)sizeof(pattern)) continue;
		glob_t games = {0};
		if (!glob(pattern, 0, NULL, &games)) {
			for (size_t j = 0; j < games.gl_pathc; ++j) menu_add_game(games.gl_pathv[j]);
		}
		globfree(&games);
	}
	menu.row = 0;
	menu.status = NULL;
	menu.active = menu.dirty = 1;
}

static int menu_switch(const char *rom) {
	const char *root = getenv("AZAHAR_RGDS_SWITCH_DIR");
	if (!root || !*root) return 0;
	char lock[PATH_MAX], path[PATH_MAX], request[PATH_MAX];
	if (snprintf(lock, sizeof(lock), "%s/client", root) >= (int)sizeof(lock) ||
	    snprintf(path, sizeof(path), "%s/client/rom", root) >= (int)sizeof(path) ||
	    snprintf(request, sizeof(request), "%s/request", root) >= (int)sizeof(request) ||
	    mkdir(lock, 0700)) return 0;
	int busy = access(request, F_OK) == 0;
	static const char *const pending[] = {"processing", "next"};
	for (size_t i = 0; i < SDL_arraysize(pending); ++i) {
		char file[PATH_MAX];
		snprintf(file, sizeof(file), "%s/%s", root, pending[i]);
		busy |= access(file, F_OK) == 0;
	}
	int ok = 0;
	if (!busy) {
		char result[PATH_MAX];
		snprintf(result, sizeof(result), "%s/result", root);
		unlink(result);
		FILE *file = fopen(path, "w");
		if (file) {
			const int written = fprintf(file, "%s\n", rom) > 0;
			ok = fclose(file) == 0 && written && rename(path, request) == 0;
		}
	}
	unlink(path);
	rmdir(lock);
	return ok;
}

#include "rgds_system_menu.h"

static void menu_direction(int direction) {
	if (system_menu.page != PAGE_GAME) {
		system_menu_direction(direction);
		menu.dirty = 1;
		return;
	}
	const int rows = menu.index == 0 ? 3 : 1;
	if (direction == SDL_HAT_UP) menu.row = (menu.row + rows - 1) % rows;
	if (direction == SDL_HAT_DOWN) menu.row = (menu.row + 1) % rows;
	if (direction == SDL_HAT_LEFT || direction == SDL_HAT_RIGHT) {
		menu.index = (menu.index + (direction == SDL_HAT_LEFT ? menu.count - 1 : 1)) %
		             menu.count;
		menu.row = 0;
		menu.status = NULL;
	}
	menu.dirty = 1;
}

static int menu_event(const SDL_Event *event) {
	if (menu.active && event->type == SDL_KEYDOWN &&
	    event->key.keysym.scancode == SDL_SCANCODE_K) { /* RG DS BACK */
		if (!menu.waiting && !event->key.repeat) {
			if (system_menu.page == PAGE_GAME) menu.active = 0;
			else system_menu_back();
			menu.dirty = 1;
		}
		return 1;
	}
	if (event->type == SDL_JOYDEVICEREMOVED && event->jdevice.which == menu.device) {
		menu.active = menu.held = menu.hat = 0;
		system_menu_clear_list();
		system_menu.page = PAGE_GAME;
		SDL_AtomicSet(&screenshot_joystick, 0);
		menu.dirty = 1;
		return 0;
	}
	if (event->type == SDL_JOYHATMOTION && event->jhat.which == menu.device &&
	    menu.active) {
		const int pressed = event->jhat.value & ~menu.hat;
		menu.hat = event->jhat.value;
		if (!menu.waiting) {
			if (pressed & SDL_HAT_LEFT) menu_direction(SDL_HAT_LEFT);
			else if (pressed & SDL_HAT_RIGHT) menu_direction(SDL_HAT_RIGHT);
			else if (pressed & SDL_HAT_UP) menu_direction(SDL_HAT_UP);
			else if (pressed & SDL_HAT_DOWN) menu_direction(SDL_HAT_DOWN);
		}
		return 1;
	}
	if (event->type == SDL_CONTROLLERBUTTONDOWN && event->cbutton.which == menu.device &&
	    menu.active) {
		SDL_GameController *pad = SDL_GameControllerFromInstanceID(menu.device);
		const SDL_GameControllerButton button = event->cbutton.button;
		if (!menu.waiting && pad &&
		    SDL_GameControllerGetBindForButton(pad, button).bindType != SDL_CONTROLLER_BINDTYPE_HAT) {
			switch (button) {
			case SDL_CONTROLLER_BUTTON_DPAD_UP: menu_direction(SDL_HAT_UP); break;
			case SDL_CONTROLLER_BUTTON_DPAD_DOWN: menu_direction(SDL_HAT_DOWN); break;
			case SDL_CONTROLLER_BUTTON_DPAD_LEFT: menu_direction(SDL_HAT_LEFT); break;
			case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: menu_direction(SDL_HAT_RIGHT); break;
			default: break;
			}
		}
		return 1;
	}
	if ((event->type != SDL_JOYBUTTONDOWN && event->type != SDL_JOYBUTTONUP) ||
	    event->jbutton.which != menu.device) return 0;
	const int down = event->type == SDL_JOYBUTTONDOWN;
	const int button = event->jbutton.button;
	if (button == RGDS_MENU) {
		if (down && !menu.held) {
			menu.held = 1;
			menu.chord = 0;
		} else if (!down && menu.held) {
			menu.held = 0;
			if (!menu.chord && !menu.waiting) {
				if (!menu.active) {
					menu_open();
				} else if (system_menu.page == PAGE_GAME) {
					system_menu.page = PAGE_SYSTEM;
					system_menu.row = 0;
					menu.status = NULL;
				}
				menu.dirty = 1;
			}
		}
		return 1;
	}
	if (down && menu.held) menu.chord = 1;
	if (button == RGDS_A) {
		if (SDL_AtomicGet(&screenshot_joystick) == menu.device + 1) {
			if (!down) SDL_AtomicSet(&screenshot_joystick, 0);
			return 1;
		}
		if (down && menu.held && !menu.active) {
			SDL_AtomicSet(&screenshot_joystick, menu.device + 1);
			if (!SDL_AtomicGet(&screenshot_saving)) menu.action = MENU_SCREENSHOT;
			return 1;
		}
	}
	if (!menu.active) return 0;
	if (!down || menu.waiting) return 1;
	if (system_menu.page != PAGE_GAME) {
		if (button == 1) system_menu_back();
		else if (button == RGDS_A) system_menu_confirm();
		menu.dirty = 1;
		return 1;
	}
	if (button == 1) {
		if (menu.index == 0) menu.active = 0;
		else {
			menu.index = 0;
			menu.row = 0;
		}
		menu.dirty = 1;
	} else if (button == RGDS_A) {
		if (menu.index == 0) {
			menu.action = MENU_SAVE + menu.row;
			menu.active = 0;
		} else if (menu_switch(menu.games[menu.index])) {
			menu.waiting = 1;
			menu.status = "SAVING...";
		} else {
			menu.status = "SWITCH REQUEST FAILED";
		}
		menu.dirty = 1;
	}
	return 1;
}

void RGDS_MenuReset(void) {
	system_menu_clear_list();
	system_menu.page = PAGE_GAME;
	menu_free_games();
	memset(&menu, 0, sizeof(menu));
	menu.device = -1;
	SDL_AtomicSet(&screenshot_joystick, 0);
}

void RGDS_MenuSetGame(const char *rom, int instance) {
	if (menu.device != instance) {
		SDL_AtomicSet(&screenshot_joystick, 0);
		menu.held = menu.chord = 0;
	}
	menu.rom = rom;
	menu.device = instance;
}

int RGDS_MenuPoll(int *active, int *dirty) {
	if (menu.waiting) {
		char path[PATH_MAX];
		const char *root = getenv("AZAHAR_RGDS_SWITCH_DIR");
		if (root && snprintf(path, sizeof(path), "%s/result", root) < (int)sizeof(path)) {
			FILE *file = fopen(path, "r");
			if (file) {
				fclose(file);
				menu.waiting = 0;
				menu.status = "SWITCH FAILED";
				menu.dirty = 1;
			}
		}
	}
	*active = menu.active;
	*dirty = menu.dirty;
	const int action = menu.action;
	menu.action = menu.dirty = 0;
	return action;
}

typedef void (*MenuRect)(void *, int, int, int, int, Uint32);

static void menu_text(MenuRect rect, void *ctx, int width, int y, const char *text, Uint32 color) {
	static void *font;
	static SDL_Surface *(*render)(void *, const char *, SDL_Color);
	static int tried;
	if (!tried) {
		tried = 1;
		void *lib = dlopen("libSDL2_ttf-2.0.so.0", RTLD_NOW | RTLD_LOCAL);
		const char *root = getenv("SDCARD_PATH");
		if (lib && root) {
			int (*init)(void) = dlsym(lib, "TTF_Init");
			void *(*open_font)(const char *, int) = dlsym(lib, "TTF_OpenFont");
			render = dlsym(lib, "TTF_RenderUTF8_Solid");
			char path[PATH_MAX];
			if (init && open_font && render && init() == 0 &&
			    snprintf(path, sizeof(path), "%s/system/assets/font.ttf", root) < (int)sizeof(path))
				font = open_font(path, 24);
		}
		if (!font) SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "RG DS menu font unavailable");
	}
	if (!font) return;
	SDL_Surface *surface = render(font, text, (SDL_Color){255, 255, 255, 255});
	if (!surface) return;
	const int visible = SDL_min(surface->w, width - 16);
	const int x = (width - visible) / 2;
	for (int row = 0; row < surface->h; ++row) {
		const Uint8 *pixels = (const Uint8 *)surface->pixels + row * surface->pitch;
		for (int j = 0; j < visible;) {
			if (!pixels[j]) { ++j; continue; }
			const int begin = j++;
			while (j < visible && pixels[j]) ++j;
			rect(ctx, x + begin, y + row, j - begin, 1, color);
		}
	}
	SDL_FreeSurface(surface);
}

static void menu_draw_preview(const char *rom, MenuRect rect, void *ctx, int x, int y);

static void menu_draw_system(int width, int center, MenuRect rect, void *ctx) {
	const char *title = system_menu.page == PAGE_SYSTEM ? "SYSTEM MENU" :
	                    system_items[system_menu.page - PAGE_ARCHIVE];
	menu_text(rect, ctx, width, center - 77, title, 0xffffff);
	if (system_menu.page == PAGE_SYSTEM) {
		for (int i = 0; i < (int)SDL_arraysize(system_items); ++i) {
			const int y = center - 39 + i * 32;
			if (system_menu.row == i) rect(ctx, width / 2 - 90, y - 1, 180, 30, 0xffffff);
			menu_text(rect, ctx, width, y, system_items[i],
			          system_menu.row == i ? 0x171717 : 0xffffff);
		}
	} else {
		const char *text = "NO ENTRIES";
		char date[64];
		if (system_menu.page == PAGE_ARCHIVE && system_menu.archive.gl_pathc) {
			text = menu_basename(system_menu.archive.gl_pathv[system_menu.index]);
		} else if (system_menu.page == PAGE_TIMEZONE && system_menu.zone_count) {
			text = system_menu.zones[system_menu.index];
		} else if (system_menu.page == PAGE_DATETIME) {
			strftime(date, sizeof(date), "%Y-%m-%d %H:%M", &system_menu.date);
			text = date;
			static const char *const fields[] = {"YEAR", "MONTH", "DAY", "HOUR", "MINUTE"};
			menu_text(rect, ctx, width, center + 15, fields[system_menu.field], 0xffffff);
		}
		menu_text(rect, ctx, width, center - 25, text, 0xffffff);
	}
	if (menu.status) {
		menu_text(rect, ctx, width, center + 54, menu.status, 0xffffff);
	} else if (system_menu.page == PAGE_SYSTEM && center + 120 < 2 * center) {
		char address[INET_ADDRSTRLEN] = {0};
		system_menu_ip(address);
		if (address[0]) menu_text(rect, ctx, width, center + 95, address, 0xffffff);
	}
}

void RGDS_MenuDraw(int width, int height, MenuRect rect, void *ctx) {
	if (!menu.active || width < 64 || height < 180) return;
	const int center = height / 2;
	rect(ctx, 8, center - 85, width - 16, 170, 0x171717);
	if (system_menu.page != PAGE_GAME) {
		menu_draw_system(width, center, rect, ctx);
		return;
	}
	menu_text(rect, ctx, width, center - 77, menu_basename(menu.games[menu.index]), 0xffffff);
	static const char *const items[] = {"SAVE", "LOAD", "RESET"};
	const int current = menu.index == 0;
	if (!current && width >= 440)
		menu_draw_preview(menu.games[menu.index], rect, ctx, 24, center - 41);
	for (int i = 0; i < (current ? 3 : 1); ++i) {
		const int y = center - 39 + i * 32;
		if (menu.row == i) rect(ctx, width / 2 - 75, y - 1, 150, 30, 0xffffff);
		menu_text(rect, ctx, width, y, items[current ? i : 1],
		          menu.row == i ? 0x171717 : 0xffffff);
	}
	if (menu.status) menu_text(rect, ctx, width, center + 52, menu.status, 0xffffff);
}
