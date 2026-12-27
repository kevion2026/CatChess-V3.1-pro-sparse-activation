"""Compute bootstrap 95% CIs for L1 match results (in pair-points and paired diffs).

Each ``details[]`` entry is one opening pair = 2 games, and ``scoreB`` is the
candidate's mean score over those 2 games (0, 0.5, or 1), i.e. pair-points per pair.
"""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import random
import sys

M = Path(__file__).resolve().parent.parent / "match"
DEFAULT_A = M / "clean2t_l1_vote2_vs_v3pro_24g.json"
DEFAULT_B = M / "clean2t_l1_vote2_b_vs_v3pro_24g.json"
META_KEYS = ("referenceA", "candidateB", "movetimeMs", "engineArgsA", "engineArgsB")


def load_checked(paths, label="file"):
    data = []
    baseline_meta = None
    for p in paths:
        d = json.loads(Path(p).read_text(encoding="utf-8"))
        meta = tuple(json.dumps(d.get(k), sort_keys=True) for k in META_KEYS)
        if baseline_meta is None:
            baseline_meta = meta
            ref_meta = d
        elif meta != baseline_meta:
            diffs = {k: (ref_meta.get(k), d.get(k)) for k in META_KEYS if ref_meta.get(k) != d.get(k)}
            raise ValueError(f"Metadata mismatch in {label} {p}: {diffs}")
        data.append(d)
    return data


def bootstrap_ci_mean(values, rounds=20000, seed=123):
    """Mean and 95% CI using (rounds-1) order-statistic quantile indices."""
    n = len(values)
    if n == 0:
        return 0.0, (0.0, 0.0)
    rng = random.Random(seed)
    boot = sorted(sum(rng.choices(values, k=n)) / n for _ in range(rounds))
    lo_idx = int(0.025 * (rounds - 1))
    hi_idx = int(0.975 * (rounds - 1))
    return sum(values) / n, (boot[lo_idx], boot[hi_idx])


def summarize_runs(a_paths, b_paths, rounds=20000, seed=123):
    all_runs = load_checked(list(a_paths) + list(b_paths), label="combined")
    a_runs = all_runs[:len(a_paths)]
    b_runs = all_runs[len(a_paths):]
    pa = [float(d["scoreB"]) for r in a_runs for d in r["details"]]
    pb = [float(d["scoreB"]) for r in b_runs for d in r["details"]]
    pairs_scores = pa + pb
    n_pairs = len(pairs_scores)
    all_details = [d for r in a_runs + b_runs for d in r["details"]]
    n_games = sum(1 for d in all_details for k in ("game1", "game2") if k in d) or 2 * n_pairs
    mean_pair, (lo, hi) = bootstrap_ci_mean(pairs_scores, rounds=rounds, seed=seed)
    pct = 100.0 * mean_pair
    total = sum(pairs_scores)
    return {
        "sumA": sum(pa), "sumB": sum(pb), "sumAll": total,
        "nPairs": n_pairs, "nGames": n_games, "pairs": n_pairs, "games": n_games,
        "meanPairPoints": mean_pair, "scorePct": pct,
        "ci95PairPoints": [lo, hi], "ci95Pct": [100.0 * lo, 100.0 * hi],
        "aFiles": [str(p) for p in a_paths], "bFiles": [str(p) for p in b_paths],
    }


def paired_diff(a_path, b_path, rounds=20000, seed=123):
    """Paired score difference (scoreB_cand - scoreB_ref) on shared openings.

    ``a_path`` is the reference candidate's match JSON (its scoreB is ref's score);
    ``b_path`` is the new candidate's match JSON (its scoreB is cand's score).
    """
    ref = json.loads(Path(a_path).read_text(encoding="utf-8"))
    cand = json.loads(Path(b_path).read_text(encoding="utf-8"))
    for key in ("referenceA", "movetimeMs", "engineArgsA"):
        if ref.get(key) != cand.get(key):
            raise ValueError(f"{key} mismatch between ref and cand: {ref.get(key)} vs {cand.get(key)}")

    ref_groups = defaultdict(list)
    cand_groups = defaultdict(list)
    for i, d in enumerate(ref["details"]):
        ref_groups[tuple(d["opening"])].append((d.get("pair", i), float(d["scoreB"])))
    for i, d in enumerate(cand["details"]):
        cand_groups[tuple(d["opening"])].append((d.get("pair", i), float(d["scoreB"])))

    if Counter({k: len(v) for k, v in ref_groups.items()}) != Counter({k: len(v) for k, v in cand_groups.items()}):
        missing = sorted(set(ref_groups) - set(cand_groups))
        extra = sorted(set(cand_groups) - set(ref_groups))
        raise ValueError(f"Opening sets differ: missing_in_cand={missing[:5]} extra_in_cand={extra[:5]}")

    pairs = []
    for opening in sorted(ref_groups):
        r_list = sorted(ref_groups[opening])
        c_list = sorted(cand_groups[opening])
        if len(r_list) != len(c_list):
            raise ValueError(f"Opening multiplicity mismatch for {opening}: {len(r_list)} vs {len(c_list)}")
        for (_, r_score), (_, c_score) in zip(r_list, c_list):
            pairs.append((r_score, c_score))

    diffs = [c_score - r_score for r_score, c_score in pairs]
    mean_diff, (lo, hi) = bootstrap_ci_mean(diffs, rounds=rounds, seed=seed)
    return {
        "refFile": str(a_path), "candFile": str(b_path),
        "refCandidate": ref.get("candidateB"), "candCandidate": cand.get("candidateB"),
        "nPairs": len(diffs), "nGames": 2 * len(diffs),
        "meanDiffPairPoints": mean_diff, "ci95PairPoints": [lo, hi],
        "meanDiffPerGame": mean_diff / 2.0, "ci95PerGame": [lo / 2.0, hi / 2.0],
        "meanDiffCpEquivalentPct": 100.0 * mean_diff / 2.0,
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--a-file", nargs="+", default=[str(DEFAULT_A)])
    ap.add_argument("--b-file", nargs="+", default=[str(DEFAULT_B)])
    ap.add_argument("--compare", nargs=2, metavar=("REF_JSON", "CAND_JSON"),
                    help="Compute paired scoreB(cand)-scoreB(ref) diff and bootstrap 95%% CI")
    ap.add_argument("--rounds", type=int, default=20000)
    ap.add_argument("--seed", type=int, default=123)
    args = ap.parse_args()
    try:
        if args.compare:
            res = paired_diff(args.compare[0], args.compare[1], rounds=args.rounds, seed=args.seed)
            print(f"Paired diff (cand scoreB - ref scoreB) over {res['nPairs']} pairs ({res['nGames']} games): "
                  f"mean diff = {res['meanDiffPairPoints']:+.4f} pair-points/pair "
                  f"({res['meanDiffPerGame']:+.4f}/game, {res['meanDiffCpEquivalentPct']:+.2f} pct-pts/game), "
                  f"95% CI=[{res['ci95PairPoints'][0]:+.4f}, {res['ci95PairPoints'][1]:+.4f}] pair-points "
                  f"(95% CI per game=[{res['ci95PerGame'][0]:+.4f}, {res['ci95PerGame'][1]:+.4f}])")
            return
        r = summarize_runs(args.a_file, args.b_file, rounds=args.rounds, seed=args.seed)
    except (OSError, ValueError, KeyError, json.JSONDecodeError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        sys.exit(2)

    print(f"sumA= {r['sumA']} sumB= {r['sumB']} sumAll= {r['sumAll']} pairs= {r['nPairs']} games= {r['nGames']}")
    print(f"L1 combined: {r['sumAll']:g} pair-points / {r['nPairs']} pairs "
          f"(= {2 * r['sumAll']:.1f} / {r['nGames']} games) = {r['scorePct']:.2f}%, "
          f"95% CI=[{r['ci95Pct'][0]:.2f}%, {r['ci95Pct'][1]:.2f}%] "
          f"(pair-points CI=[{r['ci95PairPoints'][0]:.3f}, {r['ci95PairPoints'][1]:.3f}])")


if __name__ == "__main__":
    main()
