#pragma once
// V9 opponent-response prediction tree.
//
// Deterministic shallow prediction run before the root search:
//   1. try each legal root move on the raw board (no hash/history mutation);
//   2. enumerate the opponent's legal replies, predict their best capture by
//      SEE and detect proved mate-in-1 replies;
//   3. flag material loss and mate threat, with a tactical-sacrifice exception
//      (immediate recapture with >= equal net SEE, or our mate-in-1);
//   4. reorder root moves safely: proved mate-in-1 blunders are dropped only
//      when a safe alternative exists; material losses are only down-ordered
//      and never deleted, so genuine sacrifices remain fully searchable.
//
// It never adds a static score residual and never calls makeMove/unmakeMove,
// so search board/key/accumulator/history state is bit-for-bit untouched.
#ifdef V9_PREDICT_TREE
namespace v9pred {

struct Info {
    int move = 0;
    int bestReply = 0;
    int materialLoss = 0;
    bool mateThreat = false;      // opponent has proved mate-in-1 after our move
    bool opponentStuck = false;   // opponent has no legal reply (we mate them)
    bool sacrificeAllowed = false;
    bool givesCheck = false;
    bool opponentCheck = false;       // opponent can answer our move with check
    bool quietForkThreat = false;     // opponent quiet move forks >=2 valuable pieces
    int opponentCheckReplies = 99;    // our legal replies after opponent's best check
    int forkGain = 0;
    int penalty = 0;                  // lower is better for root ordering
};

struct RawUndo { int8_t piece; int8_t cap; };

inline RawUndo rawApply(int mv) {
    const int f = mv / 100, t = mv % 100;
    RawUndo u{B[f], B[t]};
    B[t] = B[f];
    B[f] = 0;
    return u;
}
inline void rawRevert(int mv, RawUndo u) {
    const int f = mv / 100, t = mv % 100;
    B[f] = u.piece;
    B[t] = u.cap;
}

inline int seeGain(int mv) {
    const int from = mv / 100, target = mv % 100;
    const int piece = B[from], victim = B[target];
    if (!piece || !victim) return 0;
    int8_t saved[90];
    memcpy(saved, B, sizeof(B));
    int gain[32], n = 0;
    gain[0] = proValue(victim);
    B[from] = 0;
    B[target] = int8_t(piece);
    int side = piece > 0 ? BLACK : RED;
    while (n < 30 && abs(B[target]) != KING) {
        const int attacker = proLeastAttacker(target, side);
        if (attacker < 0) break;
        gain[n + 1] = proValue(B[target]) - gain[n];
        ++n;
        B[target] = B[attacker];
        B[attacker] = 0;
        side = -side;
    }
    while (n) {
        gain[n - 1] = -std::max(-gain[n - 1], gain[n]);
        --n;
    }
    const int result = gain[0];
    memcpy(B, saved, sizeof(B));
    return result;
}

inline bool sideHasLegalMove(int side) {
    int moves[128];
    const int n = genPseudo(side, moves);
    LegalProbe probe(side);
    for (int i = 0; i < n; ++i)
        if (probe.legal(moves[i])) return true;
    return false;
}

// True if attackerSide has a legal move after which the defender has no legal
// reply (checkmate or xiangqi stalemate, both wins for the mover).
inline bool hasMateInOneFor(int attackerSide) {
    const int defenderSide = other(attackerSide);
    int moves[128];
    const int n = genPseudo(attackerSide, moves);
    LegalProbe probe(attackerSide);
    for (int i = 0; i < n; ++i) {
        const int mv = moves[i];
        if (!probe.legal(mv)) continue;
        RawUndo u = rawApply(mv);
        bool mate = false;
        if (inCheck(defenderSide)) mate = !sideHasLegalMove(defenderSide);
        rawRevert(mv, u);
        if (mate) return true;
    }
    return false;
}

inline int countLegalMovesFor(int side) {
    int moves[128];
    const int n = genPseudo(side, moves);
    LegalProbe probe(side);
    int count = 0;
    for (int i = 0; i < n; ++i)
        if (probe.legal(moves[i])) ++count;
    return count;
}

// Fast opponent-intent scan after a quiet enemy move: count our big pieces
// (horse/cannon/rook) that are currently attacked profitably by the enemy.
// A single attacked piece can usually be saved on our turn; two or more
// profitable targets mean the enemy has created a fork/double threat that a
// static evaluation and shallow reduction can easily miss.
inline int forkGainFor(int defenderSide) {
    const int enemy = other(defenderSide);
    int total = 0, count = 0;
    for (int s = 0; s < 90; ++s) {
        const int p = B[s];
        if (p * defenderSide <= 0) continue;
        const int a = abs(p);
        if (a != HORSE && a != ROOK && a != CANNON) continue; // horse, rook, cannon (CANNON=6 was excluded)
        if (!attacked(s, enemy)) continue;
        const int attacker = proLeastAttacker(s, enemy);
        if (attacker < 0) continue;
        // Threat gain of enemy's capture is its SEE exchange net gain, NOT (our piece - our defender).
        const int gain = seeGain(attacker * 100 + s);
        if (gain < 150) continue;
        total += gain;
        if (++count >= 2) break;
    }
    return count >= 2 ? total : 0;
}

inline Info predictAfterMove(int mv) {
    Info r;
    r.move = mv;
    const int ourSide = us;
    const int oppSide = other(us);
    const int capturedBefore = B[mv % 100] ? proValue(B[mv % 100]) : 0;
    RawUndo rootUndo = rawApply(mv);
    r.givesCheck = inCheck(oppSide);
    int oppMoves[128];
    const int on = genPseudo(oppSide, oppMoves);
    LegalProbe oppProbe(oppSide);
    int legalCount = 0;
    int bestCap = 0;
    int bestCapGain = 0;
    bool mate = false;
    int mateMove = 0;
    bool opponentCheck = false;
    bool quietForkThreat = false;
    int opponentCheckReplies = 99;
    int forkGain = 0;
    for (int i = 0; i < on; ++i) {
        const int om = oppMoves[i];
        if (!oppProbe.legal(om)) continue;
        ++legalCount;
        const bool isCapture = B[om % 100] != 0;
        if (isCapture) {
            const int g = seeGain(om);
            if (g > bestCapGain) {
                bestCapGain = g;
                bestCap = om;
            }
        }
        // Inspect the opponent's reply for immediate mate, forcing check, or
        // a quiet fork against two of our valuable pieces.
        RawUndo u = rawApply(om);
        if (inCheck(ourSide)) {
            opponentCheck = true;
            const int replies = countLegalMovesFor(ourSide);
            if (replies < opponentCheckReplies) opponentCheckReplies = replies;
            if (!replies) {
                mate = true;
                mateMove = om;
            }
        } else if (!isCapture) {
            const int fg = forkGainFor(ourSide);
            if (fg > forkGain) forkGain = fg;
        }
        rawRevert(om, u);
        if (mate) break;
    }
    r.opponentCheck = opponentCheck;
    r.opponentCheckReplies = opponentCheck ? opponentCheckReplies : 99;
    r.forkGain = forkGain;
    r.quietForkThreat = forkGain >= 800;
    if (legalCount == 0) {
        r.opponentStuck = true;
        r.penalty = -900000;
        rawRevert(mv, rootUndo);
        return r;
    }
    if (mate) {
        // Net material swing from the opponent's mate reply still matters only
        // as a flag; the mate threat itself is decisive.
        r.mateThreat = true;
        r.bestReply = mateMove;
        r.materialLoss = std::max(0, (bestCapGain > 0 ? bestCapGain : 0) - capturedBefore);
        r.penalty = 800000;
        rawRevert(mv, rootUndo);
        return r;
    }
    r.bestReply = bestCap;
    const int oppCapGain = bestCapGain > 0 ? bestCapGain : 0;
    // Material gain from our own capture must be netted against the opponent's
    // predicted capture; otherwise every normal exchange would look like a blunder.
    r.materialLoss = std::max(0, oppCapGain - capturedBefore);
    if (r.materialLoss >= 140) {
        // Tactical sacrifice exception: after the opponent's predicted best
        // capture, check whether our immediate counter-capture recovers the
        // material (including what our move already captured), or whether we
        // can deliver mate-in-1 ourselves.
        RawUndo capUndo = rawApply(bestCap);
        int ourMoves[128];
        const int mn = genPseudo(ourSide, ourMoves);
        LegalProbe ourProbe(ourSide);
        int bestCounterGain = 0;
        for (int i = 0; i < mn; ++i) {
            const int om = ourMoves[i];
            if (!ourProbe.legal(om)) continue;
            if (B[om % 100]) {
                const int g = seeGain(om);
                if (g > bestCounterGain) bestCounterGain = g;
            }
        }
        bool allowed = (capturedBefore + bestCounterGain >= oppCapGain - 40);
        if (!allowed) allowed = hasMateInOneFor(ourSide);
        rawRevert(bestCap, capUndo);
        r.sacrificeAllowed = allowed;
    }
    if (r.sacrificeAllowed) {
        r.penalty = -30000; // keep valid tactical sacrifices near the front
    } else if (r.materialLoss >= 140) {
        // Suspected material blunder: down-order only, never delete.
        r.penalty = 18000 + r.materialLoss * 4 - (r.givesCheck ? 12000 : 0);
    } else {
        r.penalty = 0;
    }
    if (r.givesCheck) r.penalty -= 5000;
    if (r.opponentCheck) {
        if (r.opponentCheckReplies <= 1) r.penalty += 5000;
        else if (r.opponentCheckReplies <= 2) r.penalty += 2000;
        else r.penalty += 600;
    }
    if (r.quietForkThreat) r.penalty += 2200 + std::min(3000, r.forkGain * 2);
    rawRevert(mv, rootUndo);
    return r;
}

inline bool tacticalDanger(int side) {
    if (inCheck(side)) return true;
    const int enemy = other(side);
    for (int s = 0; s < 90; ++s) {
        const int p = B[s];
        if (p * side <= 0) continue;
        const int a = abs(p);
        if (a != HORSE && a != CANNON && a != ROOK) continue;
        if (attacked(s, enemy)) return true;
    }
    return false;
}

#ifdef V31_PREDICT_SHADOW
struct ShadowReply {
    int reply = 0;
    bool evaluated = false;
    bool risk = false;
    float dynamicCp = 0.f;
};

inline ShadowReply shadowAfterMove(int move, bool force) {
    Undo root;
    makeMove(move, root);
    v31uni::ready = false;
    v31uni::armed = true;
    v31uni::forceProbe = force;
    evalPosUncached(us);
    v31uni::armed = false;
    v31uni::forceProbe = false;

    ShadowReply result;
    if (v31uni::ready) {
        result.evaluated = true;
        result.dynamicCp = v31uni::last.dynamicCp;
        float best = -1e30f;
        int replies[128];
        const int count = genLegal(us, replies);
        for (int i = 0; i < count; ++i) {
            const int reply = replies[i];
            const float score = v31uni::last.from[reply / 100] + v31uni::last.to[reply % 100];
            if (score > best) {
                best = score;
                result.reply = reply;
            }
        }
        if (result.reply) {
            const bool capture = B[result.reply % 100] != 0;
            const int gain = capture ? seeGain(result.reply) : 0;
            const RawUndo undo = rawApply(result.reply);
            const int defender = other(us);
            const bool forced = inCheck(defender) && countLegalMovesFor(defender) <= 2;
            result.risk = gain - (root.cap ? proValue(root.cap) : 0) >= 140 ||
                          forced || (!capture && forkGainFor(defender) > 0);
            rawRevert(result.reply, undo);
        }
    }
    v31uni::ready = false;
    unmakeMove(move, root);
    return result;
}
#endif

// Root intervention: drop only proved mate-in-1 blunders when a safe move
// exists. Surviving moves are stably ordered by predicted penalty (safe first,
// valid sacrifices kept near the front), and risky moves are flagged full-depth
// so the search verifies them instead of reducing them away. No sound move is
// ever deleted.
struct RootPriority {
    int penalty = 0;
    bool protectedMove = false;
};

inline int orderRoot(int* moves, int n, bool* fullDepth = nullptr,
                     RootPriority* priority = nullptr) {
    if (n <= 1) {
        if (fullDepth && n == 1) fullDepth[0] = false;
        if (priority && n == 1) priority[0] = {};
        return n;
    }
    Info infos[128];
    for (int i = 0; i < n; ++i) infos[i] = predictAfterMove(moves[i]);
    bool anySafe = false;
    for (int i = 0; i < n; ++i) if (!infos[i].mateThreat) { anySafe = true; break; }
    int outMoves[128];
    bool outFull[128]{};
    RootPriority outPriority[128];
    int cnt = 0;
    for (int i = 0; i < n; ++i) {
        if (anySafe && infos[i].mateThreat) continue;
        const bool fd = infos[i].sacrificeAllowed || infos[i].materialLoss >= 140 ||
                        infos[i].quietForkThreat ||
                        (infos[i].opponentCheck && infos[i].opponentCheckReplies <= 2);
        // Stable insertion sort by predicted penalty.
        int pos = cnt;
        while (pos > 0 && outPriority[pos - 1].penalty > infos[i].penalty) {
            outMoves[pos] = outMoves[pos - 1];
            outFull[pos] = outFull[pos - 1];
            outPriority[pos] = outPriority[pos - 1];
            --pos;
        }
        outMoves[pos] = infos[i].move;
        outFull[pos] = fd;
        outPriority[pos] = {infos[i].penalty, fd || infos[i].givesCheck || infos[i].opponentStuck};
        ++cnt;
    }
    for (int i = 0; i < cnt; ++i) {
        moves[i] = outMoves[i];
        if (fullDepth) fullDepth[i] = outFull[i];
        if (priority) priority[i] = outPriority[i];
    }
    return cnt;
}

} // namespace v9pred
#endif
