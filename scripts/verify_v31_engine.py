"""Run single-position engine checks without playing games."""
import argparse
import ctypes
import json
import queue
import re
import subprocess
import sys
import threading
import time
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
TRAIN = ROOT / "train"
INFO = re.compile(r"info depth (\d+) score (-?\d+) nodes (\d+) time (\d+) nps (\d+)")
MOVE = re.compile(r"[a-i][0-9][a-i][0-9]")
MIDDLE_MOVES = ["h2e2", "h9g7", "h0g2", "b9c7", "b0c2", "i9h9",
                "a0b0", "a9b9", "c3c4", "g6g5"]
DEFAULT_TIMEOUT = 60.0

sys.path.insert(0, str(ROOT.parent / "GeoLite象棋"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
try:
    import board  # noqa: E402
except ImportError:
    import xq_board as board  # noqa: E402  (standalone release repo fallback)


class EngineTimeoutError(RuntimeError):
    """Raised when the engine fails to produce an expected reply in time."""


def decode_move(move):
    return (board.sq(ord(move[0]) - ord("a"), 9 - int(move[1])),
            board.sq(ord(move[2]) - ord("a"), 9 - int(move[3])))


def check_tactical_move(prefix, bestmove, require_terminal=False):
    if not isinstance(bestmove, str) or not MOVE.fullmatch(bestmove):
        return False
    position = board.initial_board()
    side = board.RED
    for step in prefix:
        if not isinstance(step, str) or not MOVE.fullmatch(step):
            return False
        step_mv = decode_move(step)
        if step_mv not in board.gen_legal(position, side):
            return False
        board.apply_move(position, step_mv)
        side = -side
    move = decode_move(bestmove)
    if move not in board.gen_legal(position, side):
        return False
    if require_terminal:
        board.apply_move(position, move)
        return not board.gen_legal(position, -side)
    return True


class Engine:
    def __init__(self, path, threads, *, cwd=None, timeout=DEFAULT_TIMEOUT):
        command = [str(path.resolve())]
        if threads is not None:
            command += ["--threads", str(threads)]
        self.timeout = timeout
        self._lines = queue.Queue()
        self.process = subprocess.Popen(
            command, cwd=cwd,
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            encoding="utf-8", errors="replace",
        )
        self._reader = threading.Thread(target=self._pump_stdout, daemon=True)
        self._reader.start()

    def _pump_stdout(self):
        try:
            for line in self.process.stdout:
                self._lines.put(line)
        except Exception:
            pass
        finally:
            self._lines.put(None)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        if self.process.poll() is None:
            try:
                self.send("quit")
            except (BrokenPipeError, OSError, ValueError):
                pass
            try:
                self.process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
        try:
            self.process.stdin.close()
        except (BrokenPipeError, OSError, ValueError):
            pass
        try:
            self.process.stdout.close()
        except OSError:
            pass

    def send(self, command):
        self.process.stdin.write(command + "\n")
        self.process.stdin.flush()

    def read(self, prefix, timeout=None):
        wait_limit = self.timeout if timeout is None else timeout
        deadline = None if wait_limit is None else time.monotonic() + wait_limit
        lines = []
        while True:
            remaining = None if deadline is None else max(0.0, deadline - time.monotonic())
            try:
                raw = self._lines.get(timeout=remaining)
            except queue.Empty:
                if self.process.poll() is None:
                    self.process.kill()
                raise EngineTimeoutError(
                    f"Engine timed out after {wait_limit}s waiting for {prefix!r}: {lines[-5:]}"
                )
            if raw is None:
                raise RuntimeError(f"Engine exited while waiting for {prefix}: {lines[-5:]}")
            lines.append(raw.strip())
            if raw.startswith(prefix):
                return lines

    def peak_mib(self):
        class MemoryCounters(ctypes.Structure):
            _fields_ = [("size", ctypes.c_ulong), ("faults", ctypes.c_ulong),
                        ("peak", ctypes.c_size_t), ("unused", ctypes.c_size_t * 7)]

        counters = MemoryCounters()
        counters.size = ctypes.sizeof(counters)
        if not ctypes.windll.psapi.GetProcessMemoryInfo(
            ctypes.c_void_p(int(self.process._handle)), ctypes.byref(counters), counters.size,
        ):
            raise ctypes.WinError()
        return round(counters.peak / 2**20, 2)

    def search(self, moves, limit):
        self.send("ucinewgame")
        self.send("position startpos" + (" moves " + " ".join(moves) if moves else ""))
        self.send("go " + limit)
        lines = self.read("bestmove ")
        info = next((m for line in reversed(lines) if (m := INFO.search(line))), None)
        if not info:
            raise RuntimeError(f"Search returned no completed iteration: {lines}")
        result = dict(zip(("depth", "score", "nodes", "time", "nps"), map(int, info.groups())))
        result["bestmove"] = lines[-1].split()[1]
        result["plan"] = [line for line in lines if line.startswith("info string v31")]
        return result


def _read_perft(engine, depth):
    engine.send("position startpos")
    engine.send(f"perft {depth}")
    engine.send("isready")
    lines = engine.read("readyok")
    return int(next(line for line in lines if line.isdecimal()))


def strict_failures(args, report):
    failures = []
    if report.get("perft3") != args.min_perft3:
        failures.append(f"perft3={report.get('perft3')} != expected {args.min_perft3}")
    if report.get("perft4") != 3290240:
        failures.append(f"perft4={report.get('perft4')} != expected 3290240")
    if not args.tactics or not args.baseline:
        failures.append("--strict requires --tactics and --baseline")
    if args.tactics:
        mate_total = len(report.get("mate", []))
        if report.get("mateHit") != mate_total or mate_total == 0:
            failures.append(f"mateHit={report.get('mateHit')}/{mate_total}")
        if report.get("pikaAvoid", 0) < args.min_avoid:
            failures.append(f"pikaAvoid={report.get('pikaAvoid')} < min-avoid {args.min_avoid}")
    parity = report.get("staticParity")
    if args.baseline and parity is not None:
        if parity.get("positions", 0) < 80:
            failures.append(f"staticParity positions={parity.get('positions')} < 80")
        if parity.get("maxAbsCp") != 0 or parity.get("errors"):
            failures.append(f"staticParity failed: maxAbsCp={parity.get('maxAbsCp')} errors={parity.get('errors')}")
    peak = report.get("peakMiB")
    if peak is None or peak > args.max_mib:
        failures.append(f"peakMiB={peak} > max-mib {args.max_mib}")
    for label, prefix in (("opening", []), ("middle", MIDDLE_MOVES)):
        for idx, res in enumerate(report.get(label, [])):
            if res.get("depth", 0) < 1 or not check_tactical_move(prefix, res.get("bestmove", "")):
                failures.append(f"{label}[{idx}] invalid search: bestmove={res.get('bestmove')} depth={res.get('depth')}")
    return failures


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("exe", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--threads", type=int, default=8)
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--tactics", action="store_true")
    parser.add_argument("--shadow", action="store_true")
    parser.add_argument("--baseline", type=Path, help="Check static centipawn parity against this engine")
    parser.add_argument("--strict", action="store_true", help="Enforce all quality gates after writing JSON")
    parser.add_argument("--min-perft3", type=int, default=79666)
    parser.add_argument("--min-avoid", type=int, default=45)
    parser.add_argument("--tactics-nodes", type=int, default=0,
                        help="Fixed-node 1T tactics limit (0 = auto: 50000 in --strict, legacy movetime otherwise)")
    parser.add_argument("--max-mib", type=float, default=350)
    parser.add_argument("--timeout", type=float, default=DEFAULT_TIMEOUT, help="Per-read watchdog timeout (s)")
    args = parser.parse_args()
    report = {"exe": str(args.exe), "threads": args.threads}
    with Engine(args.exe, args.threads, timeout=args.timeout) as engine:
        engine.send("uci")
        report["uci"] = engine.read("uciok")
        engine.send("isready")
        engine.read("readyok")
        report["perft3"] = _read_perft(engine, 3)
        report["perft4"] = _read_perft(engine, 4)
        report["opening"] = [engine.search([], "movetime 1000") for _ in range(args.repeats)]
        report["middle"] = [
            engine.search(MIDDLE_MOVES, "movetime 1000")
            for _ in range(args.repeats)
        ]
        if args.tactics:
            mate = json.loads((TRAIN / "tactical_mate1.json").read_text(encoding="utf-8"))
            pika = json.loads((TRAIN / "tactical_pika.json").read_text(encoding="utf-8"))
            # In --strict mode default to deterministic 1-thread fixed-node searches so wall-clock
            # scheduling jitter cannot make the gate flaky (observed 48..51 swing on identical exe).
            use_nodes = args.tactics_nodes if args.tactics_nodes > 0 else (50000 if args.strict else 0)
            report["tacticsLimit"] = ({"mode": "nodes1t", "nodes": use_nodes} if use_nodes > 0
                                      else {"mode": "movetimeMs", "mate": 400, "pika": 1200})
            report["mate"] = []
            report["pika"] = []

            def run_suite(tac_eng):
                mate_limit = f"nodes {use_nodes}" if use_nodes > 0 else "movetime 400"
                pika_limit = f"nodes {use_nodes}" if use_nodes > 0 else "movetime 1200"
                for case in mate:
                    result = tac_eng.search(case["prefix"], mate_limit)
                    result["expected"] = case["last_move"]
                    result["hit"] = check_tactical_move(case["prefix"], result["bestmove"], require_terminal=True)
                    report["mate"].append(result)
                for case in pika:
                    result = tac_eng.search(case["prefix"], pika_limit)
                    result["blunder"] = case["move"]
                    result["pikaBest"] = case["pika_best"]
                    result["avoided"] = (result["bestmove"] != result["blunder"] and
                                         check_tactical_move(case["prefix"], result["bestmove"]))
                    result["goodMove"] = bool(
                        result["avoided"] and
                        (result["bestmove"] == case["pika_best"] or result.get("score", 0) > -400)
                    )
                    report["pika"].append(result)

            if use_nodes > 0 and args.threads != 1:
                with Engine(args.exe, 1, timeout=args.timeout) as tac_eng:
                    run_suite(tac_eng)
            else:
                run_suite(engine)
            report["mateHit"] = sum(case["hit"] for case in report["mate"])
            report["pikaAvoid"] = sum(case["avoided"] for case in report["pika"])
            report["pikaExactBest"] = sum(case["bestmove"] == case["pikaBest"] for case in report["pika"])
            report["pikaAvoidStrict"] = sum(case["goodMove"] for case in report["pika"])
        if args.shadow:
            cases = json.loads((TRAIN / "tactical_pika.json").read_text(encoding="utf-8"))
            candidates = activated = agreed = threat_agreed = reference_replies = replies_agreed = 0
            severities = []
            for case in cases:
                engine.send("position startpos moves " + " ".join(case["prefix"]))
                engine.send("predroot")
                for line in engine.read("preddone"):
                    if not line.startswith("pred "):
                        continue
                    fields = dict(token.split("=", 1) for token in line.split()[2:])
                    candidates += 1
                    severities.append(float(fields["severity"]))
                    if fields["trigger"] == "1":
                        activated += 1
                        agreed += fields["v9risk"] == fields["shadowrisk"]
                        threat_agreed += fields["v9risk"] == fields["shadowrisk"] == "1"
                        if fields["reply"] != "-":
                            reference_replies += 1
                            replies_agreed += fields["reply"] == fields["shadow"]
            report["shadow"] = {"positions": len(cases), "candidates": candidates, "activated": activated,
                                "riskAgreed": agreed, "threatAgreed": threat_agreed,
                                "referenceReplies": reference_replies, "repliesAgreed": replies_agreed,
                                "coverageByThreshold": {
                                    threshold: sum(value >= threshold for value in severities) / candidates
                                    for threshold in (1.0, 1.125, 1.25, 1.375, 1.5, 1.625, 1.75, 2.0)
                                }}
        if args.baseline:
            cases = [
                case["prefix"] for suite in ("tactical_mate1.json", "tactical_pika.json")
                for case in json.loads((TRAIN / suite).read_text(encoding="utf-8"))
            ]
            errors = []
            parity_errors = []
            with Engine(args.baseline, 1, timeout=args.timeout) as base:
                base.send("uci")
                base.read("uciok")
                base.send("isready")
                base.read("readyok")
                for moves in ([], *cases):
                    try:
                        scores = []
                        for evaluator in (engine, base):
                            evaluator.send("position startpos" + (" moves " + " ".join(moves) if moves else ""))
                            evaluator.send("dyndump")
                            scores.append(int(evaluator.read("dyndump ")[-1].split()[1]))
                        errors.append(abs(scores[0] - scores[1]))
                    except Exception as exc:
                        parity_errors.append(f"moves={moves}: {exc}")
                        break
            report["staticParity"] = {"positions": len(errors),
                                      "maxAbsCp": max(errors) if errors else 0}
            if parity_errors:
                report["staticParity"]["errors"] = parity_errors
        report["peakMiB"] = engine.peak_mib()

    failures = strict_failures(args, report) if args.strict else []
    if failures:
        report["strictFailures"] = failures
    elif args.strict:
        report["strictFailures"] = []
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({k: v for k, v in report.items() if k not in ("mate", "pika")}))
    if failures:
        for failure in failures:
            print(f"[STRICT FAIL] {failure}", file=sys.stderr)
        sys.exit(1)
    if args.strict:
        print("[STRICT PASS]")


if __name__ == "__main__":
    main()
