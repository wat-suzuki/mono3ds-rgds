#!/bin/sh

# disable led
led off

# additional update logic
UPDATE_PATH=$SDCARD_PATH/system/update.sh
if [ -f $UPDATE_PATH ]; then
	$UPDATE_PATH
	rm $UPDATE_PATH
fi

# Update the FIT boot logos when the BMP files on the SD card have changed.
BOOTLOGO_LOG="$SDCARD_PATH/userdata/logs/bootlogo-update.log"
mkdir -p "$(dirname "$BOOTLOGO_LOG")"
BOOTLOGO_STATUS=127
{
	echo "bootlogo update: $(date)"
	echo "SDCARD_PATH=$SDCARD_PATH"
	for tool in bootlogo dumpimage fdtget rsce_tool; do
		printf '%s=' "$tool"
		command -v "$tool" || true
	done
	for logo in bootlogo-0.bmp bootlogo-1.bmp; do
		if [ -f "$SDCARD_PATH/$logo" ]; then md5sum "$SDCARD_PATH/$logo"; else echo "missing $SDCARD_PATH/$logo"; fi
	done
	bootlogo "$SDCARD_PATH"
	BOOTLOGO_STATUS=$?
	echo "bootlogo exit status=$BOOTLOGO_STATUS"
	sync
} > "$BOOTLOGO_LOG" 2>&1
if [ "$BOOTLOGO_STATUS" -eq 0 ]; then reboot; fi

# azahar loop
EXEC_LOOP=/tmp/exec_loop
touch "$EXEC_LOOP"
AZAHAR_RGDS_SWITCH_DIR=/tmp/mono3ds-rgds-switch
if ! (umask 077 && mkdir "$AZAHAR_RGDS_SWITCH_DIR"); then
	echo "Could not create the Azahar switch directory: $AZAHAR_RGDS_SWITCH_DIR" >&2
	exit 1
fi
export AZAHAR_RGDS_SWITCH_DIR
trap 'rm -rf -- "$AZAHAR_RGDS_SWITCH_DIR"' EXIT
trap 'exit 1' HUP INT TERM

GAME=${1-}
while [ -f "$EXEC_LOOP" ]; do
	"$SDCARD_PATH/system/run.sh" "$GAME"
	result=$?
	sync
	if [ -f "$AZAHAR_RGDS_SWITCH_DIR/next" ] && [ "$result" -eq 0 ]; then
		IFS= read -r GAME < "$AZAHAR_RGDS_SWITCH_DIR/next"
	fi
	rm -f "$AZAHAR_RGDS_SWITCH_DIR/next"
	if [ ! -f "$AZAHAR_RGDS_SWITCH_DIR/result" ] &&
	   { [ -f "$AZAHAR_RGDS_SWITCH_DIR/request" ] ||
	     [ -f "$AZAHAR_RGDS_SWITCH_DIR/processing" ]; }; then
		rm -f "$AZAHAR_RGDS_SWITCH_DIR/request" "$AZAHAR_RGDS_SWITCH_DIR/processing"
		printf '%s\n' "Switch failed: Azahar exited before completing the switch" \
			> "$AZAHAR_RGDS_SWITCH_DIR/result.tmp"
		mv -f "$AZAHAR_RGDS_SWITCH_DIR/result.tmp" "$AZAHAR_RGDS_SWITCH_DIR/result"
	fi
done

# reenable led and say goodnight
led on
shutdown
