#!/bin/bash

# Builds the plugin and runs it in compiz on a throwaway Xvfb display, with
# software OpenGL, so it can be tried without touching the real session.
set -euo pipefail
cd "$(dirname "$0")"

usage() {
  cat << 'EOF'
Usage: ./dev.sh <command> [args]

  build               configure if needed, then build build/libvista.so
  test                build, then run the unit tests
  install             build, then install to ~/.compiz-1 for the real
                      session
  start               stop, build, then start Xvfb, compiz with vista, and
                      a few test windows
  settings            open Vista in CCSM with the test session's settings
  stop                stop everything start started
  shot [file]         screenshot the display (default build/run/shot.png)
  key <keys...>       send keys with xdotool, e.g. key super+shift+o
  log                 print compiz's log
  run <command...>    run a command on the test display

The display is :9 unless VISTA_DISPLAY is set, at 1920x1080 unless
VISTA_SIZE is. VISTA_WALLPAPER picks the wallpaper image, and
VISTA_PLUGINS adds compiz plugins before vista, e.g. VISTA_PLUGINS=blur,
and VISTA_PLUGINS_AFTER after it (wrapping its drawing). VISTA_SETTINGS
names a GSettings keyfile to start from, with groups like
[org/compiz/profiles/Default/plugins/blur]. VISTA_DESKTOP=1 adds a desktop
window under everything, as file managers draw the wallpaper with.
EOF
}

display=${VISTA_DISPLAY:-:9}
size=${VISTA_SIZE:-1920x1080}
run_dir=build/run
test_env=(env
  "DISPLAY=$display"
  "XDG_CONFIG_HOME=$PWD/$run_dir/config"
  GSETTINGS_BACKEND=keyfile
  "GSETTINGS_SCHEMA_DIR=$PWD/build/generated/glib-2.0/schemas"
  "COMPIZ_METADATA_PATH=$PWD/build/generated"
  "COMPIZ_PLUGIN_DIR=$PWD/build")

# Xvfb has no GPU; the NVIDIA EGL vendor crashes it, so force Mesa.
export __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json
export __GLX_VENDOR_LIBRARY_NAME=mesa
export LIBGL_ALWAYS_SOFTWARE=1

build() {
  if [[ ! -f build/CMakeCache.txt ]]; then
    cmake -S . -B build -Wno-author > /dev/null
  fi
  cmake --build build
}

# Starts a command in its own session, so it outlives this script.
spawn() {
  local name=$1
  shift
  local token
  read -r token < /proc/sys/kernel/random/uuid
  VISTA_TEST_ID=$token setsid "$@" > "$run_dir/$name.log" 2>&1 < /dev/null &
  echo "$! $token" >> "$run_dir/pids"
}

stop() {
  [[ -f $run_dir/pids ]] || return 0
  # Only stop processes carrying the original launch token. Signal via
  # pidfds so even a PID recycled after the check can't hit a new process.
  python3 - "$run_dir/pids" << 'PY'
import os, select, signal, sys, time
from pathlib import Path

pending = set()
for line in reversed(Path(sys.argv[1]).read_text().splitlines()):
    fields = line.split()
    if len(fields) != 2 or not fields[0].isdigit():
        continue
    pid, token = fields
    try:
        fd = os.pidfd_open(int(pid))
        env = Path(f'/proc/{pid}/environ').read_bytes().split(b'\0')
        if f'VISTA_TEST_ID={token}'.encode() in env:
            signal.pidfd_send_signal(fd, signal.SIGTERM)
            pending.add(fd)
    except (FileNotFoundError, ProcessLookupError, PermissionError):
        continue

deadline = time.monotonic() + 5
while pending and (remaining := deadline - time.monotonic()) > 0:
    exited, _, _ = select.select(list(pending), [], [], remaining)
    pending.difference_update(exited)
for fd in pending:
    try:
        signal.pidfd_send_signal(fd, signal.SIGKILL)
    except ProcessLookupError:
        pass
PY
  rm -f "$run_dir/pids"
}

wait_for() {
  local tries=50
  until "$@" > /dev/null 2>&1; do
    ((--tries)) || { echo "timed out waiting for: $*" >&2; return 1; }
    sleep 0.1
  done
}

wallpaper() {
  local image=${VISTA_WALLPAPER:-}
  if [[ -z $image ]]; then
    image=$(find /usr/share/backgrounds -name '*.jpg' -o -name '*.png' 2> /dev/null | sort | head -1)
  fi
  if [[ -n $image ]]; then
    feh --no-fehbg --bg-fill "$image"
  else
    xsetroot -solid '#3a5f8a'
  fi
}

# A full-screen window of the desktop type, striped so anything left over
# from earlier frames on top of it stands out.
desktop_window() {
  cat > "$run_dir/desktop.py" << 'PY'
import tkinter as tk
root = tk.Tk()
root.attributes('-type', 'desktop')
w, h = root.winfo_screenwidth(), root.winfo_screenheight()
root.geometry(f'{w}x{h}+0+0')
canvas = tk.Canvas(root, width=w, height=h, highlightthickness=0)
canvas.pack()
for i, x in enumerate(range(0, w, 80)):
    canvas.create_rectangle(x, 0, x + 80, h, width=0,
                            fill=('#2d4f6e', '#38607f')[i % 2])
root.mainloop()
PY
  spawn desktop python3 "$run_dir/desktop.py"
  sleep 1
}

start() {
  stop
  build
  mkdir -p "$run_dir"

  # xdpyinfo alone can succeed against an existing server if Xvfb failed.
  # Wait for our server to report its display before starting compiz.
  local ready=$run_dir/display
  spawn xvfb Xvfb "$display" -displayfd 3 -screen 0 "${size}x24" -nolisten tcp 3> "$ready"
  if ! wait_for grep -Fxq "${display#:}" "$ready"; then
    cat "$run_dir/xvfb.log" >&2
    stop
    return 1
  fi
  export DISPLAY=$display

  # Compiz still adds the distro's default plugins, ccp among them. A fresh
  # keyfile keeps ccp from reading or writing the real settings.
  local settings=$PWD/$run_dir/config/glib-2.0/settings
  rm -rf "$settings"
  mkdir -p "$settings"
  if [[ -n ${VISTA_SETTINGS:-} ]]; then
    cp "$VISTA_SETTINGS" "$settings/keyfile"
  fi
  spawn compiz "${test_env[@]}" compiz --replace --no-auto-add-ccp composite opengl move place \
    ${VISTA_PLUGINS:-} vista ${VISTA_PLUGINS_AFTER:-}
  wait_for xprop -root _NET_SUPPORTING_WM_CHECK
  wait_for grep -q 'Starting plugin: vista' "$run_dir/compiz.log"
  # Set once compiz runs; a wallpaper set before it starts isn't shown.
  wallpaper
  if [[ -n ${VISTA_DESKTOP:-} ]]; then
    desktop_window
  fi

  spawn xterm1 xterm -geometry 100x30+40+40 -title 'Terminal one'
  spawn xterm2 xterm -geometry 80x40+900+120 -title 'Terminal two'
  spawn xterm3 xterm -geometry 120x20+300+600 -title 'Terminal three'
  spawn xeyes xeyes -geometry 300x200+1500+700
  spawn xterm4 xterm -iconic -geometry 90x25+600+300 -title 'Minimized terminal'
  echo "running on $display"
}

case ${1:-} in
  build) build ;;
  test)
    build
    ctest --test-dir build --output-on-failure
    ;;
  install)
    build
    cmake --install build
    echo "Untick and tick Vista in CCSM to load the new build."
    echo "If the update adds options, also restart Compiz and CCSM."
    ;;
  start) start ;;
  stop) stop ;;
  settings) "${test_env[@]}" dbus-run-session -- ccsm -p vista ;;
  shot)
    file=${2:-$run_dir/shot.png}
    DISPLAY=$display import -window root "$file"
    echo "$file"
    ;;
  key)
    shift
    DISPLAY=$display xdotool key "$@"
    ;;
  log) cat "$run_dir/compiz.log" ;;
  run)
    shift
    DISPLAY=$display "$@"
    ;;
  *)
    usage
    exit 1
    ;;
esac
