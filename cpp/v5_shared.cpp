#define V5_SHARED_SEARCH
#if defined(CATCHESS_V51_PRO) || defined(V31_LONG_TRACE)
#define V51_SEARCH_TRACE
#endif
#include "v5_parallel_core.inc"
#ifdef CATCHESS_V51_PRO
#include "v51_trace_output.h"
#endif

#include "v31_vote.h"

#include <array>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace {
#ifdef V3PRO_ENGINE
#define CATCHESS_SHARED_ENGINE_NAME "CatChess-V3-pro"
#else
#define CATCHESS_SHARED_ENGINE_NAME "CatChess-V3-flash-8T"
#endif

#ifdef PRO_MAX_WORKERS
constexpr int MaxWorkers = PRO_MAX_WORKERS;
#elif defined(V62_PRO_WORKERS)
constexpr int MaxWorkers = 8;
#else
constexpr int MaxWorkers = 3;
#endif

struct Reply {
    string output;
    string diagnostics;
    uint64_t nodes = 0;
#ifdef CATCHESS_V51_PRO
    v51pv::Line pv;
    int pvDepth = 0;
#endif
};

Reply execute(const string& command) {
    std::ostringstream output, diagnostics;
    processCommand(command, output, diagnostics);
    return {output.str(), diagnostics.str(), NODES
#ifdef CATCHESS_V51_PRO
        , v51pv::completed, v51pv::depth
#endif
    };
}

class SearchTeam {
    std::mutex mutex_;
    std::condition_variable ready_, finished_;
    std::vector<std::thread> helpers_;
    std::array<string, MaxWorkers> commands_;
    std::array<Reply, MaxWorkers> replies_;
    unsigned job_ = 0;
    int initialized_ = 0;
    int remaining_ = 0;
    bool closing_ = false;

    void work(int index) {
        std::unique_lock<std::mutex> lock(mutex_, std::defer_lock);
        v4WorkerId = index;
#ifdef V62_PRO_WORKERS
        proDepthOffset = index == 0 ? 0 : 1;
#endif
        initializeWorker();
        lock.lock();
        ++initialized_;
        finished_.notify_one();
        unsigned seen = 0;
        while (true) {
            ready_.wait(lock, [&] { return closing_ || seen != job_; });
            if (closing_) return;
            seen = job_;
            const string command = commands_[index];
            lock.unlock();
            Reply reply = execute(command);
            lock.lock();
            replies_[index] = std::move(reply);
            if (--remaining_ == 0) finished_.notify_one();
        }
    }

    void close() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closing_ = true;
        }
        ready_.notify_all();
        for (auto& helper : helpers_) helper.join();
    }

public:
    explicit SearchTeam(int count) {
        initializeWorker();
        helpers_.reserve(count - 1);
        for (int index = 1; index < count; ++index)
            helpers_.emplace_back([this, index] { work(index); });
        std::unique_lock<std::mutex> lock(mutex_);
        finished_.wait(lock, [&] { return initialized_ == count - 1; });
    }

    ~SearchTeam() { close(); }

    const std::array<Reply, MaxWorkers>& run(std::array<string, MaxWorkers> commands) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            commands_ = std::move(commands);
            remaining_ = int(helpers_.size());
            ++job_;
        }
        ready_.notify_all();
        v4WorkerId = 0;
#ifdef V62_PRO_WORKERS
        proDepthOffset = 0;
#endif
        replies_[0] = execute(commands_[0]);
        std::unique_lock<std::mutex> lock(mutex_);
        finished_.wait(lock, [&] { return remaining_ == 0; });
        return replies_;
    }
};

std::array<string, MaxWorkers> allocateSearch(const string& line, int count) {
    std::array<string, MaxWorkers> commands;
    commands.fill(line);
#ifdef V62_PRO_WORKERS
    (void)count;
    return commands;
#else
    std::istringstream fields(line);
    string option;
    while (fields >> option) {
        if (option != "nodes") continue;
        long long budget;
        if (!(fields >> budget) || budget <= 0) budget = 100000;
        const string prefix = line.substr(0, line.find("nodes"));
        string suffix;
        std::getline(fields, suffix);
        for (int i = 0; i < count; ++i) {
            const long long share = budget / count + (i < budget % count);
            commands[i] = share ? prefix + "nodes " + std::to_string(share) + suffix : "";
        }
        break;
    }
    return commands;
#endif
}

v31vote::Mode voteMode() {
#ifdef V31_VOTE_CLEAN
    return v31vote::Mode::Clean;
#elif defined(V31_VOTE_FIX2) || defined(V31_VOTE_FIX3) || defined(V31_VOTE_FIX4)
    return v31vote::Mode::Fix2;
#else
    return v31vote::Mode::Legacy;
#endif
}

void search(SearchTeam& team, const string& line, int count) {
    static_assert(MaxWorkers <= 8, "v31_vote choose supports up to 8 workers");
    const auto start = chrono::steady_clock::now();
    const auto& replies = team.run(allocateSearch(line, count));
    const v31vote::Mode mode = voteMode();
    std::array<v31vote::WorkerResult, 8> arr{};
    uint64_t nodes = 0;
    for (int i = 0; i < count; ++i) {
        arr[i] = v31vote::parseSearch(replies[i].output, replies[i].diagnostics, mode);
        if (!arr[i].move.empty()) nodes += replies[i].nodes;
    }
    const auto choice = v31vote::choose(arr, count, mode);
    const string chosenMove = choice.move.empty() ? "0000" : choice.move;
    const int answerDepth = choice.depth, answerScore = choice.score;

#ifdef V31_ROOT_TRACE
    for (int i = 0; i < count; ++i) {
        std::cerr << "info string v31trace worker " << i << " selected " << (i == choice.bestIndex)
                  << " move " << arr[i].move << " depth " << arr[i].depth
                  << " pv " << arr[i].pv << " score " << arr[i].score << '\n';
        std::istringstream diag(replies[i].diagnostics);
        for (string entry; std::getline(diag, entry);)
            if (entry.rfind("info string v31", 0) == 0 || entry.rfind("info depth ", 0) == 0)
                std::cerr << "info string v31worker " << i << ' ' << entry << '\n';
    }
#endif
    {
        std::istringstream diag(replies[choice.bestIndex].diagnostics);
        string dl;
        while (std::getline(diag, dl))
            if (dl.rfind("info string threatplan", 0) == 0) std::cerr << dl << '\n';
    }
#if defined(V31_PLAN_STATS) || defined(V31_LONG_VERIFY)
    {
        std::istringstream diag(replies[0].diagnostics);
        for (string line; std::getline(diag, line);)
            if (line.rfind("info string v31", 0) == 0) std::cerr << line << '\n';
    }
#endif
    const auto elapsed = chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now() - start).count();
    if (answerDepth)
        std::cerr << "info depth " << answerDepth << " score " << answerScore
                  << " nodes " << nodes << " time " << elapsed
                  << " nps " << (elapsed ? nodes * 1000 / elapsed : 0) << '\n';
#ifdef CATCHESS_V51_PRO
    v51::trace(std::cout, parseMove(chosenMove), replies[choice.bestIndex].pv, replies[choice.bestIndex].pvDepth);
#endif
    std::cout << "bestmove " << chosenMove << std::endl;
}
}  // namespace

int main(int argc, char** argv) {
    int count = MaxWorkers;
    if (argc == 3 && string(argv[1]) == "--threads") {
        char* end = nullptr;
        const long requested = std::strtol(argv[2], &end, 10);
        if (!end || *end || requested < 1 || requested > MaxWorkers) {
            std::cerr << "info string --threads expects 1.." << MaxWorkers << std::endl;
            return 1;
        }
        count = int(requested);
    } else if (argc != 1) {
        std::cerr << "usage: " << CATCHESS_SHARED_ENGINE_NAME << " [--threads 1.." << MaxWorkers << "]" << std::endl;
        return 1;
    }

    // Standard UCI threading model:
    // - Main thread = I/O reader. Handles `uci`, `isready`, `stop`, `quit` immediately without blocking.
    // - Single persistent engineThread owns worker-0 thread_local state (board, history, continuation
    //   storage) for its entire lifetime and executes position/ucinewgame/go tasks strictly FIFO.
    // - `stop` merely sets shared atomic g_stopSearch; engineThread finishes search and prints bestmove.
    std::mutex taskMtx;
    std::condition_variable taskCv;
    std::vector<std::function<void()>> tasks;
    bool closing = false;
    std::atomic<bool> searching{false};

    SearchTeam team(count);

    std::thread engineThread([&]() {
        initializeWorker();
        v4WorkerId = 0;
#ifdef V62_PRO_WORKERS
        proDepthOffset = 0;
#endif
        while (true) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(taskMtx);
                taskCv.wait(lock, [&] { return closing || !tasks.empty(); });
                if (tasks.empty()) {
                    if (closing) return;
                    continue;
                }
                task = std::move(tasks.front());
                tasks.erase(tasks.begin());
            }
            task();
        }
    });

    auto post = [&](std::function<void()> fn) {
        std::lock_guard<std::mutex> lock(taskMtx);
        if (!closing) tasks.push_back(std::move(fn));
        taskCv.notify_one();
    };

    string line;
    while (std::getline(std::cin, line)) {
        std::istringstream fields(line);
        string command;
        fields >> command;
        if (command == "quit") {
            g_stopSearch.store(true, std::memory_order_relaxed);
            {
                std::lock_guard<std::mutex> lock(taskMtx);
                closing = true;
                tasks.clear();
            }
            taskCv.notify_all();
            break;
        }
        if (command == "stop") {
            g_stopSearch.store(true, std::memory_order_relaxed);
            continue;
        }
        if (command == "isready") {
            if (searching.load(std::memory_order_relaxed)) {
                std::cout << "readyok" << std::endl;  // non-blocking during active search
            } else {
                post([]() { std::cout << "readyok" << std::endl; });  // FIFO fence after prior position
            }
            continue;
        }
        if (command == "uci") {
#ifdef ENGINE_BUILD_ID
            std::cout << "id name " << ENGINE_BUILD_ID << "\n";
#else
            std::cout << "id name " << CATCHESS_SHARED_ENGINE_NAME << "\n";
#endif
            std::cout << "id author GeoLite / CatChess\n"
                      << "info string shared geometric search, " << count << " threads\n"
                      << "uciok" << std::endl;
            continue;
        }
        if (command == "go") {
            post([&, goLine = line, count]() {
                g_stopSearch.store(false, std::memory_order_relaxed);
                searching.store(true, std::memory_order_relaxed);
                search(team, goLine, count);
                searching.store(false, std::memory_order_relaxed);
            });
        } else if (command == "position" || command == "ucinewgame") {
            post([&, line, command]() {
                if (command == "ucinewgame") sharedTable.clear();
                std::array<string, MaxWorkers> commands;
                commands.fill(line);
                const auto& reply = team.run(std::move(commands))[0];
                if (!reply.diagnostics.empty()) std::cerr << reply.diagnostics;
                if (!reply.output.empty()) std::cout << reply.output << std::flush;
            });
        } else {
            post([line]() { processCommand(line, std::cout, std::cerr); });
        }
    }
    if (engineThread.joinable()) engineThread.join();
    return 0;
}
