#!/usr/bin/env python3
"""
Set the binary clock to this computer's local time over USB serial.

Usage:
    tools/sync_time.py                 # auto-detect the port, sync, verify
    tools/sync_time.py --port /dev/ttyUSB0
    tools/sync_time.py --check         # only compare clock vs. computer, no change
    tools/sync_time.py --utc           # send UTC instead of local time
    tools/sync_time.py --timer 5m      # start a countdown (90, 5m, 1h30m, 5:30, 1:00:00)
    tools/sync_time.py --alarm 07:30   # ring at a clock time (HH:MM or HH:MM:SS)
    tools/sync_time.py --timer-status  # show the countdown state
    tools/sync_time.py --cancel-timer  # cancel the countdown / stop the alarm

When a timer ends the matrix shows an animation for 30 s (any button press
stops it). The timer options do not change the clock's time.

The clock keeps hours/minutes/seconds only, in its own timezone, so the
computer's local time zone should match the clock's (Europe/Rome by default).

The port is opened with DTR/RTS released: on NodeMCU boards those lines drive
RESET and GPIO0 (the BOOT button), so a plain open would reboot the clock or
hold the button down; HUPCL is cleared too, or closing the port would reset
the board (the clock then restarts from its last 5-second save). The SET command is sent exactly on a second boundary;
the firmware applies it in the same loop pass and restarts its second tick
from that moment, so the result is accurate to a few milliseconds of USB
latency. If the clock was busy (scrolling text) the reply comes late and the
sync is repeated.

Needs pyserial: `pip install pyserial` (PlatformIO's Python already has it:
~/.platformio/penv/bin/python tools/sync_time.py).
"""
import argparse
import sys
import time

try:
    import termios   # POSIX only
except ImportError:
    termios = None

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.exit("pyserial is missing: pip install pyserial "
             "(or run with ~/.platformio/penv/bin/python)")

BAUD = 115200
# USB-UART bridges used on NodeMCU / ESP8266 boards: CP210x, CH340, FTDI
KNOWN_VIDS = {0x10C4, 0x1A86, 0x0403}
MAX_ACK_DELAY = 0.25   # seconds; slower means the clock applied the time late
ATTEMPTS = 3


def find_port():
    ports = [p for p in list_ports.comports() if p.vid in KNOWN_VIDS]
    if not ports:
        sys.exit("No ESP8266 USB serial port found; pass --port")
    if len(ports) > 1:
        print("Several candidate ports, using", ports[0].device,
              "(others:", ", ".join(p.device for p in ports[1:]) + ")")
    return ports[0].device


def open_port(device):
    s = serial.Serial()
    s.port = device
    s.baudrate = BAUD
    s.timeout = 0.05
    # The kernel raises DTR and RTS on open. pyserial then applies DTR before
    # RTS, so releasing both would pass through DTR=0/RTS=1, which is RESET.
    # Release RTS first (passing through DTR=1/RTS=0: GPIO0 low for a few ms,
    # shorter than the button debounce), then DTR.
    s.dtr = True
    s.rts = False
    s.open()
    s.dtr = False
    if termios is not None:
        # Linux drops DTR/RTS on close (HUPCL), which pulses the clock's RESET
        attrs = termios.tcgetattr(s.fd)
        attrs[2] &= ~termios.HUPCL
        termios.tcsetattr(s.fd, termios.TCSANOW, attrs)
    return s


def wait_until_idle(s, quiet=1.5, limit=12.0):
    """Opening the port can still reboot the clock (the kernel pulses DTR on
    open). Commands sent during boot are lost, so wait for the boot log to
    finish: return once the line has been silent for `quiet` seconds."""
    end = time.monotonic() + limit
    last = time.monotonic()
    rebooted = False
    while time.monotonic() < end:
        chunk = s.read(512)
        if chunk:
            last = time.monotonic()
            if b"Binary Clock" in chunk or b"Reset reason" in chunk:
                rebooted = True
        elif time.monotonic() - last >= quiet:
            break
    if rebooted:
        print("(clock rebooted when the port was opened; waited for it to start)")


def now_struct(utc):
    return time.gmtime() if utc else time.localtime()


def read_line_until(s, prefixes, timeout):
    """Return (line, arrival_time) of the first line starting with one of prefixes."""
    end = time.monotonic() + timeout
    buf = b""
    while time.monotonic() < end:
        chunk = s.read(256)
        if not chunk:
            continue
        buf += chunk
        while b"\n" in buf:
            raw, buf = buf.split(b"\n", 1)
            line = raw.decode("utf-8", "replace").strip()
            if line.startswith(prefixes):
                return line, time.time()
    return None, None


def clock_seconds(hms):
    h, m, s = (int(x) for x in hms.split(":"))
    return h * 3600 + m * 60 + s


def get_clock_offset(s, utc):
    """Seconds the clock is ahead (+) or behind (-) of the computer."""
    s.reset_input_buffer()
    s.write(b"GET\n")
    line, at = read_line_until(s, ("Current time:",), timeout=15)
    if not line:
        return None, None
    hms = line.split(":", 1)[1].strip()
    t = now_struct(utc)
    host_frac = at % 1
    host = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec
    diff = clock_seconds(hms) - host
    if diff > 43200:
        diff -= 86400
    elif diff < -43200:
        diff += 86400
    # the clock reports whole seconds; the computer was host_frac into its second
    return diff, f"clock {hms}, computer {time.strftime('%H:%M:%S', t)}.{int(host_frac * 10)}"


def sync(s, utc):
    for attempt in range(1, ATTEMPTS + 1):
        s.reset_input_buffer()
        # Wait for the next whole second, then send that second's time. The
        # target is fixed up front: sleep() may wake a hair before the boundary.
        target = int(time.time()) + 1
        while time.time() < target:
            time.sleep(max(0.0, min(0.01, target - time.time())))
        t = time.gmtime(target) if utc else time.localtime(target)
        cmd = time.strftime("SET %H:%M:%S\n", t)
        sent_at = time.time()
        s.write(cmd.encode())
        s.flush()
        line, at = read_line_until(s, ("OK", "ERROR"), timeout=15)
        if not line:
            print("No reply from the clock (wrong port, or firmware without serial commands?)")
            return False
        if line.startswith("ERROR"):
            print("Clock rejected the time:", line)
            return False
        delay = at - sent_at
        print(f"Sent {cmd.strip()}  (ack after {delay * 1000:.0f} ms)")
        if delay <= MAX_ACK_DELAY:
            return True
        print(f"Clock was busy, it applied the time late; retrying ({attempt}/{ATTEMPTS})")
        time.sleep(2)
    return False


def timer_command(s, arg):
    """Send TIMER [arg]; print and return the clock's reply."""
    s.reset_input_buffer()
    s.write(f"TIMER {arg}".strip().encode() + b"\n")
    line, _ = read_line_until(s, ("TIMER", "ERROR"), timeout=15)
    if not line:
        print("No reply from the clock (firmware without the TIMER command?)")
        return False
    if line.startswith("ERROR"):
        print("Clock rejected the timer:", line)
        return False
    words = line.split()
    if words[1] == "STARTED":
        print(f"Timer started: {fmt_duration(int(words[2]))}")
    elif words[1] == "RUNNING":
        print(f"Timer running: {fmt_duration(int(words[2]))} left of {fmt_duration(int(words[4]))}")
    elif words[1] == "RINGING":
        print("Timer finished, alarm animation is running")
    elif words[1] == "CANCELLED":
        print("Timer cancelled")
    else:
        print("No timer running")
    return True


def fmt_duration(sec):
    h, rem = divmod(sec, 3600)
    m, s = divmod(rem, 60)
    return f"{h}:{m:02d}:{s:02d}" if h else f"{m}:{s:02d}"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", help="serial port (default: auto-detect)")
    ap.add_argument("--check", action="store_true", help="only report the clock offset")
    ap.add_argument("--utc", action="store_true", help="use UTC instead of local time")
    t = ap.add_mutually_exclusive_group()
    t.add_argument("--timer", metavar="DURATION",
                   help="start a countdown: 90, 5m, 1h30m, MM:SS or HH:MM:SS")
    t.add_argument("--alarm", metavar="HH:MM",
                   help="ring at a clock time (HH:MM or HH:MM:SS), today or tomorrow")
    t.add_argument("--timer-status", action="store_true", help="show the countdown state")
    t.add_argument("--cancel-timer", action="store_true",
                   help="cancel the countdown or stop the alarm")
    args = ap.parse_args()
    timer_mode = args.timer is not None or args.alarm is not None or args.timer_status or args.cancel_timer

    device = args.port or find_port()
    print("Port:", device)
    s = open_port(device)
    wait_until_idle(s)

    if timer_mode:
        arg = (args.timer if args.timer is not None else
               f"AT {args.alarm}" if args.alarm is not None else
               "CANCEL" if args.cancel_timer else "")
        sys.exit(0 if timer_command(s, arg) else 1)

    if not args.check and not sync(s, args.utc):
        sys.exit(1)

    # The firmware scrolls the new time after a sync; GET is answered afterwards.
    diff, desc = get_clock_offset(s, args.utc)
    if diff is None:
        print("Could not read the time back (GET timed out)")
        sys.exit(1)
    print(f"{desc}  ->  offset {diff:+d} s")
    sys.exit(0 if abs(diff) <= 1 else 2)


if __name__ == "__main__":
    main()
