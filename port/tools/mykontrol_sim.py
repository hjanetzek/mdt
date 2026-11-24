#!/usr/bin/env python3
"""A simulated Komplete Kontrol M32 running the My Kontrol firmware, for
developing and testing MicroDexed-touch's controller support without the
keyboard: the device side of the protocol
(https://github.com/Gori/my-kontrol/blob/main/docs/protocol.md, as
CMyKontrolHost implements the host side), attached to the Linux host build
(host/build/mdt) as a virtual USB MIDI device over its control port
("vmidi", host/hostmidi.h). Cable 0 "Keys" plays notes, cable 1 "DAW"
carries the protocol.

  tools/mykontrol_sim.py [--host 127.0.0.1] [-c "CMD; CMD; ..."] [--quiet]

Without -c: an interactive prompt. Commands:
  knob N STEPS        turn knob 1..8 (signed steps)
  button NAME         press and release (names: see "buttons")
  hold NAME, release NAME
  4d STEPS            turn the 4D encoder (4D push/up/down/left/right are buttons)
  view MODE           knob view: instrument (5), channel (16) or a number
  key NOTE [VEL [MS]] play a note on the Keys cable
  wait SECONDS
  show                the keyboard's screen, lights and transport
  expect WHAT ...     wait up to 2 s for the keyboard state, else exit 1 (tests):
                        page TITLE [SUBTITLE] | value KNOB TEXT | notify TEXT |
                        light BUTTON STATE | playing yes|no | connected yes|no |
                        mdtpage NAME (MDT's open page, control command "page":
                        e.g. UI_func_voice_select, or menu) |
                        control COMMAND KEY VALUE (a KEY=VALUE of the reply
                        to a control command, e.g. "control seq tab 3")
  mdt COMMAND ...     a control port command to MDT (e.g. "mdt quit"), prints the reply
  log on|off          print each message from MDT
  buttons             list the button names
  quit
"""
import argparse, queue, shlex, socket, sys, threading, time

HEADER = [0x7D, 0x4D, 0x4B]
CMD = {"hello": 0x00, "ident": 0x01, "hi": 0x02, "ping": 0x03, "bye": 0x04, "view": 0x05,
       "refresh": 0x06, "modes": 0x09, "setmode": 0x0A, "text": 0x10, "light": 0x12,
       "transport": 0x13, "notify": 0x15, "page": 0x20, "slot": 0x21, "value": 0x22}
CMD_NAME = {v: k for k, v in CMD.items()}
BUTTONS = ["shift", "scale", "arp", "undo", "quantize", "ideas", "loop", "metro", "tempo",
           "play", "rec", "stop", "presetup", "presetdown", "mute", "solo", "browser",
           "plugin", "track", "octavedown", "octaveup", "4dup", "4dleft", "4dright",
           "4ddown", "4dpush", "pedal"]
LIGHTS = ["off", "dim", "on", "blink"]
VIEWS = {"instrument": 5, "channel": 16}
CONTROL_CHANNEL = 15        # MIDI channel 16


def get_string(data, pos):
    n = data[pos]
    return bytes(data[pos + 1:pos + 1 + n]).decode("ascii", "replace"), pos + 1 + n


class Keyboard:
    def __init__(self, host, port, quiet):
        self.addr = (host, port)
        self.quiet = quiet
        self.log = False
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("127.0.0.1", 0))
        self.replies = queue.Queue()
        self.sysex = {0: [], 1: []}
        self.lock = threading.Lock()
        self.connected = False
        self.mode = 5
        self.page = {"title": "", "subtitle": "", "mode": 0}
        self.slots = [{"name": "", "value": ""} for _ in range(8)]
        self.lights = {}
        self.transport = {}
        self.modes = []
        self.notify = None
        threading.Thread(target=self.receiver, daemon=True).start()

    # --- transport to MDT ---
    def control(self, command):
        self.sock.sendto(command.encode(), self.addr)
        try:
            return self.replies.get(timeout=3)
        except queue.Empty:
            sys.exit("no reply from %s:%d (host/build/mdt running?)" % self.addr)

    def send_packets(self, packets):
        reply = self.control("vmidi send " + "".join("%02X" % b for b in packets))
        if reply != "ok":
            print("MDT:", reply)

    def send_message(self, cable, msg):
        status = msg[0]
        if status == 0xF0:
            packets = []
            for i in range(0, len(msg), 3):
                chunk = msg[i:i + 3]
                cin = 0x4 if len(msg) - i > 3 else 0x4 + len(chunk)
                packets += [cable << 4 | cin] + chunk + [0] * (3 - len(chunk))
        else:
            packets = [cable << 4 | status >> 4] + msg + [0] * (3 - len(msg))
        self.send_packets(packets)

    def send_command(self, name, data=()):
        self.send_message(1, [0xF0] + HEADER + [CMD[name]] + [b & 0x7F for b in data] + [0xF7])

    # --- from MDT ---
    def receiver(self):
        while True:
            data, _ = self.sock.recvfrom(65536)
            text = data.decode(errors="replace")
            if text.startswith("vmidi "):
                packets = bytes.fromhex(text[6:])
                with self.lock:
                    for i in range(0, len(packets) - 3, 4):
                        self.packet(packets[i:i + 4])
            else:
                self.replies.put(text)

    def packet(self, p):
        cable, cin = p[0] >> 4, p[0] & 0x0F
        if cable not in self.sysex:
            return
        n = {0x4: 3, 0x5: 1, 0x6: 2, 0x7: 3}.get(cin, 0)
        for b in p[1:1 + n]:
            if b == 0xF0:
                self.sysex[cable] = []
            elif b == 0xF7:
                if cable == 1:
                    self.message(self.sysex[cable])
                self.sysex[cable] = []
            else:
                self.sysex[cable].append(b)

    def message(self, m):
        if m[:3] != HEADER or len(m) < 4:
            return
        cmd, d = m[3], m[4:]
        name = CMD_NAME.get(cmd, "0x%02X" % cmd)
        if name == "hello":
            version, features = d[0], d[1] << 7 | d[2]
            host, pos = get_string(d, 3)
            hver, _ = get_string(d, pos)
            self.say("HELLO from %s %s (protocol %d, features 0x%X)" % (host, hver, version, features))
            # IDENT (protocol.md): proto 2, board 1 (M32), firmware x.y.z, 32 keys,
            # 8 knobs, caps (touch strips, knob touch, 4D), view, max_rx (u14),
            # list rows / cache, msg_chars (u14), key labels / chars, screen
            # (monochrome), lights (levels), light guide (none)
            ident = [2, 1, 0, 1, 0, 32, 8, 0x07, self.mode, 256 >> 7, 256 & 0x7F,
                     2, 8, 160 >> 7, 160 & 0x7F, 16, 8, 1, 1, 0]
            threading.Thread(target=self.send_command, args=("ident", ident), daemon=True).start()
            self.connected = True
        elif name == "ping":
            pass
        elif name == "bye":
            self.say("BYE")
            self.connected = False
        elif name == "modes":
            self.modes, pos = [], 1
            for _ in range(d[0]):
                mid, flags = d[pos], d[pos + 1]
                label, pos = get_string(d, pos + 2)
                self.modes.append((mid, label))
            self.say("MODES " + ", ".join("%d %s" % m for m in self.modes))
        elif name == "setmode":
            self.mode = d[0]
            self.say("SETMODE %d" % self.mode)
        elif name == "page":
            title, pos = get_string(d, 4)
            subtitle, _ = get_string(d, pos)
            self.page = {"title": title, "subtitle": subtitle, "mode": d[1]}
            self.slots = [{"name": "", "value": ""} for _ in range(8)]
            self.say("PAGE %s / %s" % (title, subtitle))
        elif name == "slot":
            knob = d[1]
            label, _ = get_string(d, 10)
            if knob < 8:
                self.slots[knob]["name"] = label
        elif name == "value":
            knob = d[1]
            text, _ = get_string(d, 4)
            if knob < 8:
                self.slots[knob]["value"] = text
                self.say("VALUE %d %s = %s" % (knob + 1, self.slots[knob]["name"], text))
        elif name == "light":
            control = BUTTONS[d[0]] if d[0] < len(BUTTONS) else str(d[0])
            self.lights[control] = LIGHTS[d[1]] if d[1] < 4 else str(d[1])
        elif name == "transport":
            self.transport = {"playing": bool(d[0] & 1), "recording": bool(d[0] & 2),
                              "tempo": (d[1] << 7 | d[2]) / 10}
            self.say("TRANSPORT %s" % self.transport)
        elif name == "notify":
            parts = bytes(d).split(b"\0")
            self.notify = " / ".join(p.decode("ascii", "replace") for p in parts)
            self.say("NOTIFY " + self.notify)
        elif name == "text":
            self.say("TEXT %d %s" % (d[0], bytes(d[1:]).decode("ascii", "replace")))
        else:
            self.say(name.upper() + " " + " ".join("%02X" % b for b in d))

    def say(self, text):
        if self.log and not self.quiet:
            print("  <", text)

    # --- the keyboard ---
    def attach(self):
        reply = self.control("vmidi attach My Kontrol M32 (sim)")
        if reply != "ok":
            sys.exit("attach: " + reply)
        time.sleep(0.5)                      # MDT looks for the keyboard every 200 ms
        self.send_command("hi")

    def detach(self):
        self.sock.sendto(b"vmidi detach", self.addr)  # MDT may have quit ("mdt quit")

    def button(self, name, on):
        self.send_message(1, [(0x90 if on else 0x80) | CONTROL_CHANNEL, BUTTONS.index(name), 127 if on else 0])

    def relative(self, cc, steps):
        while steps:
            n = max(-63, min(63, steps))
            self.send_message(1, [0xB0 | CONTROL_CHANNEL, cc, n if n > 0 else 64 - n])
            steps -= n

    def show(self):
        with self.lock:
            print("[%s] mode %d  %s / %s" % ("connected" if self.connected else "not connected",
                                            self.mode, self.page["title"], self.page["subtitle"]))
            for i in range(0, 8, 4):
                print("  " + " | ".join("%d %-10s %-8s" % (k + 1, self.slots[k]["name"][:10], self.slots[k]["value"][:8])
                                        for k in range(i, i + 4)))
            if self.transport:
                print("  transport:", self.transport)
            lit = {k: v for k, v in self.lights.items() if v != "off"}
            if lit:
                print("  lights:", ", ".join("%s %s" % kv for kv in sorted(lit.items())))
            if self.notify:
                print("  notify:", self.notify)

    def check(self, a):
        what = a[0].lower()
        with self.lock:
            if what == "page":
                return self.page["title"] == a[1] and (len(a) < 3 or self.page["subtitle"] == a[2])
            if what == "value":
                return self.slots[int(a[1]) - 1]["value"] == a[2]
            if what == "notify":
                return self.notify is not None and a[1] in self.notify
            if what == "light":
                return self.lights.get(a[1].lower(), "off") == a[2].lower()
            if what == "playing":
                return self.transport.get("playing") == (a[1].lower() in ("yes", "1", "true"))
            if what == "connected":
                return self.connected == (a[1].lower() in ("yes", "1", "true"))
        if what == "mdtpage":
            return self.control("page") == a[1]
        if what == "control":  # a KEY=VALUE of a control command's reply
            state = dict(kv.split("=", 1) for kv in self.control(a[1]).split() if "=" in kv)
            return state.get(a[2]) == a[3]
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
            if c == "knob":
                self.relative(0x10 + int(a[0]) - 1, int(a[1]))
            elif c == "4d":
                self.relative(0x30, int(a[0]))
            elif c in ("button", "hold", "release"):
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
            elif c == "view":
                self.mode = VIEWS.get(a[0].lower()) or int(a[0])
                self.send_command("view", [self.mode])
            elif c == "key":
                note = int(a[0])
                vel = int(a[1]) if len(a) > 1 else 100
                ms = int(a[2]) if len(a) > 2 else 300
                self.send_message(0, [0x90, note, vel])
                time.sleep(ms / 1000)
                self.send_message(0, [0x80, note, 0])
            elif c == "wait":
                time.sleep(float(a[0]))
            elif c == "show":
                self.show()
            elif c == "expect":
                if not self.expect(a):
                    self.show()
                    sys.exit("FAILED: expect " + " ".join(a))
                if not self.quiet:
                    print("ok: expect " + " ".join(a))
            elif c == "mdt":
                reply = self.control(" ".join(a))
                if not self.quiet:
                    print(reply)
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
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=5000)
    ap.add_argument("-c", "--commands")
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args()

    kb = Keyboard(a.host, a.port, a.quiet)
    kb.attach()
    time.sleep(1.0)
    try:
        if a.commands:
            kb.run(a.commands)
        else:
            kb.log = True
            kb.show()
            while True:
                try:
                    line = input("m32> ")
                except EOFError:
                    break
                if not kb.run(line):
                    break
    finally:
        kb.detach()


if __name__ == "__main__":
    main()
