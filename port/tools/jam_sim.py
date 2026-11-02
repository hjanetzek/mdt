#!/usr/bin/env python3
"""A simulated Native Instruments Maschine Jam (17cc:1500, HID only), for
developing and testing MicroDexed-touch's Jam support (maschine_jam.cpp,
jam_control.cpp) without the device: attached to the Linux host build
(host/build/mdt) as a virtual HID device over its control port ("vhid",
host/hosthid.h). It sends input reports 1 (buttons, encoder) and 2 (touch
strips) and keeps the LEDs MDT sets with output reports 0x80 (mono), 0x81
(RGB: scenes, pads, groups) and 0x82 (strip LEDs).

  tools/jam_sim.py [--host 127.0.0.1] [--port 5000] [-c "CMD; CMD; ..."] [--quiet]

Without -c: an interactive prompt. Commands:
  button NAME         press and release (names: see "buttons"; pads: pad0..pad63,
                      row major from the top left)
  hold NAME, release NAME
  strip N VALUE       touch strip 1..8 at VALUE 0..127, then release
  turn STEPS          the main encoder, STEPS > 0 clockwise
  wait SECONDS
  show                the pads, scene, group and strip LEDs
  expect WHAT ... [within SECONDS]
                      wait up to 2 s (or SECONDS) for the device state, else
                      exit 1 (tests):
                        pad N COLOUR | scene N COLOUR | group X COLOUR |
                        strip N LEDS | mono NAME VALUE | lit pads N |
                        mdtpage NAME (control command "page") |
                        control COMMAND KEY VALUE (a KEY=VALUE of the reply
                        to a control command, e.g. "control drums bd 1..99") |
                        jam KEY VALUE (control command "jam state": view,
                        pinned, mode, pattern, bpm, running, recording,
                        play_mode, song_step, loop_start, loop_end, first,
                        follow, track, mutes, solo; VALUE may be a range
                        LOW..HIGH)
                      COLOUR: Jam palette index (hue * 4 + level), "off" = 0,
                      "on" = not 0
  mdt COMMAND ...     a control port command to MDT, prints the reply
  shot FILE.png       a screenshot of MDT's screen (tools/screenshot.py)
  log on|off          print each report from MDT
  buttons             list the button names
  quit
"""
import argparse, os, queue, shlex, socket, subprocess, sys, threading, time

# input report 1, bits from byte 2 (nimaschinejam.h / maschine_jam.cpp)
BUTTONS = (["song"] + ["scene%d" % i for i in range(1, 9)] +
           ["step", "padmode", "clear", "duplicate", "up", "left", "right", "down", "noterepeat"] +
           ["pad%d" % i for i in range(64)] + ["group" + c for c in "abcdefgh"] +
           ["mst", "grp", "in", "cue", "browse", "macro", "level", "aux", "control", "auto",
            "perform", "variation", "lock", "tune", "swing", "shift", "play", "rec",
            "pageleft", "pageright", "tempo", "grid", "solo", "mute", "select",
            "encodertouch", "encoderpush"])
# output report 0x80
MONO = (["song", "step", "padmode", "clear", "duplicate", "up", "left", "right", "down",
         "noterepeat", "mst", "grp", "in", "-13", "cue", "-15", "browse", "macro", "level",
         "aux", "control", "auto", "perform", "variation", "lock", "tune", "swing", "shift",
         "play", "rec", "pageleft", "pageright", "tempo", "grid", "solo", "mute", "select"] +
        ["levell%d" % i for i in range(1, 9)] + ["levelr%d" % i for i in range(1, 9)])
STRIPS, STRIP_LEDS = 8, 11


class Jam:
    def __init__(self, host, port, quiet):
        self.addr = (host, port)
        self.quiet = quiet
        self.log = False
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("127.0.0.1", 0))
        self.replies = queue.Queue()
        self.lock = threading.Lock()
        self.buttons = [0] * 15
        self.encoder = 0             # 4 bit counter
        self.mono = [0] * len(MONO)
        self.rgb = [0] * 80          # 0..7 scenes, 8..71 pads, 72..79 groups
        self.strips = [0] * (STRIPS * STRIP_LEDS)
        threading.Thread(target=self.receive, daemon=True).start()

    def receive(self):
        while True:
            data, _ = self.sock.recvfrom(65536)
            text = data.decode(errors="replace")
            if text.startswith("vhid "):
                self.report(bytes.fromhex(text[5:]))
            else:
                self.replies.put(text)

    def report(self, r):
        with self.lock:
            if r[0] == 0x80:
                self.mono = list(r[1:1 + len(MONO)])
            elif r[0] == 0x81:
                self.rgb = list(r[1:81])
            elif r[0] == 0x82:
                self.strips = list(r[1:1 + STRIPS * STRIP_LEDS])
        if self.log and not self.quiet:
            print("  < %02X %s" % (r[0], r[1:].hex()))

    def control(self, command):
        self.sock.sendto(command.encode(), self.addr)
        try:
            return self.replies.get(timeout=3)
        except queue.Empty:
            sys.exit("no reply from %s:%d (host/build/mdt running?)" % self.addr)

    def attach(self):
        reply = self.control("vhid attach 17cc:1500")
        if reply != "ok":
            sys.exit("attach: " + reply)

    def detach(self):
        self.sock.sendto(b"vhid detach", self.addr)  # MDT may have quit ("mdt quit")

    def send_report(self, r):
        reply = self.control("vhid send " + bytes(r).hex())
        if reply != "ok":
            print("MDT:", reply)

    def button(self, name, on):
        i = BUTTONS.index(name)
        if on:
            self.buttons[i // 8] |= 1 << (i % 8)
        else:
            self.buttons[i // 8] &= ~(1 << (i % 8))
        self.send_report([1, self.encoder] + self.buttons)

    def turn(self, steps):
        for _ in range(abs(steps)):
            self.encoder = (self.encoder + (1 if steps > 0 else -1)) & 0x0F
            self.send_report([1, self.encoder] + self.buttons)
            time.sleep(0.02)

    def strip(self, n, value):
        def report(position):
            r = [2]
            for i in range(STRIPS):
                p = position if i == n else 0
                r += [0, 0, p & 0xFF, p >> 8, 0, 0]
            return r
        self.send_report(report(max(1, value * 8 + 4)))   # 0..127 -> 4..1020
        time.sleep(0.05)
        self.send_report(report(0))

    def strip_leds(self, n):
        leds = self.strips[n * STRIP_LEDS:(n + 1) * STRIP_LEDS]
        return sum(1 for v in leds if v)

    def show(self):
        with self.lock:
            print("scenes: " + " ".join("%3d" % v for v in self.rgb[0:8]))
            for row in range(8):
                print("pads %d: " % row + " ".join("%3d" % v for v in self.rgb[8 + row * 8:16 + row * 8]))
            print("groups: " + " ".join("%3d" % v for v in self.rgb[72:80]))
            print("strips: " + " ".join("%2d" % self.strip_leds(i) for i in range(STRIPS)))
            lit = [MONO[i] for i, v in enumerate(self.mono) if v]
            if lit:
                print("lit: " + ", ".join(lit))

    def check(self, a):
        what = a[0].lower()

        def colour(actual, expected):
            if expected == "on":
                return actual != 0
            return actual == (0 if expected == "off" else int(expected))

        with self.lock:
            if what == "pad":
                return colour(self.rgb[8 + int(a[1])], a[2])
            if what == "scene":
                return colour(self.rgb[int(a[1]) - 1], a[2])
            if what == "group":
                return colour(self.rgb[72 + "abcdefgh".index(a[1].lower())], a[2])
            if what == "strip":
                return self.strip_leds(int(a[1]) - 1) == int(a[2])
            if what == "mono":
                return self.mono[MONO.index(a[1].lower())] == int(a[2])
            if what == "lit":
                return sum(1 for v in self.rgb[8:72] if v) == int(a[2])
        if what == "mdtpage":
            return self.control("page") == a[1]
        if what in ("jam", "control"):
            if what == "control":
                a = a[1:]
                command = a[0]
            else:
                command = "jam state"
            state = dict(kv.split("=", 1) for kv in self.control(command).split() if "=" in kv)
            if ".." in a[2] and state.get(a[1], "").lstrip("-").isdigit():  # a range
                lo, hi = a[2].split("..")
                return int(lo) <= int(state[a[1]]) <= int(hi)
            return state.get(a[1]) == a[2]
        raise SystemExit("expect: unknown " + what)

    def expect(self, a, timeout=2.0):
        deadline = time.time() + timeout
        while time.time() < deadline:
            if self.check(a):
                return True
            time.sleep(0.05)
        return self.check(a)

    def run(self, line):
        for command in line.split(";"):
            words = shlex.split(command)
            if not words:
                continue
            c, a = words[0].lower(), words[1:]
            if c in ("button", "hold", "release"):
                name = a[0].lower()
                if name not in BUTTONS:
                    print("unknown button", name)
                    continue
                if c != "release":
                    self.button(name, True)
                if c == "button":
                    time.sleep(0.05)
                if c != "hold":
                    self.button(name, False)
            elif c == "strip":
                self.strip(int(a[0]) - 1, int(a[1]))
            elif c == "turn":
                self.turn(int(a[0]))
            elif c == "wait":
                time.sleep(float(a[0]))
            elif c == "show":
                self.show()
            elif c == "expect":
                timeout = 2.0
                if len(a) > 2 and a[-2] == "within":
                    timeout, a = float(a[-1]), a[:-2]
                if not self.expect(a, timeout):
                    self.show()
                    sys.exit("FAILED: expect " + " ".join(a))
                if not self.quiet:
                    print("ok: expect " + " ".join(a))
            elif c == "mdt":
                reply = self.control(" ".join(a))
                if not self.quiet:
                    print(reply)
            elif c == "shot":
                subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "screenshot.py"),
                                a[0], "--host", self.addr[0], "--port", str(self.addr[1])],
                               stdout=subprocess.DEVNULL, check=False)
            elif c == "log":
                self.log = a[0] == "on"
            elif c == "buttons":
                print(" ".join(BUTTONS))
            elif c == "quit":
                return False
            else:
                print("unknown command", c)
            time.sleep(0.15)                 # let MDT process (and redraw)
        return True


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--host", default="127.0.0.1")
    p.add_argument("--port", type=int, default=5000)
    p.add_argument("-c", dest="commands")
    p.add_argument("--quiet", action="store_true")
    args = p.parse_args()

    jam = Jam(args.host, args.port, args.quiet)
    jam.attach()
    try:
        if args.commands:
            jam.run(args.commands)
        else:
            while True:
                try:
                    line = input("jam> ")
                except EOFError:
                    break
                if not jam.run(line):
                    break
    finally:
        jam.detach()


if __name__ == "__main__":
    main()
