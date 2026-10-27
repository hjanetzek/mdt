#!/usr/bin/env python3
"""Screenshot every MicroDexed-touch page: reads the LCDML menu table from
UI.cpp, jumps to each page with a function ("inject goto <id>"), takes a
screenshot and writes a contact sheet. Pages whose name suggests that they
change data (save, format, delete, ...) are skipped unless --all is given
(the dev device holds no real content).

  port/.venv/bin/python port/tools/uiwalk.py OUTDIR [--only REGEX] [--wait 1.5]

OUTDIR gets NN_id_name.png per page, sheet.png and index.txt.
"""
import argparse, os, re, socket, sys, time
import devkit  # noqa: E402  (tools/, devkit.conf)
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from screenshot import png  # noqa: E402

MDT = os.path.join(HERE, "..", "..", "MicroDexed-touch", "MicroDexed-touch")
MAKEFILE = os.path.join(HERE, "..", "app", "mdt", "Makefile")

UNSAFE = re.compile(r"save|format|delete|reset|erase|update|firmware|test|calib|init|clear|copy|"
                    r"import|export|record|wipe|backup|screensaver|rename|sysex|send|dump", re.I)


def defines():
    """macros of the build: Makefile -D flags and #defines in config.h (rough)"""
    names = set(re.findall(r"-D(\w+)", open(MAKEFILE).read()))
    names |= set(re.findall(r"^\s*#define\s+(\w+)", open(os.path.join(MDT, "config.h")).read(), re.M))
    return names


def active_lines(text, names):
    """drop lines in false #if branches (conditions: defined X, X, !, &&, ||)"""
    def cond(expr):
        expr = re.sub(r"defined\s*\(?\s*(\w+)\s*\)?", lambda m: str(m.group(1) in names), expr)
        expr = re.sub(r"\b(?!True\b|False\b)([A-Za-z_]\w*)\b", lambda m: str(m.group(1) in names), expr)
        expr = expr.replace("&&", " and ").replace("||", " or ").replace("!", " not ")
        try:
            return bool(eval(expr))
        except Exception:
            return False

    stack, out = [], []
    for line in text.split("\n"):
        m = re.match(r"\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)", line)
        if m:
            kw, rest = m.group(1), m.group(2).split("//")[0].strip()
            parent = all(s[0] for s in stack)
            if kw == "ifdef":
                v = rest.split()[0] in names; stack.append([v, v])
            elif kw == "ifndef":
                v = rest.split()[0] not in names; stack.append([v, v])
            elif kw == "if":
                v = cond(rest); stack.append([v, v])
            elif kw == "elif" and stack:
                v = not stack[-1][1] and cond(rest); stack[-1] = [v, stack[-1][1] or v]
            elif kw == "else" and stack:
                stack[-1] = [not stack[-1][1], True]
            elif kw == "endif" and stack:
                stack.pop()
            continue
        if all(s[0] for s in stack):
            out.append(line)
    return out


def menu():
    lines = active_lines(open(os.path.join(MDT, "UI.cpp"), errors="replace").read(), defines())
    pages = []
    for line in lines:
        m = re.match(r'\s*LCDML_add(?:Advanced)?\s*\(\s*(\d+)\s*,\s*(\w+)\s*,\s*\d+\s*,\s*(?:\w+\s*,\s*)?"([^"]*)"\s*,\s*(\w+)', line)
        if m and m.group(4) != "NULL":
            pages.append((int(m.group(1)), m.group(2), m.group(3), m.group(4)))
    return pages


class Pi:
    def __init__(self, host):
        self.host = host
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.settimeout(3)

    def ctl(self, cmd):
        self.s.sendto(cmd.encode(), (self.host, 5000))
        return self.s.recv(512).decode()

    def screenshot(self):
        data = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        data.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
        data.bind(("0.0.0.0", 5002))
        data.settimeout(1.0)
        self.s.sendto(b"screenshot", (self.host, 5000))
        pixels, got, size = None, 0, None
        deadline = time.time() + 10
        while time.time() < deadline:
            try:
                pkt, _ = data.recvfrom(2048)
            except socket.timeout:
                if pixels is not None:
                    break
                continue
            first, total, w, h = np.frombuffer(pkt[:16], dtype="<u4")
            if pixels is None:
                pixels, size = np.zeros(total, dtype=np.uint16), (int(w), int(h))
            chunk = np.frombuffer(pkt, dtype="<u2", offset=16)
            pixels[first:first + len(chunk)] = chunk
            got += len(chunk)
            if got >= total:
                break
        data.close()
        try:
            self.s.recv(512)        # "ok" of the screenshot command
        except socket.timeout:
            pass
        return size, pixels


def sheet(path, images, cols=6):
    w, h = images[0][0]
    rows = (len(images) + cols - 1) // cols
    canvas = np.zeros(((h + 4) * rows, (w + 4) * cols), dtype=np.uint16)
    for i, ((iw, ih), px) in enumerate(images):
        r, c = divmod(i, cols)
        canvas[r * (h + 4): r * (h + 4) + ih, c * (w + 4): c * (w + 4) + iw] = px.reshape(ih, iw)
    png(path, canvas.shape[1], canvas.shape[0], canvas.ravel().tolist())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir")
    ap.add_argument("--host", default=devkit.pi_host())
    ap.add_argument("--only", help="regex on the page name")
    ap.add_argument("--wait", type=float, default=1.5)
    ap.add_argument("--list", action="store_true", help="only list the pages")
    ap.add_argument("--all", action="store_true", help="include pages that may change data")
    a = ap.parse_args()

    pages = menu()
    unsafe = (lambda name: False) if a.all else UNSAFE.search
    walk = [p for p in pages if not unsafe(p[2]) and (not a.only or re.search(a.only, p[2], re.I))]
    skipped = [p[2] for p in pages if unsafe(p[2])]
    print("%d pages, %d skipped as unsafe: %s" % (len(walk), len(skipped), ", ".join(skipped)))
    if a.list:
        for p in walk:
            print("  %3d %-10s %-28s %s" % p)
        return

    os.makedirs(a.outdir, exist_ok=True)
    pi = Pi(a.host)
    images, index = [], []
    for n, (pid, parent, name, func) in enumerate(walk):
        pi.ctl("inject s 1")            # from the main menu
        time.sleep(0.8)
        pi.ctl("inject goto %d" % pid)
        time.sleep(a.wait)
        size, px = pi.screenshot()
        fname = "%02d_%03d_%s.png" % (n, pid, re.sub(r"\W+", "_", name).strip("_").lower())
        png(os.path.join(a.outdir, fname), size[0], size[1], px.tolist())
        images.append((size, px))
        index.append("%s\t%d\t%s\t%s" % (fname, pid, name, func))
        print("%-40s %s" % (fname, func), flush=True)
    pi.ctl("inject s 1")
    sheet(os.path.join(a.outdir, "sheet.png"), images)
    open(os.path.join(a.outdir, "index.txt"), "w").write("\n".join(index) + "\n")
    print("sheet: %s" % os.path.join(a.outdir, "sheet.png"))


if __name__ == "__main__":
    main()
