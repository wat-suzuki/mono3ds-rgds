CC ?= $(if $(CROSS_COMPILE),$(CROSS_COMPILE)gcc,gcc)

TARGET=libhookazahar

CFLAGS += -O2 -fPIC -Wall -Wno-unused-function -Wno-unused-variable
CPPFLAGS += -I/usr/include/SDL2 -I/usr/include/libdrm

.PHONY: all build legacy-hook clean

all: build setup-ui

build: $(TARGET).so

$(TARGET).so: sdl_hook.c rgds_menu.h rgds_system_menu.h rgds_screenshot.h phase_profile.h makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -shared sdl_hook.c -o $@ $(LDFLAGS) -lSDL2 -ldl -pthread

legacy-hook:
	$(CC) $(CPPFLAGS) $(CFLAGS) -shared $(TARGET).c xgl.c -o $(TARGET)-legacy.so $(LDFLAGS) -lSDL2_image -lSDL2 -lGLESv2 -lEGL -ldrm -lasound -ldl -lpthread

setup-ui: setup-ui.c
	$(CC) $(CFLAGS) setup-ui.c -o setup-ui -ldl

clean:
	rm -f capture-*.bmp $(TARGET).so $(TARGET)-legacy.so setup-ui
