# Sourced by flash.sh and monitor.sh: find_port sets $port to the unit's
# USB serial port if it isn't set already (ESPPORT or a port argument).
#
# Waits up to PORT_WAIT_S for one to appear, since a unit that's asleep
# (deep sleep, ship mode, "off") has no USB device until it wakes. Picks
# the C6's own USB port (/dev/cu.usbmodem* on macOS, /dev/ttyACM* on
# Linux), so nothing has to probe ports with esptool: probing resets the
# chip, and scanning every port on the machine is slow.

PORT_WAIT_S="${PORT_WAIT_S:-20}"

list_ports() {
    ls /dev/cu.usbmodem* /dev/ttyACM* 2>/dev/null || true
}

find_port() {
    [[ -n "${port:-}" ]] && return 0
    local found waited=0
    found="$(list_ports)"
    if [[ -z "$found" ]]; then
        echo "no munink on USB yet: waiting ${PORT_WAIT_S} s (wake it: press the button or shake it)..." >&2
        while [[ -z "$found" && $waited -lt $PORT_WAIT_S ]]; do
            sleep 1
            waited=$((waited + 1))
            found="$(list_ports)"
        done
    fi
    if [[ -z "$found" ]]; then
        cat >&2 <<'MSG'
No munink on USB. Either:
  - it's asleep or off: press the button (or shake it) and run this again
  - the USB data connection is bad: the same cable, breakout and J2 plug
    that make the power flaky also carry D+ and D-
  - another program has the port (close other serial monitors)
MSG
        return 1
    fi
    port="$(echo "$found" | head -n 1)"
    if [[ $(echo "$found" | wc -l) -gt 1 ]]; then
        echo "more than one USB serial port; using $port (pass a port to pick another)" >&2
    else
        echo "port: $port" >&2
    fi
}
