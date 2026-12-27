#pragma once
// Pure, side-effect-free Lazy SMP reply parsing and root voting logic.
// Unit-tested standalone in tests/cpp/test_vote.cpp without engine weights or globals.
#include <algorithm>
#include <array>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

namespace v31vote {

enum class Mode { Legacy = 0, Fix2 = 1, Clean = 2 };

struct WorkerResult {
    std::string move;
    std::string pv;
    int depth = 0;
    int score = 0;
    bool hasFinal = false;
};

struct Choice {
    int bestIndex = 0;
    std::string move = "0000";
    int score = 0;
    int depth = 0;
    long long rank = 0;
};

// Parse one worker's captured stdout (`output`) and diagnostics (`diagnostics`, named cerr in searchRoot).
inline WorkerResult parseSearch(const std::string& output, const std::string& diagnostics, Mode mode) {
    WorkerResult result;
    std::istringstream out(output), diag(diagnostics);
    std::string line, word;
    if (out >> word && word == "bestmove") out >> result.move;
    while (std::getline(diag, line)) {
        if (mode == Mode::Clean) {
            const size_t fp = line.find("info string v31root ");
            if (fp != std::string::npos) {
                std::istringstream vf(line.substr(fp + 20));
                std::string w, m;
                int d = 0, s = 0;
                bool gm = false, gs = false, gd = false;
                while (vf >> w) {
                    if (w == "move") { vf >> m; gm = true; }
                    else if (w == "score") { vf >> s; gs = true; }
                    else if (w == "depth") { vf >> d; gd = true; }
                }
                if (gm && gs && gd && !m.empty()) {
                    result.move = m;
                    // Do NOT overwrite result.pv (which belongs to last completed info depth).
                    result.depth = std::max(0, d);
                    result.score = s;
                    result.hasFinal = true;
                }
                continue;
            }
        } else if (mode == Mode::Fix2) {
            const size_t fp = line.find("info string v31root ");
            if (fp != std::string::npos) {
                std::istringstream vf(line.substr(fp + 20));
                std::string w, m;
                int d = 0, s = 0;
                bool gm = false, gs = false, gd = false;
                while (vf >> w) {
                    if (w == "move") { vf >> m; gm = true; }
                    else if (w == "score") { vf >> s; gs = true; }
                    else if (w == "depth") { vf >> d; gd = true; }
                }
                if (gm && gs && gd && !m.empty()) {
                    result.move = m;
                    result.pv = m;  // legacy Fix2 compatibility
                    result.depth = d;
                    result.score = s;
                    result.hasFinal = true;
                }
                continue;
            }
        }
        std::istringstream fields(line);
        if (!(fields >> word) || word != "info" || !(fields >> word) || word != "depth") continue;
        WorkerResult iter;
        if (!(fields >> iter.depth >> word >> iter.score)) continue;
        while (fields >> word) {
            if (word == "pv") fields >> iter.pv;
        }
        result.depth = iter.depth;
        result.score = iter.score;
        result.pv = iter.pv;
    }
    return result;
}

// Vote across `count` workers and return a valid non-empty move (never empty string).
inline Choice choose(const std::array<WorkerResult, 8>& result, int count, Mode mode) {
    if (count < 1) count = 1;
    if (count > 8) count = 8;
    int best = 0;
    long long bestRank = -1000000LL;

    if (mode == Mode::Clean) {
        std::array<std::string, 8> mvDone{};
        for (int i = 0; i < count; ++i) {
            mvDone[i] = result[i].hasFinal ? result[i].move
                        : (result[i].pv.empty() ? result[i].move : result[i].pv);
        }
        // If worker 0 already produced a mated/terminal "0000" fallback, prefer concrete moves from others.
        for (int i = 0; i < count; ++i) {
            const std::string& candMv = mvDone[i];
            if (candMv.empty() || (candMv == "0000" && mvDone[0] != "0000")) continue;
            int support = 0;
            for (int j = 0; j < count; ++j) if (mvDone[j] == candMv) ++support;

            // Median score of supporters (clamped individually so no single outlier dominates).
            std::vector<int> scList;
            std::vector<int> mateList;
            int maxD = result[i].depth;
            for (int j = 0; j < count; ++j) {
                if (mvDone[j] != candMv) continue;
                maxD = std::max(maxD, result[j].depth);
                const int sc = result[j].score;
                if (sc > 29000) mateList.push_back(sc);
                else scList.push_back(std::clamp(sc, -600, 600));
            }
            int medSc = 0;
            if (!scList.empty()) {
                std::sort(scList.begin(), scList.end());
                medSc = scList[scList.size() / 2];
            } else if (!mateList.empty()) {
                medSc = 600;
            }

            long long rank = 100LL * support + 3LL * std::min(maxD, 16) + std::clamp(medSc, -600, 600) / 16;
            // Positive mate override ONLY with strict majority of ALL workers finding positive mate
            // (count=1 -> >=1, count=2 -> >=2, count=8 -> >=5). Prevents one hallucinated bound vetoing consensus.
            const int neededMate = count / 2 + 1;
            if (static_cast<int>(mateList.size()) >= neededMate) {
                const int bestMate = *std::max_element(mateList.begin(), mateList.end());
                rank = 1000000LL + bestMate;
            }
            if (rank > bestRank) { bestRank = rank; best = i; }
        }
        Choice c;
        c.bestIndex = best;
        c.move = mvDone[best];
        if (c.move.empty()) c.move = result[0].move.empty() ? "0000" : result[0].move;
        if (c.move.empty()) c.move = "0000";
        c.depth = result[best].depth;
        c.score = result[best].score;
        c.rank = bestRank;
        return c;
    }

    // Legacy / Fix2 original voting formulas preserved verbatim.
    for (int i = 0; i < count; ++i) {
        const auto& candidate = result[i];
        const std::string mvDoneI = (mode == Mode::Fix2)
            ? (candidate.hasFinal ? candidate.move : (candidate.pv.empty() ? candidate.move : candidate.pv))
            : candidate.move;
        if (mvDoneI.empty() || (mvDoneI == "0000" && (mode == Mode::Fix2 ? result[0].move : result[0].move) != "0000")) continue;
        int support = 0;
        for (int j = 0; j < count; ++j) {
            const std::string mvDoneJ = (mode == Mode::Fix2)
                ? (result[j].hasFinal ? result[j].move : (result[j].pv.empty() ? result[j].move : result[j].pv))
                : result[j].move;
            if (mvDoneJ == mvDoneI) ++support;
        }
        int bestSc = candidate.score;
        int maxD = candidate.depth;
        if (mode == Mode::Fix2) {
            for (int j = 0; j < count; ++j) {
                const std::string mvDoneJ = result[j].hasFinal ? result[j].move
                    : (result[j].pv.empty() ? result[j].move : result[j].pv);
                if (mvDoneJ == mvDoneI) {
                    maxD = std::max(maxD, result[j].depth);
                    if (result[j].depth >= candidate.depth - 1) bestSc = std::max(bestSc, result[j].score);
                }
            }
        } else {
            const int sc = candidate.pv.empty() || candidate.pv == candidate.move ? candidate.score : 0;
            const int rank = 24 * candidate.depth + 17 * support + std::clamp(sc, -1200, 1200) / 64;
            if (rank > bestRank) { bestRank = rank; best = i; }
            continue;
        }
        long long rank = 100LL * support + 3 * std::min(maxD, 16) + std::clamp(bestSc, -600, 600) / 16;
        if (bestSc > 29000) rank = 1000000LL + bestSc;
        else if (bestSc < -29000) rank = -1000000LL + bestSc;
        if (rank > bestRank) { bestRank = rank; best = i; }
    }
    Choice c;
    c.bestIndex = best;
    c.move = mode == Mode::Fix2
        ? (result[best].hasFinal ? result[best].move : (result[best].pv.empty() ? result[best].move : result[best].pv))
        : result[best].move;
    if (c.move.empty()) c.move = result[0].move.empty() ? "0000" : result[0].move;
    if (c.move.empty()) c.move = "0000";
    c.depth = result[best].depth;
    c.score = result[best].score;
    c.rank = bestRank;
    return c;
}

}  // namespace v31vote
