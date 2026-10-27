"""The development setup (devkit.conf, see devkit.conf.example) for the
Python tools: devkit.get("PI_HOST", default); MDT_<NAME> in the environment
overrides the file."""
import os

_PORT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def _read():
    values = {}
    try:
        with open(os.path.join(_PORT, "devkit.conf")) as f:
            for line in f:
                line = line.split("#", 1)[0].strip()
                if "=" in line:
                    name, value = line.split("=", 1)
                    values[name.strip()] = value.strip().strip('"')
    except OSError:
        pass
    return values


def get(name, default=None):
    return os.environ.get("MDT_" + name) or _read().get(name) or default


def pi_host():
    """the Pi's address (the tools' default --host)"""
    return get("PI_HOST", "127.0.0.1")
