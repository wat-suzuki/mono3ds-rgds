/* System menu actions share the game menu's overlay and input loop. */
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>

enum { PAGE_GAME, PAGE_SYSTEM, PAGE_ARCHIVE, PAGE_DATETIME, PAGE_TIMEZONE };

static struct {
	int page, row, field;
	size_t index;
	glob_t archive;
	char **zones;
	size_t zone_count;
	struct tm date;
} system_menu;

static const char *const system_items[] = {"ARCHIVE", "DATETIME", "TIMEZONE"};

static void system_menu_ip(char address[INET_ADDRSTRLEN]) {
	struct ifaddrs *interfaces = NULL;
	if (getifaddrs(&interfaces)) return;
	for (const struct ifaddrs *it = interfaces; it; it = it->ifa_next) {
		if (!it->ifa_addr || it->ifa_addr->sa_family != AF_INET ||
		    !(it->ifa_flags & IFF_UP) || (it->ifa_flags & IFF_LOOPBACK)) continue;
		const struct sockaddr_in *ipv4 = (const struct sockaddr_in *)it->ifa_addr;
		if (inet_ntop(AF_INET, &ipv4->sin_addr, address, INET_ADDRSTRLEN)) break;
	}
	freeifaddrs(interfaces);
}

static void system_menu_clear_list(void) {
	globfree(&system_menu.archive);
	memset(&system_menu.archive, 0, sizeof(system_menu.archive));
	for (size_t i = 0; i < system_menu.zone_count; ++i) free(system_menu.zones[i]);
	free(system_menu.zones);
	system_menu.zones = NULL;
	system_menu.zone_count = system_menu.index = 0;
}

static void system_menu_open_archive(void) {
	const char *root = getenv("SDCARD_PATH");
	if (!root) return;
	static const char *const extensions[] = {"3ds", "cci", "cxi", "app"};
	for (size_t dir = 0; dir < 2; ++dir) {
		for (size_t i = 0; i < SDL_arraysize(extensions); ++i) {
			char pattern[PATH_MAX];
			if (snprintf(pattern, sizeof(pattern), "%s/games/%s*.%s", root,
			             dir ? "archive/" : "", extensions[i]) >= (int)sizeof(pattern)) continue;
			glob(pattern, system_menu.archive.gl_pathc ? GLOB_APPEND : 0, NULL,
			     &system_menu.archive);
		}
	}
}

static const char *menu_basename(const char *path) {
	const char *slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

static void system_menu_archive(void) {
	if (!system_menu.archive.gl_pathc) return;
	const char *source = system_menu.archive.gl_pathv[system_menu.index];
	const char *root = getenv("SDCARD_PATH");
	if (!root) return;
	char shown_dir[PATH_MAX], archive_dir[PATH_MAX], dest[PATH_MAX];
	if (snprintf(shown_dir, sizeof(shown_dir), "%s/games", root) >= (int)sizeof(shown_dir) ||
	    snprintf(archive_dir, sizeof(archive_dir), "%s/archive", shown_dir) >=
	        (int)sizeof(archive_dir)) return;
	const size_t prefix = strlen(archive_dir);
	const int hidden = !strncmp(source, archive_dir, prefix) && source[prefix] == '/';
	char *absolute = realpath(source, NULL);
	const int current = absolute && menu.count && !strcmp(absolute, menu.games[0]);
	free(absolute);
	if (current) {
		menu.status = "CURRENT GAME";
		return;
	}

	struct stat info;
	if (lstat(source, &info) || !S_ISREG(info.st_mode) ||
	    (!hidden && mkdir(archive_dir, 0755) && errno != EEXIST) ||
	    snprintf(dest, sizeof(dest), "%s/%s", hidden ? shown_dir : archive_dir,
	             menu_basename(source)) >= (int)sizeof(dest) ||
	    lstat(dest, &info) == 0 || errno != ENOENT || rename(source, dest)) {
		menu.status = "ARCHIVE FAILED";
		return;
	}

	const size_t index = system_menu.index;
	system_menu_clear_list();
	system_menu_open_archive();
	if (system_menu.archive.gl_pathc)
		system_menu.index = SDL_min(index, system_menu.archive.gl_pathc - 1);
	menu.status = hidden ? "RESTORED" : "ARCHIVED";
}

static void system_menu_open_zones(void) {
	FILE *file = fopen("/usr/share/zoneinfo/zone.tab", "r");
	if (!file) return;
	char current[PATH_MAX];
	const ssize_t length = readlink("/etc/localtime", current, sizeof(current) - 1);
	current[length > 0 ? length : 0] = '\0';
	char *line = NULL;
	size_t capacity = 0;
	while (getline(&line, &capacity, file) >= 0) {
		if (line[0] == '#') continue;
		char *rest = line;
		if (!strsep(&rest, "\t") || !strsep(&rest, "\t") || !rest) continue;
		const char *zone = strsep(&rest, "\t\r\n");
		if (!zone || !*zone || *zone == '/' || strstr(zone, "..")) continue;
		char *name = strdup(zone);
		if (!name) break;
		char **zones = realloc(system_menu.zones, (system_menu.zone_count + 1) * sizeof(*zones));
		if (!zones) {
			free(name);
			break;
		}
		system_menu.zones = zones;
		zones[system_menu.zone_count] = name;
		const char *installed_zone = strstr(current, "zoneinfo/");
		if (installed_zone && !strcmp(installed_zone + strlen("zoneinfo/"), name))
			system_menu.index = system_menu.zone_count;
		++system_menu.zone_count;
	}
	free(line);
	fclose(file);
}

static int system_menu_set_timezone(void) {
	if (!system_menu.zone_count) return 0;
	char zone[PATH_MAX];
	if (snprintf(zone, sizeof(zone), "/usr/share/zoneinfo/%s",
	             system_menu.zones[system_menu.index]) >= (int)sizeof(zone) ||
	    access(zone, R_OK)) return 0;
	char temp[] = "/etc/.mono3ds-timezone-XXXXXX";
	if (!mkdtemp(temp)) return 0;
	char linkname[sizeof(temp) + sizeof("/localtime")];
	snprintf(linkname, sizeof(linkname), "%s/localtime", temp);
	const int changed = symlink(zone, linkname) == 0 && rename(linkname, "/etc/localtime") == 0;
	unlink(linkname);
	rmdir(temp);
	if (changed) tzset();
	return changed;
}

static void system_menu_back(void) {
	menu.status = NULL;
	if (system_menu.page == PAGE_SYSTEM) {
		system_menu.page = PAGE_GAME;
		menu_open();
	} else {
		system_menu_clear_list();
		system_menu.page = PAGE_SYSTEM;
	}
}

static void system_menu_confirm(void) {
	menu.status = NULL;
	switch (system_menu.page) {
	case PAGE_SYSTEM:
		system_menu.page = PAGE_ARCHIVE + system_menu.row;
		if (system_menu.page == PAGE_ARCHIVE) system_menu_open_archive();
		if (system_menu.page == PAGE_TIMEZONE) system_menu_open_zones();
		if (system_menu.page == PAGE_DATETIME) {
			const time_t now = time(NULL);
			localtime_r(&now, &system_menu.date);
			system_menu.field = 2;
		}
		break;
	case PAGE_ARCHIVE:
		system_menu_archive();
		break;
	case PAGE_DATETIME: {
		struct tm date = system_menu.date;
		date.tm_isdst = -1;
		const struct timespec when = { .tv_sec = mktime(&date) };
		if (when.tv_sec == (time_t)-1 || clock_settime(CLOCK_REALTIME, &when)) {
			menu.status = "CLOCK CHANGE FAILED";
		} else {
			system_menu_back();
			if (system("hwclock -w") != 0) menu.status = "CLOCK SET, RTC WRITE FAILED";
		}
		break;
	}
	case PAGE_TIMEZONE:
		if (system_menu_set_timezone()) system_menu_back();
		else menu.status = "TIMEZONE CHANGE FAILED";
		break;
	}
}

static void system_menu_direction(int direction) {
	menu.status = NULL;
	const int vertical = direction == SDL_HAT_UP || direction == SDL_HAT_DOWN;
	const int delta = direction == SDL_HAT_UP || direction == SDL_HAT_LEFT ? -1 : 1;
	if (system_menu.page == PAGE_SYSTEM) {
		if (vertical)
			system_menu.row = (system_menu.row + delta + SDL_arraysize(system_items)) %
			                  SDL_arraysize(system_items);
	} else if (system_menu.page == PAGE_DATETIME) {
		if (!vertical) {
			system_menu.field = (system_menu.field + delta + 5) % 5;
		} else {
			struct tm date = system_menu.date;
			int *fields[] = {&date.tm_year, &date.tm_mon, &date.tm_mday, &date.tm_hour,
			                 &date.tm_min};
			*fields[system_menu.field] += delta;
			date.tm_isdst = -1;
			if (mktime(&date) != (time_t)-1) system_menu.date = date;
		}
	} else {
		const size_t count = system_menu.page == PAGE_ARCHIVE ? system_menu.archive.gl_pathc
		                                                      : system_menu.zone_count;
		if (count) {
			const size_t step = (vertical ? 1 : 10) % count;
			system_menu.index = (system_menu.index + (delta < 0 ? count - step : step)) %
			                    count;
		}
	}
}
