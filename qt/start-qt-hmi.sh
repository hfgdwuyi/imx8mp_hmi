#!/bin/sh
# Prefer HDMI 1920x1080, fall back to the current mode after ~10s.
# Use Weston kiosk-shell so no desktop panel/toolbar is drawn.
# Qt scales the 1920x1080 design to the real output size.
set -u

HDMI=""
for c in /sys/class/drm/card*-HDMI-A-1; do
    [ -e "$c/status" ] && HDMI="$c" && break
done
[ -n "$HDMI" ] || HDMI=/sys/class/drm/card1-HDMI-A-1

log() { echo "mr-hmi-qt: $*"; logger -t mr-hmi-qt "$*"; }

has_1080p() { grep -q '^1920x1080' "$HDMI/modes" 2>/dev/null; }

# Prefer 1080p, but don't leave the panel black if EDID only offers 800x600.
n=0
while ! has_1080p && [ "$n" -lt 5 ]; do
    n=$((n + 1))
    sleep 2
done
if has_1080p; then
    log "HDMI 1920x1080 detected; starting Qt/Wayland"
else
    bytes=$(wc -c < "$HDMI/edid" 2>/dev/null || echo 0)
    log "HDMI 1920x1080 not available (EDID ${bytes} bytes); using current mode"
fi

export XDG_RUNTIME_DIR=/run/user/0
mkdir -p "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR" 2>/dev/null || true

if ! pgrep -x weston >/dev/null 2>&1; then
    rm -f "$XDG_RUNTIME_DIR/wayland-0"
    chvt 7 2>/dev/null || true
    /usr/bin/weston --backend=drm-backend.so --tty=7 --socket=wayland-0 \
        --idle-time=0 --shell=kiosk-shell.so --log=/tmp/weston_qt.log >/tmp/weston_qt.out 2>&1 &
    sleep 2
fi

export WAYLAND_DISPLAY=wayland-0
export QT_QPA_PLATFORM=wayland
exec /opt/mr-hmi/qt/mr-hmi-qt --screen scan
