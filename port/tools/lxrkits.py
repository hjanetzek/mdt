#!/usr/bin/env python3
"""LXR kit collections as banks of MDT's LXR Drums (LXR_DRUMS).

A bank is a folder in /LXRKITS on the SD card holding kit slots like an
LXR project folder: NN-NAME.snd (8 byte name, the 247 sound parameters,
OpenElixir-02's engine block if any). /LXRKITS itself is the user bank.

  lxrkits.py BANK=DIR[,DIR...] ... [--out DIR] [--image IMG] [--pi]

Each BANK is made from LXR project folders (PROJxx: the .SND files; the
patterns and songs are left out): the first folder's kits keep their slots,
the further folders' kits go to the free slots (kits the bank has already
are left out). Placeholder kits ("Initkit", EMPTY) are left out.
  --out DIR     write the banks to DIR/LXRKITS/BANK (default: a temp dir);
                the desktop build's SD card directory: --out host/sd
  --image IMG   copy them into an SD image (mtools), e.g. an Android one
  --pi          copy them to the Pi's card (TFTP: a kernel with sdupdate=1,
                as tools/sd-install.sh)
Example (the kits are not in git: their licences):
  tools/lxrkits.py FACTORY="../tmp/lxr/.../PROJ00,../tmp/lxr/.../PROJ01" --out host/sd
"""
import argparse, os, re, subprocess, sys, tempfile
import devkit

KIT_SIZE = 8 + 247
SLOTS = 100


def read_kits(folder):
    """(slot, name, data) of the folder's kits, placeholders left out"""
    kits = []
    for f in sorted(os.listdir(folder)):
        m = re.match(r"(\d\d)-(.*)\.snd$", f, re.I)
        if not m:
            continue
        data = open(os.path.join(folder, f), "rb").read()
        if len(data) < KIT_SIZE:
            continue
        name = data[:8].split(b"\0")[0].decode("latin1").strip()
        if re.match(r"(?i)(INITK|IN__K|EMPTY)", m.group(2)) or re.match(r"(?i)in.{0,3}kit$", name):
            continue
        kits.append((int(m.group(1)), name, data))
    return kits


def file_name(slot, name):
    # as MDT's save_sd_lxrdrums_slot(): NN- and 5 characters of the name
    short = "".join(c if c.isalnum() or c in "!#$%&()-@^_`{}~" else "_" for c in name[:5])
    return "%02u-%s.snd" % (slot, short)


def make_bank(folders):
    bank = {}  # slot: (name, data)
    for i, folder in enumerate(folders):
        for slot, name, data in read_kits(folder):
            if any(d[8:KIT_SIZE] == data[8:KIT_SIZE] for _, d in bank.values()):
                continue  # the bank has it already
            if i > 0 or slot in bank:
                free = [s for s in range(SLOTS) if s not in bank]
                if not free:
                    print("bank full, left out: %s (%s)" % (name, folder), file=sys.stderr)
                    continue
                slot = free[0] if i > 0 or slot in bank else slot
            bank[slot] = (name, data)
    return bank


def control(command):
    reply = subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), "mdtctl.py"), command],
                           capture_output=True, text=True).stdout.strip()
    if reply != "ok":
        sys.exit("%s: %s" % (command, reply))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("banks", nargs="+", metavar="BANK=DIR[,DIR...]")
    ap.add_argument("--out")
    ap.add_argument("--image")
    ap.add_argument("--pi", action="store_true")
    args = ap.parse_args()

    out = args.out or tempfile.mkdtemp(prefix="lxrkits-")
    kitdir = os.path.join(out, "LXRKITS")
    banks = []
    for spec in args.banks:
        name, _, folders = spec.partition("=")
        if not re.match(r"^[A-Z0-9_]{1,8}$", name) or not folders:
            sys.exit("bank: NAME=DIR[,DIR...], NAME 1..8 of A-Z 0-9 _: %s" % spec)
        bank = make_bank(folders.split(","))
        os.makedirs(os.path.join(kitdir, name), exist_ok=True)
        for slot, (kit, data) in sorted(bank.items()):
            open(os.path.join(kitdir, name, file_name(slot, kit)), "wb").write(data)
        print("%s: %d kits" % (name, len(bank)))
        banks.append(name)

    if args.image:
        subprocess.run(["mmd", "-D", "s", "-i", args.image, "::/LXRKITS"], stderr=subprocess.DEVNULL)
        for name in banks:
            subprocess.run(["mmd", "-D", "s", "-i", args.image, "::/LXRKITS/" + name], stderr=subprocess.DEVNULL)
            files = [os.path.join(kitdir, name, f) for f in sorted(os.listdir(os.path.join(kitdir, name)))]
            subprocess.run(["mcopy", "-o", "-i", args.image] + files + ["::/LXRKITS/" + name + "/"], check=True)
        print("copied to", args.image)

    if args.pi:
        host = devkit.pi_host()
        control("sdmkdir LXRKITS")
        for name in banks:
            control("sdmkdir LXRKITS/" + name)
            for f in sorted(os.listdir(os.path.join(kitdir, name))):
                path = "LXRKITS/%s/%s" % (name, f)
                subprocess.run(["curl", "-sS", "--fail", "--max-time", "30", "-T",
                                os.path.join(kitdir, name, f), "tftp://%s/%s.new" % (host, path)], check=True)
                control("sdmv %s.new %s" % (path, path))
        print("copied to the Pi's card (%s)" % host)
    if not args.out:
        print("banks in", out)


if __name__ == "__main__":
    main()
