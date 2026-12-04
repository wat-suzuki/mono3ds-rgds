/* Included by sdl_hook.c after rgds_menu.h. */
static Uint8 (*real_joystick_get_button)(SDL_Joystick *, int);
static void (*real_quit)(void);
static SDL_Thread *screenshot_thread;

struct Screenshot {
	char *rom;
	int width, height;
	Uint8 pixels[];
};

Uint8 SDL_JoystickGetButton(SDL_Joystick *joystick, int button) {
	if (button == RGDS_A) {
		const int instance = SDL_AtomicGet(&screenshot_joystick) - 1;
		if (instance >= 0 && SDL_JoystickInstanceID(joystick) == instance) return 0;
	}
	return real_joystick_get_button(joystick, button);
}

/* Reserve the next name exclusively so two captures cannot overwrite each other. */
static int screenshot_open(const char *rom, char path[PATH_MAX]) {
	const char *data = getenv("XDG_DATA_HOME");
	if (!data || !*data) {
		errno = ENOENT;
		return -1;
	}

	const char *name = strrchr(rom, '/');
	name = name ? name + 1 : rom;
	const char *extension = strrchr(name, '.');
	size_t length = extension && extension != name ? (size_t)(extension - name) : strlen(name);
	char title[241];
	if (length >= sizeof(title)) {
		length = sizeof(title) - 1;
		while (length && ((unsigned char)name[length] & 0xc0) == 0x80) --length;
	}
	for (size_t i = 0; i < length; ++i) {
		const unsigned char c = name[i];
		title[i] = c < 0x20 || strchr("\\/:*?\"<>|", c) ? '_' : (char)c;
	}
	while (length && (title[length - 1] == ' ' || title[length - 1] == '.')) --length;
	title[length] = '\0';

	char directory[PATH_MAX];
	if (snprintf(directory, sizeof(directory), "%s/screenshots", data) >= (int)sizeof(directory)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	if (mkdir(directory, 0755) != 0 && errno != EEXIST) return -1;
	for (unsigned serial = 1; serial <= 999999; ++serial) {
		if (snprintf(path, PATH_MAX, "%s/%s-%04u.bmp", directory,
			     length ? title : "screenshot", serial) >= PATH_MAX) {
			errno = ENAMETOOLONG;
			return -1;
		}
		const int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
		if (fd >= 0 || errno != EEXIST) return fd;
	}
	return -1;
}

static void screenshot_write(const char *rom, void *pixels, int width, int height) {
	SDL_Surface *surface = SDL_CreateRGBSurfaceFrom(
		pixels, width, height, 32, width * 4, SDL_SwapLE32(0x00ff0000),
		SDL_SwapLE32(0x0000ff00), SDL_SwapLE32(0x000000ff), 0);
	if (!surface) {
		SDL_Log("RG DS screenshot failed: %s", SDL_GetError());
		return;
	}

	char path[PATH_MAX];
	const int fd = screenshot_open(rom, path);
	if (fd < 0) {
		SDL_Log("RG DS screenshot failed: %s", strerror(errno));
	} else {
		FILE *file = fdopen(fd, "wb");
		SDL_RWops *output = file ? SDL_RWFromFP(file, SDL_FALSE) : NULL;
		const int saved = output && SDL_SaveBMP_RW(surface, output, 1) == 0;
		const int closed = (file ? fclose(file) : close(fd)) == 0;
		if (saved && closed) {
			SDL_Log("RG DS screenshot saved: %s", path);
		} else {
			unlink(path);
			SDL_Log("RG DS screenshot failed to write: %s", path);
		}
	}
	SDL_FreeSurface(surface);
}

static int SDLCALL screenshot_worker(void *data) {
	struct Screenshot *shot = data;
	screenshot_write(shot->rom, shot->pixels, shot->width, shot->height);
	free(shot->rom);
	free(shot);
	SDL_AtomicSet(&screenshot_saving, 0);
	return 0;
}

void RGDS_SaveScreenshot(const char *rom, void *pixels, int width, int height) {
	if (SDL_AtomicGet(&screenshot_saving) || width <= 0 || height <= 0 ||
	    width > INT_MAX / 4 ||
	    (size_t)height > (SIZE_MAX - sizeof(struct Screenshot)) / ((size_t)width * 4))
		return;

	if (screenshot_thread) {
		SDL_WaitThread(screenshot_thread, NULL);
		screenshot_thread = NULL;
	}

	const size_t bytes = (size_t)width * 4 * height;
	struct Screenshot *shot = malloc(sizeof(*shot) + bytes);
	char *name = strdup(rom);
	if (!shot || !name) {
		free(shot);
		free(name);
		SDL_Log("RG DS screenshot failed: out of memory");
		return;
	}
	shot->rom = name;
	shot->width = width;
	shot->height = height;
	memcpy(shot->pixels, pixels, bytes);

	SDL_AtomicSet(&screenshot_saving, 1);
	screenshot_thread = SDL_CreateThread(screenshot_worker, "rgds-bmp", shot);
	if (!screenshot_thread) {
		SDL_AtomicSet(&screenshot_saving, 0);
		free(shot->rom);
		free(shot);
		SDL_Log("RG DS screenshot failed: %s", SDL_GetError());
	}
}

enum { PREVIEW_WIDTH = 48, PREVIEW_HEIGHT = 58, PREVIEW_SCALE = 2 };

static int preview_path(const char *rom, char path[PATH_MAX], int create) {
	const char *root = getenv("XDG_DATA_HOME");
	if (!root || !*root) return 0;
	char directory[PATH_MAX];
	if (snprintf(directory, sizeof(directory), "%s/snaps", root) >= (int)sizeof(directory) ||
	    (create && mkdir(directory, 0755) != 0 && errno != EEXIST)) return 0;

	char *absolute = realpath(rom, NULL);
	const unsigned char *name = (const unsigned char *)(absolute ? absolute : rom);
	Uint64 hash = 14695981039346656037ULL;
	for (; *name; ++name) hash = (hash ^ *name) * 1099511628211ULL;
	free(absolute);
	return snprintf(path, PATH_MAX, "%s/%016llx.bmp", directory,
	                (unsigned long long)hash) < PATH_MAX;
}

void RGDS_SaveGamePreview(const char *rom, void *pixels, int width, int height) {
	char path[PATH_MAX], temporary[PATH_MAX];
	if (!preview_path(rom, path, 1) ||
	    snprintf(temporary, sizeof(temporary), "%s.tmp.XXXXXX", path) >= (int)sizeof(temporary))
		return;
	SDL_Surface *source = SDL_CreateRGBSurfaceFrom(
		pixels, width, height, 32, width * 4, 0x00ff0000, 0x0000ff00, 0x000000ff, 0);
	SDL_Surface *thumb = SDL_CreateRGBSurfaceWithFormat(
		0, PREVIEW_WIDTH, PREVIEW_HEIGHT, 32, SDL_PIXELFORMAT_XRGB8888);
	if (source && thumb && SDL_BlitScaled(source, NULL, thumb, NULL) == 0) {
		const int fd = mkstemp(temporary);
		if (fd >= 0) {
			FILE *file = fdopen(fd, "wb");
			SDL_RWops *rw = file ? SDL_RWFromFP(file, SDL_FALSE) : NULL;
			const int written = rw && SDL_SaveBMP_RW(thumb, rw, 1) == 0;
			const int closed = (file ? fclose(file) : close(fd)) == 0;
			if (!written || !closed || rename(temporary, path) != 0) unlink(temporary);
		}
	}
	SDL_FreeSurface(thumb);
	SDL_FreeSurface(source);
}

static void menu_draw_preview(const char *rom, MenuRect rect, void *ctx, int x, int y) {
	char path[PATH_MAX];
	if (!preview_path(rom, path, 0)) return;
	SDL_Surface *bmp = SDL_LoadBMP(path);
	if (!bmp) return;
	SDL_Surface *thumb = NULL;
	if (bmp->w == PREVIEW_WIDTH && bmp->h == PREVIEW_HEIGHT)
		thumb = SDL_ConvertSurfaceFormat(bmp, SDL_PIXELFORMAT_XRGB8888, 0);
	SDL_FreeSurface(bmp);
	if (!thumb) return;
	for (int row = 0; row < thumb->h; ++row) {
		const Uint32 *pixels = (const Uint32 *)((const Uint8 *)thumb->pixels + row * thumb->pitch);
		for (int col = 0; col < thumb->w;) {
			const int begin = col++;
			const Uint32 rgb = pixels[begin] & 0xffffff;
			while (col < thumb->w && (pixels[col] & 0xffffff) == rgb) ++col;
			rect(ctx, x + begin * PREVIEW_SCALE, y + row * PREVIEW_SCALE,
			     (col - begin) * PREVIEW_SCALE, PREVIEW_SCALE, rgb);
		}
	}
	SDL_FreeSurface(thumb);
}

void SDL_Quit(void) {
	if (screenshot_thread) {
		SDL_WaitThread(screenshot_thread, NULL);
		screenshot_thread = NULL;
	}
	real_quit();
}
