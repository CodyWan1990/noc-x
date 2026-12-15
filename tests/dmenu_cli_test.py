import os
import subprocess
import sys


def check(args, size, message):
    env = dict(os.environ, XDG_RUNTIME_DIR="")
    result = subprocess.run([sys.argv[1], *args], env=env, input=b"x" * size, capture_output=True, timeout=10)
    assert result.returncode == 1 and message in result.stderr, result.stderr


if __name__ == "__main__":
    limit = 16 * 1024 * 1024
    for flag in ("-d", "--daemon", "--daemonize"):
        check(["--x11", "dmenu", "-p", flag], 0, b"XDG_RUNTIME_DIR is not set")
    check(["dmenu", "-p", "x"], limit - 2, b"XDG_RUNTIME_DIR is not set")
    check(["dmenu", "-p", "x"], limit - 1, b"dmenu input exceeds")
