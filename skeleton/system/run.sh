#!/bin/sh

if [ -z "$SDCARD_PATH" ]; then
	SCRIPT_DIR="$(CDPATH= cd "$(dirname "$0")" && pwd)" || exit 1
	SDCARD_PATH="$(CDPATH= cd "$SCRIPT_DIR/.." && pwd)" || exit 1
fi
export SDCARD_PATH

# A caller supplies a confirmed ROM selection. An in-process menu needs to
# return to Azahar's event loop before the request can be processed.
if [ "$1" = "--switch" ] || [ "$1" = "--request-switch" ]; then
	switch_command=$1
	if [ "$#" -ne 2 ] || [ ! -f "$2" ]; then
		echo "Usage: $0 $switch_command ROM (ROM must be an existing file)" >&2
		exit 1
	fi
	case "$2" in
		/*) GAME=$2 ;;
		*) GAME=$PWD/$2 ;;
	esac
	case "$GAME" in
		*'
'*) echo "ROM paths cannot contain a newline" >&2; exit 1 ;;
	esac
	SWITCH_DIR=/tmp/mono3ds-rgds-switch
	if [ ! -d "$SWITCH_DIR" ]; then
		echo "The Azahar launcher is not running" >&2
		exit 1
	fi
	if ! mkdir "$SWITCH_DIR/client" 2>/dev/null; then
		echo "Another game switch is pending" >&2
		exit 1
	fi
	trap 'rm -f "$SWITCH_DIR/client/rom"; rmdir "$SWITCH_DIR/client" 2>/dev/null' EXIT
	trap 'exit 1' HUP INT TERM
	if [ -e "$SWITCH_DIR/request" ] || [ -e "$SWITCH_DIR/processing" ] ||
	   [ -e "$SWITCH_DIR/next" ]; then
		echo "Another game switch is pending" >&2
		exit 1
	fi
	rm -f "$SWITCH_DIR/result"
	if ! printf '%s\n' "$GAME" > "$SWITCH_DIR/client/rom" ||
	   ! mv "$SWITCH_DIR/client/rom" "$SWITCH_DIR/request"; then
		echo "Could not submit the ROM to Azahar" >&2
		exit 1
	fi
	if [ "$switch_command" = "--request-switch" ]; then
		exit 0
	fi
	while [ -d "$SWITCH_DIR" ] && [ ! -f "$SWITCH_DIR/result" ]; do
		sleep 1
	done
	if ! IFS= read -r message < "$SWITCH_DIR/result"; then
		echo "The Azahar launcher exited without a switch result" >&2
		exit 1
	fi
	printf '%s\n' "$message"
	case "$message" in
		"Switch saved."*) exit 0 ;;
		*) exit 1 ;;
	esac
fi

# Persistent, optional startup settings. Keep assignments here as exports.
if [ -r "$SDCARD_PATH/system/azahar/env.sh" ]; then
	. "$SDCARD_PATH/system/azahar/env.sh" || exit 1
fi

LOG_DIR="$SDCARD_PATH/userdata/logs"
mkdir -p "$LOG_DIR"
LOG_FILE="$LOG_DIR/azahar-$(date +%Y%m%d-%H%M%S)-$$.log"

log() {
	echo "$1" >> "$LOG_FILE"
	sync
}

log "=== STEP 1: START $(date) ==="
log "SDCARD_PATH=$SDCARD_PATH"

DIR="$SDCARD_PATH/system/azahar"
LIB="$SDCARD_PATH/system/lib"
GAMES="$SDCARD_PATH/games"

mkdir -p "$DIR" >> "$LOG_FILE" 2>&1
log "=== STEP 2: mkdir DIR=$DIR (rc=$?) ==="

cd "$DIR" >> "$LOG_FILE" 2>&1
log "=== STEP 3: cd DIR (rc=$?, pwd=$(pwd)) ==="

export HOME="$DIR"
export XDG_CONFIG_HOME="$DIR/config"
export XDG_DATA_HOME="$SDCARD_PATH/userdata"
export LD_LIBRARY_PATH="$LIB${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

mkdir -p "$XDG_CONFIG_HOME" "$XDG_DATA_HOME" "$GAMES" "$SDCARD_PATH/userdata/screenshots" >> "$LOG_FILE" 2>&1
log "=== STEP 4: env & dirs ready ==="

ls -la "$DIR" "$LIB" "$SDCARD_PATH/system/bin" >> "$LOG_FILE" 2>&1
sync

AZAHAR_BIN=""
if [ -x "$DIR/azahar" ]; then
	AZAHAR_BIN="$DIR/azahar"
elif [ -x "$SDCARD_PATH/system/bin/azahar" ]; then
	AZAHAR_BIN="$SDCARD_PATH/system/bin/azahar"
else
	AZAHAR_BIN="$(command -v azahar)"
fi
log "=== STEP 5: AZAHAR_BIN=$AZAHAR_BIN ==="

GAME="$1"
if [ -z "$GAME" ]; then
	for f in "$GAMES"/*.3ds "$GAMES"/*.cci "$GAMES"/*.cxi "$GAMES"/*.app; do
		if [ -f "$f" ]; then
			GAME="$f"
			break
		fi
	done
fi
log "=== STEP 6: GAME=$GAME ==="

if [ -z "$GAME" ] || [ -z "$AZAHAR_BIN" ]; then
	log "=== ABORT: Missing GAME or AZAHAR_BIN ==="
	exit 1
fi

if [ ! -r "$LIB/libhookazahar.so" ]; then
	log "=== ABORT: Missing $LIB/libhookazahar.so ==="
	exit 1
fi

export AZAHAR_GRAPHICS_API="${AZAHAR_GRAPHICS_API:-gles}"
GRAPHICS_LOG="renderer=$AZAHAR_GRAPHICS_API"
VULKAN_RUNNER=""
case "$AZAHAR_GRAPHICS_API" in
	gles) ;;
	vulkan)
		export AZAHAR_VULKAN_DRIVER="${AZAHAR_VULKAN_DRIVER:-system}"
		GRAPHICS_LOG="$GRAPHICS_LOG vulkan_driver=$AZAHAR_VULKAN_DRIVER"
		case "$AZAHAR_VULKAN_DRIVER" in
			system) ;;
			malisx2)
				MALISX2_DIR="${AZAHAR_MALISX2_DIR:-$LIB/malisx2}"
				case "$MALISX2_DIR" in
					/*) ;;
					*) MALISX2_DIR="$SDCARD_PATH/$MALISX2_DIR" ;;
				esac
				VULKAN_RUNNER="$MALISX2_DIR/run-with-malisx2.sh"
				if [ ! -x "$VULKAN_RUNNER" ]; then
					log "=== ABORT: Missing executable $VULKAN_RUNNER (set AZAHAR_MALISX2_DIR to the Linux driver pack) ==="
					exit 1
				fi
				;;
			*)
				log "=== ABORT: Invalid AZAHAR_VULKAN_DRIVER=$AZAHAR_VULKAN_DRIVER (expected system or malisx2) ==="
				exit 1
				;;
		esac
		;;
	*)
		log "=== ABORT: Invalid AZAHAR_GRAPHICS_API=$AZAHAR_GRAPHICS_API (expected gles or vulkan) ==="
		exit 1
		;;
esac

export SDL_VIDEODRIVER=kmsdrm
if [ "$AZAHAR_GRAPHICS_API" = vulkan ]; then
	# Vulkan WSI owns scanout. SDL only enumerates these displays.
	export SDL_KMSDRM_REQUIRE_DRM_MASTER=0
else
	export SDL_KMSDRM_REQUIRE_DRM_MASTER=1
fi
export AZAHAR_AUDIO_SINK="${AZAHAR_AUDIO_SINK:-sdl2}"
if [ "${AZAHAR_PERF_DETAIL:-0}" = 1 ]; then
	export AZAHAR_PERF=1
fi
{
	printf '\n=== Explicit startup settings ===\n'
	env | LC_ALL=C sort | sed -n '/^AZAHAR_/p; /^MALISX2_/p; /^SDL_KMSDRM_/p'
	if [ -n "$VULKAN_RUNNER" ]; then printf 'VULKAN_RUNNER=%s\n' "$VULKAN_RUNNER"; fi
} >> "$LOG_FILE"
DIAGNOSTICS="$SDCARD_PATH/system/bin/azahar-diagnostics"
if [ "${AZAHAR_PERF_DETAIL:-0}" = 1 ] && [ -x "$DIAGNOSTICS" ]; then
	"$DIAGNOSTICS" > "${LOG_FILE%.log}-hardware-before.txt" 2>&1
fi
# Azahar rotates its own log on startup. Archive it before another attempt.
CORE_DIR="$XDG_DATA_HOME/azahar-emu"
if [ -d "$DIR/user" ]; then CORE_DIR="$DIR/user"; fi
CORE_LOG="$CORE_DIR/log/azahar_log.txt"
if [ -f "$CORE_LOG" ]; then
	cp "$CORE_LOG" "${LOG_FILE%.log}-core-before.txt" >> "$LOG_FILE" 2>&1
fi
{
	printf '\n=== Vulkan cache load markers before launch ===\n'
	for marker in "$CORE_DIR"/shaders/vulkan/pipeline/*-loading.flag; do
		[ -f "$marker" ] || continue
		ls -l "$marker"
	done
} >> "$LOG_FILE" 2>&1
log "=== STEP 7: Launching azahar (video=$SDL_VIDEODRIVER audio=$AZAHAR_AUDIO_SINK $GRAPHICS_LOG) ==="
for clients in /sys/kernel/debug/dri/*/clients; do
	if [ -r "$clients" ]; then
		printf '\n%s\n' "$clients" >> "$LOG_FILE"
		cat "$clients" >> "$LOG_FILE" 2>&1
	fi
done
if [ -n "$VULKAN_RUNNER" ]; then
	(
		unset VK_DRIVER_FILES VK_ICD_FILENAMES
		exec "$VULKAN_RUNNER" -- env "LD_PRELOAD=$LIB/libhookazahar.so" "$AZAHAR_BIN" "$GAME"
	) >> "$LOG_FILE" 2>&1
else
	LD_PRELOAD="$LIB/libhookazahar.so" "$AZAHAR_BIN" "$GAME" >> "$LOG_FILE" 2>&1
fi
result=$?
if [ -f "$CORE_LOG" ]; then
	cp "$CORE_LOG" "${LOG_FILE%.log}-core.txt" >> "$LOG_FILE" 2>&1
fi
if [ "${AZAHAR_PERF_DETAIL:-0}" = 1 ] && [ -x "$DIAGNOSTICS" ]; then
	"$DIAGNOSTICS" > "${LOG_FILE%.log}-hardware-after.txt" 2>&1
fi
log "=== STEP 8: EXIT_CODE=$result ==="
exit "$result"
