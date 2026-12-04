.PHONY: build package-fonts package-bootlogo-tools package-azahar

BUILD_HASH:=$(shell git rev-parse --short HEAD 2>/dev/null || echo "initial")
RELEASE_DIRT:=$(if $(shell git status --porcelain 2>/dev/null),-dirty,)
RELEASE_TIME:=$(shell TZ=GMT date +%Y%m%d)
RELEASE_PREFIX=mono3ds-rgds
RELEASE_BASE=$(RELEASE_PREFIX)-$(RELEASE_TIME)
RELEASE_DOT:=$(shell find ./releases/. -type f -name "$(RELEASE_BASE)-*.zip" 2>/dev/null | wc -l | sed 's/ //g')
RELEASE_NAME=$(RELEASE_BASE)-$(RELEASE_DOT)$(RELEASE_DIRT)

AZAHAR_BUILT_BIN=../azahar/build/src/azahar_sdl/azahar

all: setup build package done

setup:
	@echo "building $(RELEASE_NAME)..."
	rm -rf ./build 2>/dev/null || true
	mkdir -p ./build ./releases
	cp -R ./skeleton/. ./build/
	cd ./build && find . -type f -name '.keep' -delete 2>/dev/null || true

build:
	cd source/libhookazahar && make

package-azahar:
	mkdir -p ./build/system/azahar
	@if [ -f "$(AZAHAR_BUILT_BIN)" ]; then \
		echo "Packaging built azahar binary..."; \
		cp -L "$(AZAHAR_BUILT_BIN)" ./build/system/azahar/azahar; \
		chmod +x ./build/system/azahar/azahar; \
	elif [ -f "./skeleton/system/azahar/azahar" ]; then \
		echo "Using existing azahar in skeleton..."; \
	else \
		echo "Notice: $(AZAHAR_BUILT_BIN) not found, will rely on user installation"; \
	fi

package-fonts:
	mkdir -p ./build/system/assets ./build/system/lib
	mkdir -p ./build/system/bin
	cp fonts/NotoSansJP-Bold.ttf ./build/system/assets/font.ttf
	cp fonts/OFL.txt ./build/system/assets/OFL.txt
	@if [ -f source/libhookazahar/setup-ui ]; then \
		cp source/libhookazahar/setup-ui ./build/setup-ui; \
		cp source/libhookazahar/setup-ui ./build/system/bin/setup-ui; \
	fi
	@set -e; \
		if command -v pkg-config >/dev/null 2>&1; then \
			ttf_libdir="$$(pkg-config --variable=libdir SDL2_ttf 2>/dev/null || true)"; \
			if [ -n "$$ttf_libdir" ] && [ -f "$$ttf_libdir/libSDL2_ttf-2.0.so.0" ]; then \
				cp -L "$$ttf_libdir/libSDL2_ttf-2.0.so.0" ./build/system/lib/; \
			fi; \
		fi

package: package-fonts package-bootlogo-tools package-azahar
	@if [ -f source/libhookazahar/libhookazahar.so ]; then \
		cp source/libhookazahar/libhookazahar.so ./build/system/lib/; \
	fi
	cd ./build/system && echo "$(RELEASE_NAME)\n$(BUILD_HASH)" > version.txt
	cd ./build && find . -type f -name '.DS_Store' -delete 2>/dev/null || true
	cd ./build && zip -r system.zip system && rm -rf system
	cd ./build && zip -r ../releases/$(RELEASE_NAME).zip .

package-bootlogo-tools:
	rm -rf ./.bootlogo-tools 2>/dev/null || true
	mkdir -p ./.bootlogo-tools/bin ./.bootlogo-tools/lib
	@set -e; \
	for name in dumpimage fdtget rsce_tool; do \
		src="$$(command -v "$$name" 2>/dev/null || true)"; \
		if [ -x "$$src" ]; then \
			cp -L "$$src" ./.bootlogo-tools/bin/"$$name"; \
		fi; \
	done

done:
	@echo "$(RELEASE_NAME) done!"
