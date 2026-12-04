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

# Prefer 1080p; fall back to the current mode after ~16s.
n=0
while ! has_1080p && [ "$n" -lt 8 ]; do
    n=$((n + 1))
    sleep 2
done
FALLBACK=0
if has_1080p; then
    log "HDMI 1920x1080 detected; starting Qt/Wayland"
else
    FALLBACK=1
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
        --config=/opt/mr-hmi/qt/weston.ini --idle-time=0 --shell=kiosk-shell.so --log=/tmp/weston_qt.log >/tmp/weston_qt.out 2>&1 &
    sleep 2
fi

# If EDID was late, switch to 1080p as soon as it appears.
if [ "$FALLBACK" = 1 ]; then
    (
        while sleep 5; do
            if grep -q '^1920x1080' "$HDMI/modes" 2>/dev/null; then
                cur=$(modetest -p 2>/dev/null | awk '$1==39 {print $4}' | tr -d '()')
                if [ "$cur" != "1920x1080" ]; then
                    log "HDMI 1080p appeared; restarting HMI"
                    systemctl --no-block restart mr-hmi-qt
                    exit 0
                fi
            fi
        done
    ) &
fi

export WAYLAND_DISPLAY=wayland-0
export QT_QPA_PLATFORM=wayland
exec /opt/mr-hmi/qt/mr-hmi-qt --screen scan
