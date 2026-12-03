#!/bin/sh
# Wait for HDMI 1920x1080, then start Weston + Qt fullscreen.
# No Python fallback: if EDID is missing, wait and log instead of
# starting a wrong-size UI.
set -u

HDMI=""
for c in /sys/class/drm/card*-HDMI-A-1; do
    [ -e "$c/status" ] && HDMI="$c" && break
done
[ -n "$HDMI" ] || HDMI=/sys/class/drm/card1-HDMI-A-1

log() { echo "mr-hmi-qt: $*"; logger -t mr-hmi-qt "$*"; }

n=0
while ! grep -q '^1920x1080' "$HDMI/modes" 2>/dev/null; do
    n=$((n + 1))
    if [ $((n % 15)) -eq 0 ]; then
        bytes=$(wc -c < "$HDMI/edid" 2>/dev/null || echo 0)
        log "waiting for HDMI 1920x1080 (EDID ${bytes} bytes)"
    fi
    sleep 2
done

log "HDMI 1920x1080 detected; starting Qt/Wayland"

export XDG_RUNTIME_DIR=/run/user/0
mkdir -p "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR" 2>/dev/null || true

if ! pgrep -x weston >/dev/null 2>&1; then
    rm -f "$XDG_RUNTIME_DIR/wayland-0"
    chvt 7 2>/dev/null || true
    /usr/bin/weston --backend=drm-backend.so --tty=7 --socket=wayland-0 \
        --idle-time=0 --log=/tmp/weston_qt.log >/tmp/weston_qt.out 2>&1 &
    sleep 2
fi

export WAYLAND_DISPLAY=wayland-0
export QT_QPA_PLATFORM=wayland
exec /opt/mr-hmi/qt/mr-hmi-qt --screen scan
