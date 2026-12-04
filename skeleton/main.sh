#!/bin/sh

SDCARD_PATH=$(CDPATH= cd "$(dirname "$0")" && pwd) || exit 1
export SDCARD_PATH
export PATH="$SDCARD_PATH/system/bin:$PATH"
export LD_LIBRARY_PATH="$SDCARD_PATH/system/lib:$LD_LIBRARY_PATH"
export AZAHAR_PROFILE="${AZAHAR_PROFILE:-0}"
export AZAHAR_PRESENT_ORDER="${AZAHAR_PRESENT_ORDER:-batched}"
export AZAHAR_DRM_OVERLAY="${AZAHAR_DRM_OVERLAY:-0}"

# update
if [ -f "$SDCARD_PATH/system.zip" ]; then
	cd "$SDCARD_PATH" || exit 1
	rm -rf system
	unzip -q system.zip
	rm -f system.zip
fi

# loop
"$SDCARD_PATH/system/loop.sh"
