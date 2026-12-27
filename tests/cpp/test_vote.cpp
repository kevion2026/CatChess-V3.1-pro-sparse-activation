#include "v31_vote.h"
#include <cassert>
#include <iostream>

using namespace v31vote;

int main() {
    // 1. parseSearch FIX2 order independence and pv non-overwrite check.
    {
        const std::string out = "bestmove h2e2\n";
        const std::string diag1 =
            "info depth 8 score 42 nodes 100 time 30 nps 3000 pv h2e2 b9c7\n"
            "info string v31root move g3g4 score 55 depth 8\n";
        auto r = parseSearch(out, diag1, Mode::Fix2);
        assert(r.hasFinal && r.move == "g3g4" && r.score == 55 && r.depth == 8);

        const std::string diag2 = "info string v31root depth 5 score 29990 move e2e9\n";
        auto r2 = parseSearch(out, diag2, Mode::Fix2);
        assert(r2.move == "e2e9" && r2.score == 29990 && r2.depth == 5);

        auto rc = parseSearch(out, diag1, Mode::Clean);
        assert(rc.hasFinal && rc.move == "g3g4" && rc.pv == "h2e2");  // pv from completed info kept
    }

    // 2. Single worker's hallucinated mate score (>29000) cannot override 3-worker consensus in Clean,
    //    whereas legacy Fix2 allows it (documents fixed defect).
    {
        std::array<WorkerResult, 8> w{};
        for (int i = 0; i < 3; ++i) { w[i].move = "b2e2"; w[i].score = 80; w[i].depth = 8; w[i].hasFinal = true; }
        w[3].move = "h2e2"; w[3].score = 29500; w[3].depth = 8; w[3].hasFinal = true;
        auto cClean = choose(w, 4, Mode::Clean);
        assert(cClean.move == "b2e2");
        auto cFix = choose(w, 4, Mode::Fix2);
        assert(cFix.move == "h2e2");
    }

    // 3. Strict-majority mate (3 of 4 = majority) DOES get priority in Clean; 2 of 4 does not.
    {
        std::array<WorkerResult, 8> w{};
        for (int i = 0; i < 3; ++i) { w[i].move = "b2e2"; w[i].score = 29900 - i; w[i].depth = 10; w[i].hasFinal = true; }
        w[3].move = "h2e2"; w[3].score = 300; w[3].depth = 10; w[3].hasFinal = true;
        assert(choose(w, 4, Mode::Clean).move == "b2e2");
        w[2].move = "h2e2"; w[2].score = 300;  // now 2 vs 2 on M mate -> support 2 normal vs support 2 normal
        auto c2 = choose(w, 4, Mode::Clean);
        assert(c2.move == "b2e2" || c2.move == "h2e2");  // tie decided cleanly, never crashes/empty
    }

    // 4. Median score aggregation: one outlier supporter's inflated LMR bound score doesn't skew consensus.
    {
        std::array<WorkerResult, 8> w{};
        // M supported by 2 workers (scores 100, 100); N supported by 1 worker with 600.
        // Under median M has medSc 100 vs N 600 -> N rank advantage ~31 + depth diff.
        w[0].move = "m1"; w[0].score = 100; w[0].depth = 9; w[0].hasFinal = true;
        w[1].move = "m1"; w[1].score = 100; w[1].depth = 9; w[1].hasFinal = true;
        w[2].move = "n1"; w[2].score = 600; w[2].depth = 1; w[2].hasFinal = true;
        assert(choose(w, 3, Mode::Clean).move == "m1");  // support 2 beats support 1
    }

    // 5. No iteration completed -> depth 0 honest record, fallback never returns empty move.
    {
        std::array<WorkerResult, 8> w{};
        for (int i = 0; i < 2; ++i) {
            w[i] = parseSearch("bestmove c3c4\n",
                               "info string v31root move c3c4 score 12 depth 0\n", Mode::Clean);
            assert(w[i].depth == 0);
        }
        auto c = choose(w, 2, Mode::Clean);
        assert(c.move == "c3c4");
        std::array<WorkerResult, 8> emptyW{};
        assert(!choose(emptyW, 2, Mode::Clean).move.empty());
    }

    // 6. Legacy single-thread parity sanity: worker 0 chosen.
    {
        std::array<WorkerResult, 8> w{};
        w[0].move = "h2e2"; w[0].pv = "h2e2"; w[0].depth = 9; w[0].score = 33;
        assert(choose(w, 1, Mode::Legacy).move == "h2e2");
        assert(choose(w, 1, Mode::Fix2).move == "h2e2");
        assert(choose(w, 1, Mode::Clean).move == "h2e2");
    }

    std::cout << "All v31_vote unit tests passed.\n";
    return 0;
}
