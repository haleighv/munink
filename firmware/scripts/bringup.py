#!/usr/bin/env python3
"""munink rev A bring-up: flash the bring-up firmware and test a board in
stages, adding one thing at a time.

    0  Before power       meter checks you type in (or skip)
    1  USB only           flash, MCU, eFuses, I2C, charger, sensors, panel switch
    2  + battery          battery path, gauge, charging, alerts, runs on battery
    3  + panel            panel refresh and test patterns
    4  + LED harness      headlight colors
    5  Buttons            power button, hardware off
    6  Sleep current      deep sleep on battery, timer wake

Each stage tells you what to connect first. Test IDs match docs/TESTING.md.
Results print as they go and are saved to
firmware/factory/bringup/<mac>-<date>-<time>.txt (gitignored).

Usage (from firmware/, in the ESP-IDF environment, monitor closed):
    python scripts/bringup.py                  all stages, flashes first
    python scripts/bringup.py --stages 3-6     pick up where you left off
    python scripts/bringup.py --no-flash       bring-up firmware already on it
    python scripts/bringup.py --cell-mah 500   charge current = min(300, C/2)

Needs pyserial and esptool, both in the ESP-IDF Python environment.
Ctrl+C stops and still saves the report.
"""
import argparse
import datetime
import os
import re
import subprocess
import sys
import time

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("pyserial missing: run this inside the ESP-IDF environment")

HERE = os.path.dirname(os.path.abspath(__file__))
FW = os.path.dirname(HERE)
BRINGUP = os.path.join(FW, "bringup")
VID, PID = 0x303A, 0x1001          # ESP32-C6 USB Serial/JTAG
RST_DEEPSLEEP = 8                  # esp_reset_reason_t
RST_NAMES = {0: "unknown", 1: "power-on", 2: "reset pin", 3: "software", 4: "panic",
             5: "interrupt watchdog", 6: "task watchdog", 7: "watchdog", 8: "deep sleep",
             9: "brownout", 10: "sdio", 11: "usb", 12: "jtag", 13: "efuse", 14: "power glitch",
             15: "cpu lockup"}

# --------------------------------------------------------------------------
# Output and results
# --------------------------------------------------------------------------

USE_COLOR = sys.stdout.isatty()
def c(code, s): return f"\033[{code}m{s}\033[0m" if USE_COLOR else s
GREEN, RED, YELLOW, BOLD, DIM = "32", "31", "33", "1", "2"

results = []        # (stage, id, status, detail)
stage_name = ""


def rec(tid, status, detail):
    results.append((stage_name, tid, status, detail))
    col = {"PASS": GREEN, "FAIL": RED, "SKIP": DIM}.get(status, YELLOW)
    print(f"  {c(col, status):<15} {tid:<5} {detail}")


def heading(n, title, connect=None):
    global stage_name
    stage_name = f"{n} {title}"
    print("\n" + c(BOLD, f"=== Stage {n}: {title} ==="))
    if connect:
        print(c(YELLOW, "Connect: ") + connect)


def ask(prompt):
    return input(c(BOLD, "  > ") + prompt + " ").strip()


def enter(prompt):
    ask(prompt + " [Enter]")


def yesno(tid, question):
    while True:
        a = ask(question + " [y/n/s=skip]").lower()
        if a in ("y", "n", "s"):
            break
    if a == "s":
        rec(tid, "SKIP", question)
    else:
        rec(tid, "PASS" if a == "y" else "FAIL", question)
    return a == "y"


def measure(tid, what, lo, hi, unit):
    """Ask for a meter reading. Blank skips."""
    a = ask(f"{what} ({lo} to {hi} {unit}, blank to skip):")
    if not a:
        rec(tid, "SKIP", what)
        return None
    try:
        v = float(a)
    except ValueError:
        rec(tid, "SKIP", f"{what}: not a number ({a})")
        return None
    rec(tid, "PASS" if lo <= v <= hi else "FAIL", f"{what} = {v:g} {unit}")
    return v


# --------------------------------------------------------------------------
# The board
# --------------------------------------------------------------------------

def find_port(timeout=30, quiet=False):
    t0 = time.time()
    shown = False
    while time.time() - t0 < timeout:
        for p in serial.tools.list_ports.comports():
            if p.vid == VID and p.pid == PID:
                return p.device
        if not shown and not quiet:
            print(c(DIM, "  waiting for the board's USB port..."))
            shown = True
        time.sleep(0.5)
    return None


class Board:
    def __init__(self, port):
        self.port = port
        self.ser = None

    def open(self, timeout=30):
        port = self.port or find_port(timeout)
        if port is None:
            raise RuntimeError("no ESP32-C6 USB port found")
        self.port = port
        s = serial.Serial()
        s.port = port
        s.baudrate = 115200
        s.timeout = 0.1
        # DTR and RTS low before opening: on the C6's USB port, RTS high
        # with DTR low resets the chip. Reopening must not reset it.
        s.dtr = False
        s.rts = False
        for _ in range(20):
            try:
                s.open()
                break
            except serial.SerialException:
                time.sleep(0.5)
        else:
            raise RuntimeError(f"couldn't open {port}")
        self.ser = s
        time.sleep(0.3)
        self.ser.reset_input_buffer()
        self.cmd("", timeout=3)         # sync on the prompt

    def close(self):
        if self.ser:
            try:
                self.ser.close()
            except Exception:
                pass
        self.ser = None

    def reconnect(self, timeout=60):
        self.close()
        time.sleep(1.0)
        self.port = find_port(timeout)
        if self.port is None:
            raise RuntimeError("board didn't come back on USB")
        self.open()

    def cmd(self, line, timeout=10):
        """Send a command, return its output (up to '@@END')."""
        self.ser.write((line + "\n").encode())
        out = b""
        t0 = time.time()
        while time.time() - t0 < timeout:
            out += self.ser.read(256)
            if b"@@END" in out:
                # read to the end of that line
                while not out.rstrip().endswith(b"revA>") and time.time() - t0 < timeout:
                    more = self.ser.read(64)
                    if not more:
                        break
                    out += more
                break
        text = out.decode(errors="replace")
        if "@@END" not in text:
            raise TimeoutError(f"no answer to '{line}'")
        return text

    def run(self, line, timeout=10):
        """Run a command and record its RESULT lines. Returns the output."""
        text = self.cmd(line, timeout)
        for m in re.finditer(r"^RESULT (\S+) (PASS|FAIL|INFO) (.*)$", text, re.M):
            rec(m.group(1), m.group(2), m.group(3).strip())
        return text

    def kv(self, line, tag, timeout=10):
        """Run a command and parse its '<TAG>LINE k=v ...' line."""
        text = self.cmd(line, timeout)
        m = re.search(rf"^{tag}LINE (.*)$", text, re.M)
        if not m:
            return {}
        return dict(x.split("=", 1) for x in m.group(1).split())


def esptool(*args):
    cmd = [sys.executable, "-m", "esptool", "--chip", "esp32c6", *args]
    return subprocess.run(cmd, capture_output=True, text=True)


# --------------------------------------------------------------------------
# Stages
# --------------------------------------------------------------------------

def stage0(b, a):
    heading(0, "Before power", "nothing yet. Board bare, on the bench. Bench supply for the rail checks.")
    yesno("P1", "Resistance to GND (TP6) on TP1 to TP5 all above about 1 kOhm?")
    print(c(DIM, "  Bench supply 5.0 V, 200 mA limit, on J1 V and G. Read with a meter:"))
    measure("P2i", "Supply current, unflashed", 0, 50, "mA")
    measure("P2", "TP1 VBUS", 4.75, 5.25, "V")
    measure("P3", "TP2 VSYS", 4.3, 4.7, "V")
    measure("P4", "TP4 3V3", 3.27, 3.33, "V")
    measure("P5o", "TP5 3V3_EPD (panel switch off)", 0, 0.1, "V")
    measure("U5", "TP11 ESP_EN", 3.0, 3.4, "V")


def stage1(b, a):
    heading(1, "USB only",
            "USB pigtail to J2 (or the laptop through a USB meter). No battery, no panel, no LEDs.")
    enter("Plugged in?")
    if a.flash:
        if not flash(b):
            return False
    b.open()
    info = b.kv("info", "INFO")
    if not info:
        rec("U1", "FAIL", "no answer from the bring-up firmware")
        return False
    a.mac = info.get("mac", "unknown")
    rec("U1", "PASS", f"USB console on {b.port}")
    rec("U2", "INFO", f"Wi-Fi MAC {a.mac}")
    efuse_check(b)

    b.run("pins")
    b.run("scan")
    b.run("identity")
    b.run("i2c stress", timeout=20)

    b.cmd("charger watchdog off")
    chg = b.kv("charger", "CHG")
    if chg:
        ok = chg.get("pg") == "1"
        rec("C1", "PASS" if ok else "FAIL",
            f"charger, no battery: input good={chg.get('pg')} (want 1), charge state={chg.get('chg')}, "
            f"stat1={chg.get('stat1')} flag0={chg.get('flag0')}, watchdog off={chg.get('wd_off')}")
        rec("C2", "INFO", "NTC: check TS bits in stat1 against the datasheet (not decoded)")

    b.run("temperature")
    b.run("temperature alert")
    b.run("temperature restore")
    b.run("accelerometer")
    b.run("accelerometer selftest", timeout=15)

    rec("P7", "INFO", "panel switch is tested in stage 2, with the battery: on USB alone, "
                      "rev A browns out when the panel supply turns on")

    b.cmd("edges clear")
    enter("Press and release SW1 BOOT once, then")
    e = b.kv("edges", "EDGE")
    n = int(e.get("io9", 0))
    rec("L5", "PASS" if n >= 2 else "FAIL", f"BOOT button: {n} edges on IO9 (want 2+)")

    uart_test(b)
    return True


def panel_switch(b, tid, note):
    """Turn the panel supply on and off. Inrush into the panel-side caps
    can dip 3V3 and reset the chip; if the board drops off USB, reconnect
    and report why it reset."""
    try:
        b.cmd("panel power on", timeout=3)
    except (TimeoutError, serial.SerialException, OSError):
        print(c(RED, "  the board dropped off USB when the panel supply turned on"))
        b.reconnect()
        r = int(b.kv("info", "INFO").get("reset", -1))
        rec(tid, "FAIL", f"board reset at panel power-on ({note}): reset reason {r} "
                         f"({RST_NAMES.get(r, '?')}). See 07-epaper.md, Risks: CT capacitor on U8")
        b.cmd("charger watchdog off")
        return False
    rec(tid + "r", "PASS", f"board stayed up at panel power-on ({note})")
    measure(tid, "Panel switch on: TP5", 3.2, 3.4, "V")
    b.cmd("panel power off")
    measure("E8" if tid == "P7" else tid + "o", "Panel switch off: TP5", 0, 0.1, "V")
    return True


def flash(b):
    bins = find_bins()
    if bins is None:
        rec("F0", "FAIL", "no bring-up binaries: build firmware/bringup with idf.py build")
        return False
    port = find_port()
    if port is None:
        rec("F0", "FAIL", "no ESP32-C6 USB port")
        return False
    print(c(DIM, f"  flashing the bring-up firmware on {port}..."))
    r = esptool("--port", port, "-b", "460800", "--before", "default-reset", "--after", "hard-reset",
                "write-flash", "--flash-mode", "dio", "--flash-size", "4MB",
                "0x0", bins["bootloader"], "0x10000", bins["partition-table"],
                "0x17000", bins["ota_data_initial"], "0x20000", bins["app"])
    if r.returncode != 0:
        print(r.stdout[-1500:], r.stderr[-1500:])
        rec("F0", "FAIL", "flashing failed (monitor still open?)")
        return False
    rec("F0", "PASS", "bring-up firmware flashed")
    time.sleep(2.0)
    return True


def find_bins():
    for base in (os.path.join(BRINGUP, "build"), os.path.join(BRINGUP, "prebuilt")):
        cand = {
            "bootloader": os.path.join(base, "bootloader", "bootloader.bin"),
            "partition-table": os.path.join(base, "partition_table", "partition-table.bin"),
            "ota_data_initial": os.path.join(base, "ota_data_initial.bin"),
            "app": os.path.join(base, "munink_bringup.bin"),
        }
        flat = {k: os.path.join(base, os.path.basename(v)) for k, v in cand.items()}
        for d in (cand, flat):
            if all(os.path.isfile(v) for v in d.values()):
                return d
    return None


def efuse_check(b):
    # espefuse needs the port to itself, and resets the chip into download
    # mode; esptool's hard reset afterwards boots the app again
    b.close()
    port = find_port()
    r = subprocess.run([sys.executable, "-m", "espefuse", "--port", port, "--chip", "esp32c6", "summary"],
                       capture_output=True, text=True)
    out = r.stdout
    checks = {
        "SECURE_BOOT_EN": r"SECURE_BOOT_EN \(BLOCK0\).*= False",
        "SPI_BOOT_CRYPT_CNT": r"SPI_BOOT_CRYPT_CNT \(BLOCK0\).*= Disable",
        "DIS_DOWNLOAD_MODE": r"DIS_DOWNLOAD_MODE \(BLOCK0\).*= False",
        "DIS_USB_SERIAL_JTAG": r"DIS_USB_SERIAL_JTAG \(BLOCK0\).*= False",
    }
    if r.returncode != 0 or "EFUSE_NAME" not in out:
        rec("U3", "SKIP", "espefuse didn't run; check by hand: python -m espefuse --port <p> summary")
    else:
        bad = [k for k, pat in checks.items() if not re.search(pat, out)]
        rec("U3", "PASS" if not bad else "FAIL",
            "no security eFuses burned" if not bad else "check: " + ", ".join(bad))
    esptool("--port", port, "--after", "hard-reset", "read-mac")
    time.sleep(2.0)
    b.reconnect()


def uart_test(b):
    p = ask("USB-serial adapter on TP9 (TX) / TP10 (RX)? Its port (e.g. /dev/cu.usbserial-0001), blank to skip:")
    if not p:
        rec("U4", "SKIP", "UART on TP9 / TP10")
        return
    try:
        u = serial.Serial(p, 115200, timeout=0.5)
    except serial.SerialException as e:
        rec("U4", "SKIP", f"couldn't open {p}: {e}")
        return
    u.reset_input_buffer()
    b.cmd("uart send")
    got = u.read(64).decode(errors="replace")
    rec("U4a", "PASS" if "munink-uart-ok" in got else "FAIL", f"board TX on TP9: read {got.strip()!r}")
    u.write(b"hello-tp10\r\n")
    time.sleep(0.2)
    rx = b.kv("uart receive", "UART").get("rx", "")
    rec("U4b", "PASS" if "hello-tp10" in rx else "FAIL", f"board RX on TP10: got {rx!r}")
    u.close()


def stage2(b, a):
    heading(2, "Battery",
            "the test cell into J3, USB still in. METER THE PLUG FIRST: the wire that meets pad 1 must read +.")
    if not yesno("B6", "Cell polarity checked (red/+ on J3 pad 1)?"):
        print(c(RED, "  Not plugging in an unchecked cell. Skipping the battery stages."))
        return False
    enter("Cell plugged in?")
    time.sleep(1.0)
    b.cmd("charger watchdog off")
    b.cmd("gauge quickstart")
    time.sleep(1.5)
    g = b.kv("gauge", "GAUGE")
    mv = int(g.get("mv", 0))
    rec("B1a", "PASS" if 3000 <= mv <= 4300 else "FAIL", f"gauge VCELL {mv} mV (3000 to 4300)")
    # Compare with charging paused: charge current through the cell lead
    # and the meter's own error can add tens of mV otherwise
    b.cmd("charger off")
    time.sleep(1.5)
    mv = int(b.kv("gauge", "GAUGE").get("mv", mv))
    v = ask(f"Charging paused. Meter on TP3 VBAT in mV (gauge says {mv}; blank to skip):")
    if v:
        try:
            d = abs(float(v) - mv)
            rec("B1", "PASS" if d <= 25 else "FAIL", f"gauge vs meter: {mv} vs {float(v):g} mV, diff {d:g} (25 max)")
        except ValueError:
            rec("B1", "SKIP", "not a number")
    else:
        rec("B1", "SKIP", "gauge vs meter")
    b.cmd("charger on")
    rec("B2", "INFO", f"state of charge {g.get('soc', '?')} %")

    ichg = min(300, a.cell_mah // 2) if a.cell_mah else 100
    b.cmd(f"charger current {ichg}")
    time.sleep(1.0)
    chg = b.kv("charger", "CHG")
    state = chg.get("chg", "?")
    names = {"0": "not charging", "1": "constant current", "2": "constant voltage", "3": "done"}
    rec("C3", "PASS" if state in ("1", "2", "3") else "FAIL",
        f"charging at {chg.get('ichg_ma')} mA set: {names.get(state, state)}")
    measure("C3i", f"Current into the cell (meter in the battery lead), expect about {ichg}",
            round(ichg * 0.8), round(ichg * 1.2), "mA")

    b.run(f"gauge alert {mv + 200}", timeout=5)
    b.run("gauge clear")

    # Runs on battery, and the charger sees the plug
    before = b.kv("info", "INFO")
    b.cmd("edges clear")
    b.close()
    enter("Unplug USB. Wait about 5 s (the board keeps running on the cell). Plug USB back in, then")
    t_off = time.time()
    b.reconnect()
    after = b.kv("info", "INFO")
    # Opening the port on a Mac resets the chip, so uptime restarts. The
    # power token (RTC memory) only changes if the chip really lost power.
    t0, t1 = before.get("token"), after.get("token")
    same = t0 is not None and t0 == t1
    rec("P8", "PASS" if same else "FAIL",
        "kept running on battery" + (" (power token unchanged)" if same else f": power token {t0} -> {t1}, it lost power"))
    e = b.kv("edges", "EDGE")
    n = int(e.get("io1", 0))
    rec("C4", "PASS" if n >= 1 else "INFO",
        f"CHG_INT edges over the unplug and replug: {n}" + ("" if n else " (interrupts may be masked by default)"))
    if panel_switch(b, "P7", "with battery"):
        b.run("panel test", timeout=15)
    return True


def stage3(b, a):
    heading(3, "Panel",
            "POWER OFF FIRST: unplug USB, then the battery. Latch up, ribbon in with its contacts toward the "
            "board, pin 1 at the silk '1', latch down. Battery back in, then USB.")
    b.close()
    enter("Panel connected and power back on?")
    b.reconnect()
    b.cmd("charger watchdog off")
    patterns = [("white", "E4a", "Whole panel white, no specks?"),
                ("black", "E4b", "Whole panel black, no missing rows or columns?"),
                ("checker", "E4c", "Even checkerboard, no stuck lines?"),
                ("border", "E4d", "1-pixel black border reaching all four edges?"),
                ("stripes", "E4e", "Fine horizontal stripes, even across the panel?")]
    for pat, tid, q in patterns:
        print(c(DIM, f"  refreshing: {pat}..."))
        try:
            b.run(f"panel fill {pat}", timeout=20)
        except (TimeoutError, serial.SerialException, OSError):
            b.reconnect()
            r = int(b.kv("info", "INFO").get("reset", -1))
            rec("E3", "FAIL", f"board reset during the {pat} refresh: reason {r} ({RST_NAMES.get(r, '?')})")
            b.cmd("charger watchdog off")
            continue
        yesno(tid, q)
    measure("E8b", "TP5 after the refresh (panel switched off)", 0, 0.1, "V")
    print(c(DIM, "  Scope checks, board 1 only: C20 VGH about +20 V, C22 VGL about -20 V during a refresh (E6), "
                 "TP4 above 3.0 V at panel turn-on (E7)."))
    return True


def stage4(b, a):
    heading(4, "LED harness",
            "POWER OFF FIRST: unplug USB, then the battery. Plug the LED test harness onto J6 "
            "(pad 1, the square pad, is A1). Battery back in, then USB.")
    b.close()
    enter("Harness connected and power back on?")
    b.reconnect()
    b.cmd("charger watchdog off")
    for col, tid, q in [("red", "L1r", "Both LEDs red, nothing else lit?"),
                        ("green", "L1g", "Both LEDs green, nothing else lit?"),
                        ("blue", "L1b", "Both LEDs blue, nothing else lit?"),
                        ("white", "L2w", "Both LEDs white-ish (all three on)?"),
                        ("off", "L2o", "Both LEDs fully off?")]:
        b.cmd(f"led {col}")
        yesno(tid, q)
    return True


def stage5(b, a):
    heading(5, "Buttons", "rear button on J7 if it's wired (SW2 on the board does the same).")
    b.cmd("edges clear")
    before = b.kv("charger", "CHG")
    enter("Press and hold SW2 (or the rear button) for about 1 s, release, then")
    after = b.kv("charger", "CHG")
    n = int(b.kv("edges", "EDGE").get("io1", 0))
    rec("C5", "INFO", f"button press: {n} CHG_INT edges; flag0 {before.get('flag0')} -> {after.get('flag0')}, "
                      f"stat1 {before.get('stat1')} -> {after.get('stat1')}")
    print(c(DIM, "  Hardware off needs the board on battery alone, so USB comes out for this one."))
    if ask("Do the 10 s hardware-off test now? [y/N]").lower() == "y":
        b.close()
        enter("Unplug USB. Hold SW2 for about 10 s, release. Check TP2 VSYS reads about 0 V, then")
        yesno("C6a", "Board turned off (TP2 about 0 V)?")
        enter("Press SW2 for about 2 s, release")
        yesno("C6b", "Board back on (TP2 about 4 V, or the 3V3 rail back)?")
        enter("Plug USB back in, then")
        b.reconnect()
        b.cmd("charger watchdog off")
    else:
        rec("C6", "SKIP", "hardware off and on")
    return True


def stage6(b, a):
    heading(6, "Sleep current",
            "meter on its uA range in series with the battery lead (the current lead fixture). "
            "Panel and LEDs can stay connected.")
    enter("Meter in the battery lead?")
    secs = 90
    print(c(DIM, f"  Putting every part in low power and the chip in deep sleep for {secs} s."))
    try:
        b.cmd(f"sleep {secs}", timeout=2)
    except TimeoutError:
        pass                                   # USB drops as it sleeps
    b.close()
    t0 = time.time()
    enter("Unplug USB now. Wait about 10 s for the reading to settle, then")
    measure("Z1", "Sleep current", 5, 40, "uA")
    left = secs - (time.time() - t0)
    if left > 0:
        print(c(DIM, f"  waiting {left:.0f} s for the timer wake..."))
        time.sleep(left + 3)
    enter("Plug USB back in, then")
    b.reconnect()
    r = int(b.kv("info", "INFO").get("reset", -1))
    rec("Z7", "PASS" if r == RST_DEEPSLEEP else "FAIL",
        f"woke from deep sleep on the timer (reset reason {r}, want {RST_DEEPSLEEP})")
    print(c(DIM, "  Wake on tap, USB plug-in and the button (Z3 to Z6) need the product firmware."))
    return True


STAGES = [stage0, stage1, stage2, stage3, stage4, stage5, stage6]


def parse_stages(s):
    out = set()
    for part in s.split(","):
        if "-" in part:
            lo, hi = part.split("-")
            out.update(range(int(lo), int(hi) + 1))
        elif part:
            out.add(int(part))
    return sorted(x for x in out if 0 <= x < len(STAGES))


def save_report(a):
    d = os.path.join(FW, "factory", "bringup")
    os.makedirs(d, exist_ok=True)
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    mac = (a.mac or "unknown").replace(":", "")
    path = os.path.join(d, f"{mac}-{stamp}.txt")
    counts = {k: sum(1 for r in results if r[2] == k) for k in ("PASS", "FAIL", "INFO", "SKIP")}
    with open(path, "w") as f:
        f.write(f"munink rev A bring-up  {stamp}\nmac {a.mac}\nport {a.port}\n")
        f.write(" ".join(f"{k} {v}" for k, v in counts.items()) + "\n\n")
        last = None
        for stg, tid, st, det in results:
            if stg != last:
                f.write(f"\n[{stg}]\n")
                last = stg
            f.write(f"{st:<5} {tid:<5} {det}\n")
    return path, counts


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", help="board's USB port (default: find it)")
    ap.add_argument("--stages", default="0-6", help="e.g. 1-3 or 0,1,6 (default 0-6)")
    ap.add_argument("--no-flash", dest="flash", action="store_false", help="don't flash the bring-up firmware")
    ap.add_argument("--cell-mah", type=int, default=0, help="cell capacity; charge test uses min(300, C/2) mA")
    a = ap.parse_args()
    a.mac = None
    stages = parse_stages(a.stages)
    if a.cell_mah == 0 and 2 in stages:
        v = input("Test cell capacity in mAh (sets the charge test current; blank = 100 mA test): ").strip()
        a.cell_mah = int(v) if v.isdigit() else 0

    b = Board(a.port)
    try:
        for n in stages:
            if n > 1 and b.ser is None:
                b.open()
                if a.mac is None:
                    a.mac = b.kv("info", "INFO").get("mac")
            ok = STAGES[n](b, a)
            if ok is False:
                if ask("Stage failed. Carry on anyway? [y/N]").lower() != "y":
                    break
    except KeyboardInterrupt:
        print("\nstopped")
    except (RuntimeError, TimeoutError, serial.SerialException) as e:
        print(c(RED, f"\nerror: {e}"))
    finally:
        a.port = b.port
        b.close()
        path, counts = save_report(a)
        print("\n" + c(BOLD, "Summary: ") + "  ".join(f"{k} {v}" for k, v in counts.items()))
        for stg, tid, st, det in results:
            if st == "FAIL":
                print(c(RED, f"  FAIL {tid:<5} {det}"))
        print(f"report: {os.path.relpath(path, os.getcwd())}")


if __name__ == "__main__":
    main()
