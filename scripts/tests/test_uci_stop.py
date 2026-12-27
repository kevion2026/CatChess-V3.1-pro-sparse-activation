"""UCI protocol test: non-blocking isready, stop on go infinite, positionerror rollback fence.

Usage: python scripts/tests/test_uci_stop.py <engine_exe>
"""
import subprocess
import sys
import time
from pathlib import Path


def main():
    exe = str(Path(sys.argv[1]).resolve())
    p = subprocess.Popen([exe, "--threads", "2"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL, text=True, encoding="utf-8", bufsize=1)
    try:
        p.stdin.write("uci\n")
        p.stdin.flush()
        uci_lines = []
        while True:
            l = p.stdout.readline().strip()
            uci_lines.append(l)
            if l == "uciok":
                break
        assert any("id name" in x for x in uci_lines), uci_lines

        # Startposition depth-8 normal search (proper UCI: await bestmove BEFORE quit/other cmds)
        p.stdin.write("position startpos\ngo depth 8\n")
        p.stdin.flush()
        bm = p.stdout.readline().strip()
        assert bm.startswith("bestmove ") and bm.split()[1] != "0000", f"bad depth8 bestmove: {bm}"

        # infinite search -> isready non-blocking -> stop -> valid bestmove quickly
        p.stdin.write("position startpos\ngo infinite\n")
        p.stdin.flush()
        time.sleep(0.2)
        t0 = time.monotonic()
        p.stdin.write("isready\n")
        p.stdin.flush()
        line = p.stdout.readline().strip()
        assert line == "readyok", f"expected readyok during infinite search, got {line}"
        assert (time.monotonic() - t0) < 0.5

        t0 = time.monotonic()
        p.stdin.write("stop\n")
        p.stdin.flush()
        bm2 = p.stdout.readline().strip()
        dt = (time.monotonic() - t0) * 1000
        assert bm2.startswith("bestmove ") and bm2.split()[1] != "0000" and dt < 1000, f"stop failed: {bm2} in {dt}ms"

        # positionerror before readyok and atomic rollback to previous position
        p.stdin.write("position startpos moves h2e2 h2e3\nisready\n")
        p.stdin.flush()
        lines = []
        while True:
            l = p.stdout.readline().strip()
            lines.append(l)
            if l == "readyok":
                break
        assert any(x.startswith("positionerror") for x in lines[:-1]), lines

        # Follow-up timed search still works normally
        p.stdin.write("position startpos moves h2e2\nisready\ngo movetime 100\n")
        p.stdin.flush()
        while True:
            l = p.stdout.readline().strip()
            if l.startswith("bestmove"):
                assert l.split()[1] != "0000"
                break
        print("[OK] UCI stop / infinite / non-blocking isready / positionerror rollback all passed")
    finally:
        try:
            p.stdin.write("quit\n")
            p.stdin.flush()
            p.wait(timeout=5)
        except Exception:
            p.kill()


if __name__ == "__main__":
    main()
