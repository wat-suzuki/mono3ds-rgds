#!/bin/sh
# Run one command with this malisx2 package as its Vulkan driver, for that
# process only. Nothing outside the process changes.
#
#   ./run-with-malisx2.sh [--driver DIR] -- COMMAND [ARGS...]
#   ./run-with-malisx2.sh [--driver DIR] --check
#
# --driver  the unpacked package directory (default: the directory this
#           script is in).
# --check   print what the loader is pointed at and the driverInfo the
#           library carries, then exit.
#
# malisx2 drives Arm Mali GPUs through Arm's kbase kernel driver
# (/dev/mali0): Mali-G31/G51/G52/G76, G57/G68/G77/G78/G78AE,
# G310/G510/G610/G710, G615/G715.
# It does not run on panfrost or panthor. A run proves our driver served the
# frames when the application reports a Vulkan driverInfo containing
# "malisx2" (e.g. "v1.r44p1-malisx2.0.5.0.s...").

set -eu

DRIVER=$(cd "$(dirname "$0")" && pwd)
CHECK=0
while [ $# -gt 0 ]; do
   case "$1" in
   --driver) DRIVER=$2; shift 2 ;;
   --check) CHECK=1; shift ;;
   --) shift; break ;;
   -h|--help) sed -n '2,18p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
   *) break ;;
   esac
done

ICD=$DRIVER/malisx2_icd.aarch64.json
[ -f "$ICD" ] || { echo "run-with-malisx2: no ICD manifest at $ICD" >&2; exit 1; }
LIB=$DRIVER/libvulkan_malisx2.so
[ -f "$LIB" ] || { echo "run-with-malisx2: no driver at $LIB" >&2; exit 1; }

# The packaged manifest names the install path the package was built for
# (/storage/malisx2/<version>). If the package lives somewhere else, use a
# manifest that names this copy of the library.
if ! grep -q "\"$LIB\"" "$ICD"; then
   api=$(sed -n 's/.*"api_version": *"\([^"]*\)".*/\1/p' "$ICD")
   # One file per package location, rewritten on every start, so nothing
   # piles up: the loader reads it after exec, so it cannot be deleted here.
   key=$(printf '%s' "$LIB" | cksum | cut -d' ' -f1)
   ICD=${XDG_RUNTIME_DIR:-/tmp}/malisx2_icd.$(id -u).$key.json
   cat > "$ICD" <<EOF
{
    "ICD": {
        "api_version": "$api",
        "library_arch": "64",
        "library_path": "$LIB"
    },
    "file_format_version": "1.0.1"
}
EOF
fi

# VK_DRIVER_FILES is the current name, VK_ICD_FILENAMES the older one; a
# loader honours the one it knows. Both absolute.
export VK_DRIVER_FILES="$ICD"
export VK_ICD_FILENAMES="$ICD"
unset VK_ADD_DRIVER_FILES 2>/dev/null || true

if [ "$CHECK" = 1 ]; then
   echo "VK_DRIVER_FILES=$VK_DRIVER_FILES"
   [ -e /dev/mali0 ] || echo "warning: no /dev/mali0; this kernel does not run kbase, malisx2 finds no GPU" >&2
   [ -r /sys/class/misc/mali0/device/gpuinfo ] && echo "kbase gpuinfo: $(cat /sys/class/misc/mali0/device/gpuinfo)"
   echo "driverInfo prefix: $(strings -a "$LIB" 2>/dev/null | grep -m1 'r44p1-malisx2\.' || echo '(strings not available)')"
   if command -v vulkaninfo >/dev/null 2>&1; then
      vulkaninfo --summary 2>/dev/null | grep -E 'deviceName|driverName|driverInfo' || true
   fi
   exit 0
fi

[ $# -gt 0 ] || { echo "run-with-malisx2: nothing to run after --" >&2; exit 2; }
exec "$@"
