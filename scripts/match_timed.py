"""Timed UCI match referee with strict legality, rule-aware adjudication and CPU-safety guards.

Candidate is engine B. In game 1, A=RED (side +1) and B=BLACK (side -1); in game 2 colours
are swapped. Returns score for B (win=1, draw=0.5, loss=0). 1 pair = 2 games.

Key guarantees over legacy versions:
- Uses canonical xq_board/xq_rules (identical geometry to C++ antiRepAttacks) instead of a
  hand-rolled flipped board with inverted pawn-river rules.
- Every bestmove is checked against gen_legal. Illegal move / 0000-with-legal-moves -> loss
  immediately; never pushed onto the referee board (no Python/engine board desync).
- Sends isready fence after position and aborts the game on engine `positionerror`.
- Per-move wall-clock watchdog (movetime + explicit grace); timeout kills engine and scores
  loss for the side to move; daemon reader thread prevents indefinite readline() hangs.
- Referee checks no-legal-move (mate/stalemate) itself instead of trusting engine 0000.
- Defaults to --jobs 1 and refuses CPU oversubscription unless --allow-oversubscribe.
- Writes JSONL incrementally after every pair plus a rich auditable final JSON.
"""
import argparse
import hashlib
import json
import os
import queue
import re
import subprocess
import sys
import threading
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import xq_board as xqb
import xq_rules as xqr

START_FEN = xqr.START_FEN
MOVE_RE = re.compile(r"^[a-i][0-9][a-i][0-9]$")


class EngineTimeoutError(Exception):
    pass


class PositionDesyncError(Exception):
    pass


def _physical_cores():
    if os.name == "nt":
        try:
            import ctypes
            k32 = ctypes.windll.kernel32
            length = ctypes.c_ulong(0)
            k32.GetLogicalProcessorInformation(None, ctypes.byref(length))
            if length.value:
                buf = (ctypes.c_byte * length.value)()
                if k32.GetLogicalProcessorInformation(buf, ctypes.byref(length)):
                    raw = bytes(buf)
                    return max(1, sum(
                        1 for off in range(0, len(raw) - 31, 32)
                        if int.from_bytes(raw[off + 8:off + 12], "little") == 0
                    ))
        except Exception:
            pass
    return max(1, (os.cpu_count() or 8) // 2)


def _sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _parse_threads_arg(extra_args):
    if not extra_args:
        return None
    for i, a in enumerate(extra_args):
        if a == "--threads" and i + 1 < len(extra_args):
            try:
                return int(extra_args[i + 1])
            except ValueError:
                pass
        elif a.startswith("--threads="):
            try:
                return int(a.split("=", 1)[1])
            except ValueError:
                pass
    return None


class Engine:
    def __init__(self, path, extra_args=None):
        self._q = None
        self._reader = None
        self.uci_name = ""
        self.reported_threads = _parse_threads_arg(extra_args) or 8
        self.proc = subprocess.Popen(
            [str(path)] + list(extra_args or []), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL, text=True, encoding="utf-8", errors="replace", bufsize=1)
        self.send("uci")
        uci_lines = self.wait_prefix("uciok", timeout=15.0)
        for l in uci_lines:
            if l.startswith("id name "):
                self.uci_name = l[len("id name "):].strip()
            m = re.search(r"geometric search, (\d+) threads", l)
            if m:
                self.reported_threads = int(m.group(1))
        self.send("isready")
        self.wait_prefix("readyok", timeout=15.0)

    def _ensure_reader(self):
        if self._reader is not None:
            return
        self._q = queue.Queue()

        def run():
            try:
                for line in self.proc.stdout:
                    self._q.put(line.rstrip("\r\n"))
            except Exception:
                pass
            self._q.put(None)

        self._reader = threading.Thread(target=run, daemon=True)
        self._reader.start()

    def _next_line(self, timeout):
        self._ensure_reader()
        try:
            line = self._q.get(timeout=max(0.001, timeout))
        except queue.Empty:
            raise EngineTimeoutError(f"engine timed out waiting for output ({timeout:.2f}s)")
        if line is None:
            raise RuntimeError("engine exited unexpectedly (stdout EOF)")
        return line

    def send(self, line):
        self.proc.stdin.write(line + "\n")
        self.proc.stdin.flush()

    def wait_prefix(self, prefix, timeout=15.0):
        deadline = time.monotonic() + timeout
        collected = []
        while True:
            rem = deadline - time.monotonic()
            if rem <= 0:
                raise EngineTimeoutError(f"engine timed out waiting for {prefix}")
            line = self._next_line(rem)
            collected.append(line)
            if line.startswith(prefix):
                return collected

    def new_game(self):
        self.send("ucinewgame")
        self.send("isready")
        self.wait_prefix("readyok", timeout=30.0)

    def set_position(self, fen, moves):
        cmd = "position fen " + fen
        if moves:
            cmd += " moves " + " ".join(moves)
        self.send(cmd)
        self.send("isready")
        deadline = time.monotonic() + 30.0
        while True:
            rem = deadline - time.monotonic()
            if rem <= 0:
                raise EngineTimeoutError("engine timed out on position isready fence")
            line = self._next_line(rem)
            if line.startswith("positionerror"):
                raise PositionDesyncError(f"engine rejected position: {line}")
            if line.startswith("readyok"):
                return

    def bestmove(self, fen, moves, depth, grace_ms=None):
        self.set_position(fen, moves)
        t0 = time.monotonic()
        self.send(f"go movetime {depth}")
        grace = max(50, int(depth * 0.3)) if grace_ms is None else grace_ms
        limit_s = (depth + grace) / 1000.0
        deadline = t0 + limit_s
        while True:
            rem = deadline - time.monotonic()
            if rem <= 0:
                raise EngineTimeoutError(f"bestmove exceeded wall limit {limit_s*1000:.0f}ms (movetime={depth}ms)")
            line = self._next_line(rem)
            if line.startswith("bestmove"):
                parts = line.split()
                return parts[1] if len(parts) > 1 else "0000"

    def close(self):
        try:
            self.send("quit")
            self.proc.wait(timeout=5)
        except Exception:
            try:
                self.proc.kill()
                self.proc.wait(timeout=2)
            except Exception:
                pass
        finally:
            for stream in (self.proc.stdin, self.proc.stdout):
                try:
                    if stream is not None:
                        stream.close()
                except Exception:
                    pass


# --- Legacy helpers kept ONLY so historical scripts importing them do not break on import.
def start_board():
    b = [0] * 90
    for x, p in enumerate([5, 4, 3, 2, 1, 2, 3, 4, 5]):
        b[9 * 9 + x] = -p
        b[0 * 9 + x] = p
    b[7 * 9 + 1] = -6; b[7 * 9 + 7] = -6
    b[2 * 9 + 1] = 6; b[2 * 9 + 7] = 6
    for x in (0, 2, 4, 6, 8):
        b[6 * 9 + x] = -7; b[3 * 9 + x] = 7
    return b


def sq(move):
    return int(move[1]) * 9 + (ord(move[0]) - ord("a")), int(move[3]) * 9 + (ord(move[2]) - ord("a"))


def _legacy_piece_attacks(board, frm, to):
    # Historical approximation (known-inaccurate pawn river/palace rules); retained solely
    # for legacy match_clock_mixed.py import compatibility. New referee never calls this.
    p = abs(board[frm])
    if not p:
        return False
    x1, y1 = frm % 9, frm // 9
    x2, y2 = to % 9, to // 9
    dx, dy = x2 - x1, y2 - y1
    if p in (5, 6):
        if dx and dy:
            return False
        sx = (dx > 0) - (dx < 0)
        sy = (dy > 0) - (dy < 0)
        x, y, scr = x1 + sx, y1 + sy, 0
        while x != x2 or y != y2:
            if not (0 <= x < 9 and 0 <= y < 10):
                return False
            if board[y * 9 + x]:
                scr += 1
            x += sx; y += sy
        return scr == (1 if p == 6 else 0)
    if p == 4:
        if not ((abs(dx) == 2 and abs(dy) == 1) or (abs(dx) == 1 and abs(dy) == 2)):
            return False
        lx = x1 + ((dx > 0) - (dx < 0) if abs(dx) == 2 else 0)
        ly = y1 + ((dy > 0) - (dy < 0) if abs(dy) == 2 else 0)
        return board[ly * 9 + lx] == 0
    if p in (2, 7):
        return abs(dx) == 1 and abs(dy) == 1 if p == 2 else (abs(dy) == 1 and dx == 0)
    if p == 3:
        return abs(dx) == 2 and abs(dy) == 2 and board[(y1 + dy // 2) * 9 + x1 + dx // 2] == 0
    if p == 1:
        return abs(dx) + abs(dy) == 1
    return False


def _move_flag(board, frm, to, mover_sign):
    # Legacy-only signature (match_clock_mixed.py). Uses canonical coordinates for callers
    # that pass xq_board layouts; legacy flipped-board scripts should be migrated.
    return xqr.move_flag(board, frm, to, mover_sign)


def _classify_cycle(flags, sides):
    return _classify_from_flags(flags, sides)


def _classify_from_flags(flags, sides):
    viol = xqr.cycle_violator(flags, sides)
    if not viol:
        return 0, None
    vflags = [fl for fl, sd in zip(flags, sides) if sd == viol]
    kind = "check" if all(fl & 1 for fl in vflags) else "chase"
    # Return violator_sign (+1 RED, -1 BLACK) matching legacy signature.
    return viol, kind


def play_game(exe_a, exe_b, opening, depth, max_plies=240, args_a=None, args_b=None):
    """Play one game; returns (result_for_side_minus1_engineB, plies, reason, moves).

    Engine A starts as RED (+1), engine B as BLACK (-1). result is from B's perspective.
    """
    engines = [Engine(exe_a, args_a), Engine(exe_b, args_b)]
    board = xqb.initial_board()
    side = xqb.RED  # RED first
    positions = [(tuple(board), side)]
    move_flags, move_sides = [], []
    seen = Counter({positions[0]: 1})
    moves = []
    ply = 0

    def push(mv):
        nonlocal side
        pair = xqr.move_from_uci(mv)
        cap = xqb.apply_move(board, pair)
        mover = side
        side = -side
        frm, to = pair
        fl = xqr.move_flag(board, frm, to, mover)
        move_flags.append(fl)
        move_sides.append(mover)
        moves.append(mv)
        key = (tuple(board), side)
        positions.append(key)
        seen[key] += 1
        return key

    try:
        for mv in opening:
            pair = xqr.move_from_uci(mv)
            if pair is None or pair not in xqb.gen_legal(board, side):
                raise ValueError(f"Opening move {mv} is illegal")
            push(mv)

        for engine in engines:
            engine.new_game()
        start_ply = len(opening)
        for ply in range(start_ply, max_plies):
            # Canonical RED = side index 0 in gen_legal sign terms (xqb.RED = +1).
            engine_index = 0 if side == xqb.RED else 1
            # First check mate/stalemate on the referee's own canonical rules.
            legal_moves = xqb.gen_legal(board, side)
            if not legal_moves:
                winner_side = -side  # side to move loses
                # winner_side == +1 means RED (engine A, B score 0); -1 means BLACK (engine B, B score 1).
                return (1.0 if winner_side == -1 else 0.0), ply, "mate/stalemate", moves

            mover_sign = side
            try:
                move = engines[engine_index].bestmove(START_FEN, moves, depth)
            except (EngineTimeoutError, PositionDesyncError, RuntimeError) as e:
                print(f"engine failure on side {'RED' if side==1 else 'BLACK'}: {e}", flush=True)
                # B gets 1.0 only if BLACK (engine_index==1) did NOT fail, i.e. RED failed and B is black.
                b_won = 1.0 if engine_index == 0 else 0.0
                reason = "timeout" if isinstance(e, EngineTimeoutError) else (
                    "position_desync" if isinstance(e, PositionDesyncError) else "engine_error")
                return b_won, ply, reason, moves

            pair = xqr.move_from_uci(move) if MOVE_RE.match(move or "") else None
            if pair is None or pair not in legal_moves:
                print(f"illegal bestmove {move!r} from {'A' if engine_index==0 else 'B'} at ply {ply}", flush=True)
                b_won = 1.0 if engine_index == 0 else 0.0
                return b_won, ply, "illegal_move", moves

            key = push(move)
            if seen[key] >= 3:
                prior = max(i for i in range(len(positions) - 1) if positions[i] == key)
                viol, kind = _classify_from_flags(move_flags[prior:], move_sides[prior:])
                if viol:
                    # viol == +1 -> RED violated -> BLACK (B, engine_index-independent B score 1) wins.
                    b_won = 1.0 if viol == xqb.BLACK else 0.0
                    return b_won, ply + 1, "perpetual_" + kind, moves
                return 0.5, ply + 1, "threefold", moves
        return 0.5, max_plies, "plycap", moves
    finally:
        for engine in engines:
            engine.close()


def play_pair(exe_a, exe_b, opening, depth, max_plies, pair_index, args_a=None, args_b=None):
    started = time.monotonic()
    r1, p1, why1, moves1 = play_game(exe_a, exe_b, opening, depth, max_plies, args_a, args_b)
    r2_b_as_red, p2, why2, moves2 = play_game(exe_b, exe_a, opening, depth, max_plies, args_b, args_a)
    score_b = (r1 + (1.0 - r2_b_as_red)) / 2.0
    return {
        "pair": pair_index, "opening": opening, "scoreB": score_b,
        "game1": {"bResult": r1, "plies": p1, "reason": why1},
        "game2": {"bResult": 1.0 - r2_b_as_red, "plies": p2, "reason": why2},
        "elapsedSeconds": round(time.monotonic() - started, 2),
        "moves1": moves1, "moves2": moves2,
    }


def bootstrap(scores, rounds=10000):
    import random
    rng = random.Random(20261219)
    n = len(scores)
    if n < 2:
        return [0.0, 1.0]
    vals = sorted(sum(rng.choices(scores, k=n)) / n for _ in range(rounds))
    return [round(vals[int(rounds * 0.025)], 4), round(vals[min(rounds - 1, int(rounds * 0.975))], 4)]


def probe_engine_info(path, args):
    e = Engine(path, args)
    try:
        info = {"uciName": e.uci_name, "threads": e.reported_threads}
    finally:
        e.close()
    return info


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--a", required=True, help="reference engine A")
    ap.add_argument("--b", required=True, help="candidate engine B")
    ap.add_argument("--openings", required=True, help="JSON list of opening UCI move lists")
    ap.add_argument("--movetime", type=int, default=100, help="milliseconds per move (go movetime)")
    ap.add_argument("--jobs", type=int, default=1, help="parallel pairs (default 1 = clean on 4-core CPUs)")
    ap.add_argument("--max-plies", type=int, default=240)
    ap.add_argument("--a-args", default="")
    ap.add_argument("--b-args", default="")
    ap.add_argument("--allow-oversubscribe", action="store_true",
                    help="permit total search threads > physical cores; marks ratingValid=false in JSON")
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    openings = json.loads(Path(args.openings).read_text(encoding="utf-8"))
    if not openings:
        raise SystemExit("openings list is empty")
    openings_sha = _sha256_file(args.openings)
    exe_a = str(Path(args.a).resolve())
    exe_b = str(Path(args.b).resolve())
    args_a = args.a_args.split() if args.a_args.strip() else []
    args_b = args.b_args.split() if args.b_args.strip() else []

    info_a = probe_engine_info(exe_a, args_a)
    info_b = probe_engine_info(exe_b, args_b)
    phys = _physical_cores()
    total_threads_per_pair = info_a["threads"] + info_b["threads"]
    max_search_threads = args.jobs * total_threads_per_pair
    oversub = max_search_threads > phys
    if oversub and not args.allow_oversubscribe:
        raise SystemExit(
            f"Refusing CPU oversubscription: jobs={args.jobs} x ({info_a['threads']}+{info_b['threads']} threads) "
            f"= {max_search_threads} search threads on {phys} physical cores. Use --jobs 1 (or lower thread count), "
            f"or pass --allow-oversubscribe to run explicitly non-rating experiments."
        )

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    jsonl_path = out_path.with_suffix(out_path.suffix + ".jsonl")

    git_commit = ""
    try:
        r = subprocess.run(["git", "rev-parse", "HEAD"], cwd=str(SCRIPT_DIR.parent), capture_output=True, text=True)
        if r.returncode == 0:
            git_commit = r.stdout.strip()
    except Exception:
        pass

    meta = {
        "schemaVersion": 2, "tag": args.tag,
        "referenceA": exe_a, "candidateB": exe_b,
        "referenceSha256": _sha256_file(exe_a), "candidateSha256": _sha256_file(exe_b),
        "referenceUciName": info_a["uciName"], "candidateUciName": info_b["uciName"],
        "referenceThreads": info_a["threads"], "candidateThreads": info_b["threads"],
        "engineArgsA": args_a, "engineArgsB": args_b, "fullArgvA": [exe_a] + args_a, "fullArgvB": [exe_b] + args_b,
        "mode": "timed movetime (no depth limit)", "movetimeMs": args.movetime, "maxPlies": args.max_plies,
        "jobs": args.jobs, "physicalCores": phys, "logicalCpus": os.cpu_count(),
        "oversubscribed": oversub, "ratingValid": not oversub,
        "openingsFile": str(Path(args.openings).resolve()), "openingsSha256": openings_sha,
        "sourceGitCommit": git_commit, "startTimeUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    }
    jsonl_f = open(jsonl_path, "w", encoding="utf-8")
    jsonl_f.write(json.dumps({"type": "meta", **meta}, ensure_ascii=False) + "\n")
    jsonl_f.flush()

    results = {}
    lock = threading.Lock()

    def task(index):
        result = play_pair(exe_a, exe_b, openings[index], args.movetime, args.max_plies, index, args_a, args_b)
        with lock:
            results[index] = result
            with open(jsonl_path, "a", encoding="utf-8") as jf:
                jf.write(json.dumps({"type": "pair", **result}, ensure_ascii=False) + "\n")
                jf.flush()
            done = len(results)
            print(json.dumps({"pair": index + 1, "done": done, "of": len(openings), "scoreB": result["scoreB"],
                              "plies": [result["game1"]["plies"], result["game2"]["plies"]],
                              "reasons": [result["game1"]["reason"], result["game2"]["reason"]],
                              "sec": result["elapsedSeconds"]}), flush=True)
        return result

    started = time.monotonic()
    complete = True
    try:
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            list(pool.map(task, range(len(openings))))
    except Exception as e:
        complete = False
        print(f"Match aborted early: {e}", flush=True)
    finally:
        jsonl_f.close()

    ordered = [results[i] for i in sorted(results)]
    scores = [r["scoreB"] for r in ordered]
    wins = draws = losses = 0
    reasons = Counter()
    for r in ordered:
        reasons[r["game1"]["reason"]] += 1
        reasons[r["game2"]["reason"]] += 1
        for g in ("game1", "game2"):
            v = r[g]["bResult"]
            if v == 1.0:
                wins += 1
            elif v == 0.5:
                draws += 1
            else:
                losses += 1
    report = {
        **meta,
        "complete": complete,
        "pairs": len(ordered), "games": len(ordered) * 2, "openings": len(openings),
        "candidateScore": round(sum(scores) / len(scores), 4) if scores else None,
        "wins": wins, "draws": draws, "losses": losses,
        "scorePct": round(100 * sum(scores) / len(scores), 2) if scores else None,
        "reasons": dict(reasons),
        "pairedBootstrap95": bootstrap(scores),
        "elapsedSeconds": round(time.monotonic() - started, 1),
        "endTimeUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "details": ordered,
    }
    out_path.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps({k: report[k] for k in ("tag", "pairs", "games", "complete", "ratingValid", "scorePct",
                                             "wins", "draws", "losses", "reasons", "pairedBootstrap95", "elapsedSeconds")},
                     ensure_ascii=False), flush=True)


if __name__ == "__main__":
    main()
