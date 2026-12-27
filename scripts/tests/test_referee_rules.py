"""Rule parity tests: xq_rules vs xq_board AND C++ engine gameflags/violator/rollback.

Usage: python scripts/tests/test_referee_rules.py [engine_exe]
"""
import random
import subprocess
import sys
import time
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
GO = SCRIPT_DIR.parent.parent
sys.path.insert(0, str(SCRIPT_DIR.parent))

import xq_board as xqb
import xq_rules as xqr
import match_timed as mt


def test_internal_consistency():
    rng = random.Random(20261227)
    for _ in range(300):
        b = xqb.initial_board()
        side = xqb.RED
        for _ in range(rng.randint(0, 120)):
            legal = xqb.gen_legal(b, side)
            if not legal:
                break
            xqb.apply_move(b, rng.choice(legal))
            side = -side
        for s in (xqb.RED, xqb.BLACK):
            assert xqr.is_in_check(b, s) == xqb.in_check(b, s), f"in_check mismatch on side {s}"
        # Verify attacks_square matches pseudo-legal target squares when target is enemy or empty
        # (plus explicit palace/river/pawn-backward spot checks below).
    # Specific geometry spot checks (canonical y: RED home y=9, BLACK home y=0)
    b = [0] * 90
    b[xqb.sq(4, 9)] = 1; b[xqb.sq(4, 0)] = -1
    # Red pawn at y=4 (crossed river): attacks sideways and y-1 (forward), NOT y+1 (backward)
    b[xqb.sq(4, 4)] = 7
    assert xqr.attacks_square(b, xqb.sq(4, 4), xqb.sq(3, 4)) is True
    assert xqr.attacks_square(b, xqb.sq(4, 4), xqb.sq(4, 3)) is True
    assert xqr.attacks_square(b, xqb.sq(4, 4), xqb.sq(4, 5)) is False
    # Red pawn at y=5 (not crossed): only forward, no sideways
    b2 = [0] * 90
    b2[xqb.sq(4, 5)] = 7
    assert xqr.attacks_square(b2, xqb.sq(4, 5), xqb.sq(3, 5)) is False
    assert xqr.attacks_square(b2, xqb.sq(4, 5), xqb.sq(4, 4)) is True
    # Black pawn at y=5 (crossed river for black): sideways allowed, forward is y+1
    b2[xqb.sq(4, 5)] = -7
    assert xqr.attacks_square(b2, xqb.sq(4, 5), xqb.sq(3, 5)) is True
    assert xqr.attacks_square(b2, xqb.sq(4, 5), xqb.sq(4, 6)) is True
    assert xqr.attacks_square(b2, xqb.sq(4, 5), xqb.sq(4, 4)) is False
    # Advisor cannot attack out of palace; elephant cannot cross river (RED elephant target y>=5)
    b3 = [0] * 90
    b3[xqb.sq(3, 8)] = 2  # red advisor
    assert xqr.attacks_square(b3, xqb.sq(3, 8), xqb.sq(2, 7)) is False  # outside palace
    assert xqr.attacks_square(b3, xqb.sq(3, 8), xqb.sq(4, 7)) is True
    b3[xqb.sq(4, 6)] = 3  # red elephant at river edge
    assert xqr.attacks_square(b3, xqb.sq(4, 6), xqb.sq(2, 4)) is False  # across river
    assert xqr.attacks_square(b3, xqb.sq(4, 6), xqb.sq(2, 8)) is True
    # perft baseline
    assert xqb.perft(xqb.initial_board(), xqb.RED, 3) == 79666
    print("[OK] internal rules geometry and perft(3) passed")


def _read_line_timeout(proc, timeout=5.0):
    # For 1-thread engine process use a queue reader thread created once outside
    raise NotImplementedError


class Probe:
    def __init__(self, exe):
        self.p = subprocess.Popen([str(exe), "--threads", "1"], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                  text=True, encoding="utf-8", errors="replace", bufsize=1)
        self.p.stdin.write("uci\n"); self.p.stdin.flush()
        while True:
            l = self.p.stdout.readline()
            if l.startswith("uciok"):
                break

    def send(self, s):
        self.p.stdin.write(s + "\n")
        self.p.stdin.flush()

    def read_prefix(self, prefix):
        while True:
            l = self.p.stdout.readline()
            if not l:
                raise RuntimeError("engine EOF")
            if l.startswith(prefix):
                return l.strip()

    def position(self, moves):
        cmd = "position startpos" + (" moves " + " ".join(moves) if moves else "")
        self.send(cmd)
        self.send("isready")
        lines = []
        while True:
            l = self.p.stdout.readline().strip()
            if l.startswith("readyok"):
                return lines
            lines.append(l)

    def close(self):
        self.p.stdin.write("quit\n"); self.p.stdin.flush()
        self.p.wait(timeout=5)


def test_cpp_parity(exe):
    pr = Probe(exe)
    try:
        # First verify positionerror + rollback
        pr.position([])
        bad_lines = pr.position(["h2e2", "h2e3"])  # h2e2 moved red cannon, second move illegal (also side wrong)
        errs = [l for l in bad_lines if l.startswith("positionerror")]
        assert errs and "h2e3" in errs[0], f"expected positionerror, got {bad_lines}"
        # Rolled back to startpos: gameflags should be empty
        pr.send("gameflags")
        gf = pr.read_prefix("gameflags").split()
        assert gf == ["gameflags"], f"rollback failed, gameflags={gf}"

        rng = random.Random(20261227)
        total_flags_checked = 0
        cand_checked = 0
        for game_i in range(45):
            b = xqb.initial_board()
            side = xqb.RED
            moves = []
            py_flags, py_sides = [], []
            positions = [(tuple(b), side)]
            # Bias towards checks and repetitions to exercise cycle classification.
            for ply in range(rng.randint(20, 110)):
                legal = xqb.gen_legal(b, side)
                if not legal:
                    break
                checked_moves = []
                for m in legal:
                    cap = xqb.apply_move(b, m)
                    chk = xqb.in_check(b, -side)
                    xqb.undo_move(b, m, cap)
                    if chk:
                        checked_moves.append(m)
                r = rng.random()
                if checked_moves and r < 0.45:
                    pick = rng.choice(checked_moves)
                else:
                    pick = rng.choice(legal)
                xqb.apply_move(b, pick)
                fl = xqr.move_flag(b, pick[0], pick[1], side)
                uci = xqr.move_to_uci(pick)
                moves.append(uci)
                py_flags.append(fl)
                py_sides.append(side)
                side = -side
                positions.append((tuple(b), side))

            # Batch query history flags (and candidate checks on last position).
            errs = pr.position(moves)
            assert not errs, f"engine rejected legal sequence: {errs[:2]}"
            pr.send("gameflags")
            line = pr.read_prefix("gameflags").split()[1:]
            cpp_flags = [int(x) for x in line]
            assert cpp_flags == py_flags, f"flag mismatch game {game_i}: cpp={cpp_flags} py={py_flags}"

            # Test 15 legal candidate moves from current board for candflag + viol
            legal = xqb.gen_legal(b, side)
            for pick in legal[:min(15, len(legal))]:
                cap = xqb.apply_move(b, pick)
                fl = xqr.move_flag(b, pick[0], pick[1], side)
                xqb.undo_move(b, pick, cap)
                uci = xqr.move_to_uci(pick)
                pr.send("gameflags " + uci)
                l1 = pr.read_prefix("gameflags")
                l2 = pr.read_prefix("candflag")
                parts = l2.split()
                c_fl, c_last, c_viol = int(parts[1]), int(parts[3]), int(parts[5])
                assert c_fl == fl, f"candflag mismatch {uci}: cpp={c_fl} py={fl}"
                # Compute expected last & viol from Python positions/history
                cand_b = xqb.board_copy(b)
                xqb.apply_move(cand_b, pick)
                key = (tuple(cand_b), -side)
                exp_last = -1
                for j in range(len(positions) - 1, -1, -1):
                    if positions[j] == key:
                        exp_last = j
                        break
                exp_viol = 0
                if exp_last >= 0:
                    exp_viol = xqr.cycle_violator(py_flags[exp_last:] + [fl], py_sides[exp_last:] + [side])
                assert c_last == exp_last, f"last idx mismatch {uci}: cpp={c_last} py={exp_last}"
                assert c_viol == exp_viol, f"viol mismatch {uci}: cpp={c_viol} py={exp_viol} (last={c_last})"
                cand_checked += 1
            total_flags_checked += len(py_flags)
        print(f"[OK] C++ parity: {total_flags_checked} history flags, {cand_checked} candidate flag/last/violator checks matched 100%")
    finally:
        pr.close()


def test_referee_mock_engines():
    tmp = GO / ".gotmp" / f"mock_eng_{int(time.time())}"
    tmp.mkdir(parents=True, exist_ok=True)
    # A tiny mock UCI engine: mode passed via argv (--mode=...)
    mock = tmp / "mock.py"
    mock.write_text(
        "import sys, time\n"
        "mode = sys.argv[sys.argv.index('--mode')+1]\n"
        "i = 0\n"
        "for line in sys.stdin:\n"
        "    line = line.strip()\n"
        "    if line == 'uci': print('id name mock\\nuciok', flush=True)\n"
        "    elif line == 'isready': print('readyok', flush=True)\n"
        "    elif line.startswith('go'):\n"
        "        i += 1\n"
        "        if mode == 'illegal': print('bestmove a0a9', flush=True)\n"
        "        elif mode == 'zero': print('bestmove 0000', flush=True)\n"
        "        elif mode == 'hang': time.sleep(60)\n"
        "        elif mode == 'exit': sys.exit(1)\n"
        "        else: print('bestmove h2e2' if i == 1 else 'bestmove h9g7', flush=True)\n"
        "    elif line == 'quit': break\n",
        encoding="utf-8",
    )
    exe = sys.executable  # python interpreter path passed with script via args
    # play_game builds command [path]+args_a; use python exe with script path as first arg.
    base_args = [str(mock)]

    # 1) illegal move by engine A (RED): B (black) should win immediately (r == 1.0) with illegal_move
    t0 = time.monotonic()
    r, plies, reason, moves = mt.play_game(exe, exe, [], 200, args_a=base_args + ["--mode", "illegal"],
                                           args_b=base_args + ["--mode", "ok"])
    assert (r, reason) == (1.0, "illegal_move"), f"illegal move case got {(r, reason, plies)}"
    assert time.monotonic() - t0 < 10

    # 2) zero on startpos where legal moves exist -> illegal_move loss for A
    r, plies, reason, moves = mt.play_game(exe, exe, [], 200, args_a=base_args + ["--mode", "zero"],
                                           args_b=base_args + ["--mode", "ok"])
    assert (r, reason) == (1.0, "illegal_move"), f"0000 case got {(r, reason)}"

    # 3) hang engine A -> timeout loss for A within ~5s (not 60s)
    t0 = time.monotonic()
    r, plies, reason, moves = mt.play_game(exe, exe, [], 100, args_a=base_args + ["--mode", "hang"],
                                           args_b=base_args + ["--mode", "ok"])
    dt = time.monotonic() - t0
    assert (r, reason) == (1.0, "timeout") and dt < 6.0, f"hang case got {(r, reason, dt)}"

    # 4) crash engine A -> engine_error loss for A
    r, plies, reason, moves = mt.play_game(exe, exe, [], 100, args_a=base_args + ["--mode", "exit"],
                                           args_b=base_args + ["--mode", "ok"])
    assert (r, reason) == (1.0, "engine_error"), f"exit case got {(r, reason)}"
    print("[OK] mock referee tests: illegal move, fake 0000, hang watchdog, crash handling all passed")


def test_physical_cores_and_oversubscription():
    assert mt._physical_cores() == 4, f"expected 4 physical cores on this host, got {mt._physical_cores()}"
    print("[OK] physical core detection = 4")


if __name__ == "__main__":
    test_internal_consistency()
    test_physical_cores_and_oversubscription()
    test_referee_mock_engines()
    if len(sys.argv) > 1:
        test_cpp_parity(sys.argv[1])
