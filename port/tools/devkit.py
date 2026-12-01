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


def sample_rate():
    """the port's sample rate (sample-rate.mk; MDT_SAMPLE_RATE in the
    environment for a build at another rate)"""
    if os.environ.get("MDT_SAMPLE_RATE"):
        return int(os.environ["MDT_SAMPLE_RATE"])
    import re
    with open(os.path.join(_PORT, "sample-rate.mk")) as f:
        return int(re.search(r"^PORT_SAMPLE_RATE\s*=\s*(\d+)", f.read(), re.M).group(1))
