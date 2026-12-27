// Pro's search uses the same board, trained geometry network and move rules.
// Flash keeps its original search. This file is included by xq.cpp.
#pragma once
#ifdef PRO2_SEARCH_TEST
#include <cassert>
#endif
#ifdef V8_OPENING_BOOK
#include "opening_book.h"
namespace v8book {
inline int lookup(uint64_t key) {
  int lo = 0, hi = openingbook::count - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) >> 1;
    const auto& e = openingbook::entries[mid];
    if (e.key == key) return e.move;
    if (e.key < key) lo = mid + 1; else hi = mid - 1;
  }
  return 0;
}
} // namespace v8book
#endif

static_assert(sizeof(TTEntry) == 16);
// Mate-probe budget.  The probe runs before iterative deepening and, in the worst case,
// spends its whole budget before the first search node.  The defaults reproduce the
// shipped V6.2/V7 preview values (min(50, ms/12), 6000 nodes).
#ifndef V6_MATE_PROBE_DIV
#define V6_MATE_PROBE_DIV 12
#endif
#ifndef V6_MATE_PROBE_MAX_MS
#define V6_MATE_PROBE_MAX_MS 50
#endif
#ifndef V6_MATE_PROBE_NODES
#define V6_MATE_PROBE_NODES 6000
#endif
#ifdef V6_BIGNODE
// Big-node predictor: ranks coarse move groups from the embedding lanes so the search can expand
// the strongest groups' moves first and re-query the predictor when a node fails low.
#include "v6_bignode.h"
#endif
static CATCHESS_WORKER_STATE int v4WorkerId=0;
#ifdef V62_PRO_WORKERS
// Per-worker deepening offset, set once at startup. Thread-local so each worker keeps
// its own; the answering worker (id 0) stays at 0 and behaves exactly like V6.2-flash.
static CATCHESS_WORKER_STATE int proDepthOffset=0;
#endif
static CATCHESS_WORKER_STATE uint8_t proGeneration = 0;
static CATCHESS_WORKER_STATE int proStatic[MAXPLY + 2];
static CATCHESS_WORKER_STATE int proPiece[MAXPLY + 2];
#ifdef V31_LONG_TRACE
static CATCHESS_WORKER_STATE int v31WatchedReply = 0;
static string moveStr(int move);
#endif
#ifdef V31_LONG_VERIFY
static CATCHESS_WORKER_STATE bool v31LongProbe = false;
static CATCHESS_WORKER_STATE int v31ProbeReply = 0;
#ifndef V31_VERIFY_PERCENT
#define V31_VERIFY_PERCENT 6
#endif
#ifndef V31_VERIFY_DEPTH
#define V31_VERIFY_DEPTH 8
#endif
#endif
#ifdef V31_DYNAMIC_PLAN
struct V31LineEvidence {
  int move = 0;
  bool repetition = false;
};
static CATCHESS_WORKER_STATE V31LineEvidence v31Line[MAXPLY + 2];
static CATCHESS_WORKER_STATE bool v31TrackLine = false;
static CATCHESS_WORKER_STATE int v31ReplyHint = 0;
static CATCHESS_WORKER_STATE bool v31OpeningCycle = false;
#endif
#ifdef V4_CAPTURE_HISTORY
static CATCHESS_WORKER_STATE int16_t v4CaptureHistory[14][90][8];
static int v4CaptureScore(int move){return v4CaptureHistory[pidx(B[move/100])-1][move%100][abs(B[move%100])];}
static void v4CaptureUpdate(int move,int bonus){auto& h=v4CaptureHistory[pidx(B[move/100])-1][move%100][abs(B[move%100])];h+=bonus-int(h)*abs(bonus)/16384;}
#endif
#ifndef V3_CONTEMPT
#define V3_CONTEMPT 0
#endif
static CATCHESS_WORKER_STATE int proRootSide;
static int proDrawValue(){return us==proRootSide?-V3_CONTEMPT:V3_CONTEMPT;}
#if defined(V31_VERIFY_CHECK_CYCLES) || defined(V31_VERIFY_CYCLE_EXITS) || defined(V31_SEARCH_CHECK_CYCLES)
struct V31Cycle { int checker = 0; int nextMove = 0; };
static V31Cycle v31Cycle(int ply) {
  int distance = 2;
  const int limit = min(histLen - repStart, HIST_SIZE - 2);
  while (distance <= limit && keyHist[(histLen - distance) & HIST_MASK] != KEY) distance += 2;
  if (distance > limit) return {};

  // Rewind only a temporary board. A repeated segment after repStart contains no captures.
  int8_t position[90];
  std::copy_n(B, 90, position);
  bool checks[2] = {true, true};
  int side = us;
  int nextMove = 0;
  for (int back = 0; back < distance; ++back) {
    const int mover = -side;
    const int king = int(std::find(position, position + 90, int8_t(KING * side)) - position);
    if (king == 90) return {};
    checks[mover == RED ? 0 : 1] &= v4check::checked(position, king, side);
    if (!checks[0] && !checks[1]) return {};
    const int index = ply - 1 - back;
    const int gameIndex = histLen - 1 - back;
    if (index < 0 && (gameIndex < 0 || gameIndex >= gameHistLen ||
                      gameKeyHist[gameIndex + 1] != keyHist[(gameIndex + 1) & HIST_MASK]))
      return {};
    const int move = index >= 0 ? plyMove[index] : gameMoveHist[gameIndex];
    if (!move || position[move / 100] || position[move % 100] * mover <= 0)
      return {};
    nextMove = move;
    position[move / 100] = position[move % 100];
    position[move % 100] = 0;
    side = mover;
  }
  if (checks[0] == checks[1]) return {};
  return {checks[0] ? RED : -RED, nextMove};
}
#endif
#if defined(V31_SEARCH_CHECK_CYCLES) || defined(V31_CYCLE_RULE_SCORE)
// Propagate history dependence through every searched child, including PVS
// scouts and speculative searches, before deciding whether to store a bound.
static CATCHESS_WORKER_STATE bool v31RootHistoryFlag = false;
static CATCHESS_WORKER_STATE bool* v31HistoryDependent = &v31RootHistoryFlag;
struct V31HistoryScope {
  bool* parent = v31HistoryDependent;
  bool dependent = false;
  V31HistoryScope() { v31HistoryDependent = &dependent; }
  ~V31HistoryScope() {
    v31HistoryDependent = parent;
    if (dependent && parent) *parent = true;
  }
};
#endif
#ifdef V31_VERIFY_CHECK_CYCLES
static CATCHESS_WORKER_STATE int v31CheckCycles = 0;
#endif
#if defined(V31_VERIFY_CHECK_CYCLES) || defined(V31_SEARCH_CHECK_CYCLES) || defined(V31_CYCLE_RULE_SCORE)
static int proCycleValue(int ply) {
#ifdef V31_CYCLE_RULE_SCORE
#ifdef V31_LONG_VERIFY
  if (v31LongProbe) return proDrawValue();
#endif
  if (v31HistoryDependent) *v31HistoryDependent = true;
  const int viol = cycleRuleViolatorFromHistory();
  if (viol == RED || viol == BLACK) {
#ifdef V31_CYCLE_LOSS_SCORE
    const int penalty = V31_CYCLE_LOSS_SCORE;
#else
    const int penalty = 2500;
#endif
    return viol == us ? -penalty : penalty;
  }
  return proDrawValue();
#elif defined(V31_SEARCH_CHECK_CYCLES)
  *v31HistoryDependent = true;
#if defined(V31_LONG_VERIFY) && !defined(V31_VERIFY_CHECK_CYCLES)
  if (v31LongProbe) return proDrawValue();
#endif
  const auto cycle = v31Cycle(ply);
  if (!cycle.checker) return proDrawValue();
#ifdef V31_CHECK_CYCLES_ONLY_OPPONENT
  if (cycle.checker == us) return proDrawValue();
#endif
#ifdef V31_CHECK_CYCLES_ONLY_SELF
  if (cycle.checker != us) return proDrawValue();
#endif
#ifdef V31_VERIFY_CHECK_CYCLES
  int penalty = 1800;
  if (!v31LongProbe) penalty = V31_SEARCH_CHECK_PENALTY;
  else ++v31CheckCycles;
#else
  int penalty = V31_SEARCH_CHECK_PENALTY;
#endif
  return cycle.checker == us ? -penalty : penalty;
#else
  if (!v31LongProbe) return proDrawValue();
  const auto cycle = v31Cycle(ply);
  if (!cycle.checker) return proDrawValue();
#ifdef V31_CHECK_CYCLES_ONLY_OPPONENT
  if (cycle.checker == us) return proDrawValue();
#endif
#ifdef V31_CHECK_CYCLES_ONLY_SELF
  if (cycle.checker != us) return proDrawValue();
#endif
  if (v31LongProbe) ++v31CheckCycles;
  return cycle.checker == us ? -1800 : 1800;
#endif
}
#else
static int proCycleValue(int) { return proDrawValue(); }
#endif

static bool proUseTtBounds() {
#ifdef V31_LONG_VERIFY
  return !v31LongProbe;
#else
  return true;
#endif
}

#if defined(V31_VERIFY_CHECK_CYCLES) || defined(V31_SEARCH_CHECK_CYCLES) || defined(V31_CYCLE_RULE_SCORE)
static const char* proCycleSource(int value) {
  return value == proDrawValue() ? "repetition" : "check-cycle";
}
#else
static const char* proCycleSource(int) { return "repetition"; }
#endif
#ifdef V3_CORRECTION
static CATCHESS_WORKER_STATE int16_t v3Correction[2][16384];
static int correctedEval(int raw) {return raw+v3Correction[us==RED?0:1][STRUCTKEY&16383]/128;}
static void updateCorrection(int raw,int value,int depth) {
  int16_t& h=v3Correction[us==RED?0:1][STRUCTKEY&16383];
  const int target=clamp((value-raw)*128,-16384,16384),weight=min(32,depth*depth+1);
  h=clamp((int(h)*(256-weight)+target*weight)/256,-16384,16384);
}
#else
static int correctedEval(int raw) {return raw;}
#endif
using ContinuationHistory = int16_t[14][90][14][90];
#if defined(CATCHESS_V51_FLASH) || defined(CATCHESS_V52)
#ifdef V5_SHARED_SEARCH
// 多线程共享置换表模式下每个搜索线程必须独占续步历史：
// 全局表会被其它线程同时写入，既破坏启发式排序，也引入数据竞争。
static CATCHESS_WORKER_STATE int16_t continuationHistory[65536];
#else
static int16_t continuationHistory[65536];
#endif
static int16_t& continuationEntry(int priorPiece, int priorTo, int piece, int to) {
  const uint32_t key = ((priorPiece * 90 + priorTo) * 14 + piece) * 90 + to;
  return continuationHistory[(key * 0x9e3779b9u) >> 16];
}
static void clearContinuation() { memset(continuationHistory, 0, sizeof continuationHistory); }
#elif defined(V5_SHARED_SEARCH)
struct ContinuationStorage { ContinuationHistory entries{}; };
static thread_local std::unique_ptr<ContinuationStorage> continuationStorage;
static ContinuationHistory& continuation() { return continuationStorage->entries; }
#else
static ContinuationHistory proContinuation;
static ContinuationHistory& continuation() { return proContinuation; }
#endif
static CATCHESS_WORKER_STATE int proReduction[MAXPLY][128];
#if defined(CATCHESS_MAX21) && defined(PRO2_SEARCH_TEST)
static CATCHESS_WORKER_STATE int max21SingularProbes=0;
#endif

static int proToTT(int value, int ply) {
  return value >= MATE - MAXPLY ? value + ply : value <= -MATE + MAXPLY ? value - ply : value;
}
static int proFromTT(int value, int ply) {
  return value >= MATE - MAXPLY ? value - ply : value <= -MATE + MAXPLY ? value + ply : value;
}
static TTEntry* proProbe(uint64_t key) {
#ifdef V5_SHARED_SEARCH
  static thread_local TTEntry snapshot;
  return sharedTable.probe(key, snapshot) ? &snapshot : nullptr;
#else
  TTEntry* bucket = ttProbe(key);
  for (int i = 0; i < 4; ++i) if (bucket[i].key == key) return bucket + i;
  return nullptr;
#endif
}
static void proStore(uint64_t key, int depth, int value, int flag, int move, int ev, int ply) {
#if defined(V31_SEARCH_CHECK_CYCLES) || defined(V31_CYCLE_RULE_SCORE)
  if (v31HistoryDependent && *v31HistoryDependent) return;
#endif
#ifdef V31_LONG_VERIFY
  if (v31LongProbe) return;
#endif
#ifdef V5_SHARED_SEARCH
  sharedTable.store({key, int16_t(proToTT(value, ply)), int16_t(ev), uint8_t(depth),
                     uint8_t(flag | proGeneration), uint16_t(move)});
#else
  TTEntry* slot = ttProbe(key);
  int worst = 100000;
  for (int i = 0; i < 4; ++i) {
    TTEntry* e = ttProbe(key) + i;
    if (e->key == key) {
      if (!move) move = e->mv;
      if (depth + 3 < e->depth && flag != 0) { e->flag = (e->flag & 3) | proGeneration; return; }
      slot = e;
      break;
    }
    const int age = uint8_t(proGeneration - (e->flag & 252)) / 4;
    const int quality = e->key ? e->depth - 8 * age : -10000;
    if (quality < worst) { worst = quality; slot = e; }
  }
  *slot = {key, int16_t(proToTT(value, ply)), int16_t(ev), uint8_t(depth),
           uint8_t(flag | proGeneration), uint16_t(move)};
#endif
}

static int proValue(int piece) { return abs(piece) == KING ? 20000 : PV[abs(piece)]; }

// Rebuild attackers after every exchange: moving a cannon screen, a horse leg
// or an elephant eye can create or remove an attack. Pinned recaptures are
// rejected against the actual temporary board, including facing generals.
static int proLeastAttacker(int target, int side) {
  int candidates[40], count = 0;
  const int x = fx(target), y = fy(target);
  auto add = [&](int a, int b, int type) {
    if (onBoard(a, b) && B[sqOf(a,b)] == side * type) candidates[count++] = sqOf(a,b);
  };
  add(x, y + side, PAWN);
  if (crossedRiver(y, side)) { add(x - 1, y, PAWN); add(x + 1, y, PAWN); }
  const int hx[] = {1,2,2,1,-1,-2,-2,-1}, hy[] = {2,1,-1,-2,-2,-1,1,2};
  for (int i = 0; i < 8; ++i) {
    const int a = x + hx[i], b = y + hy[i];
    if (!onBoard(a,b)) continue;
    const int legX = a - (abs(hx[i]) == 2 ? hx[i] / 2 : 0);
    const int legY = b - (abs(hy[i]) == 2 ? hy[i] / 2 : 0);
    if (!B[sqOf(legX,legY)]) add(a,b,HORSE);
  }
  for (int a : {-1,1}) for (int b : {-1,1}) {
    if (inPalace(x,y,side)) add(x+a,y+b,ADVISOR);
    if ((side == RED ? y >= 5 : y <= 4) && onBoard(x+2*a,y+2*b) && !B[sqOf(x+a,y+b)])
      add(x+2*a,y+2*b,ELEPHANT);
  }
  const int dx[] = {1,-1,0,0}, dy[] = {0,0,1,-1};
  for (int d = 0; d < 4; ++d) {
    if (inPalace(x,y,side)) add(x+dx[d],y+dy[d],KING);
    int a=x, b=y, blockers=0;
    while (onBoard(a+=dx[d], b+=dy[d])) {
      const int p=B[sqOf(a,b)];
      if (!p) continue;
      if (blockers == 0 && p == side * ROOK) candidates[count++] = sqOf(a,b);
      if (blockers == 1) { if (p == side * CANNON) candidates[count++] = sqOf(a,b); break; }
      ++blockers;
    }
  }
  while (count) {
    int best=0;
    for (int i=1; i<count; ++i) if (proValue(B[candidates[i]]) < proValue(B[candidates[best]]) ||
        (proValue(B[candidates[i]]) == proValue(B[candidates[best]]) && candidates[i]<candidates[best])) best=i;
    const int from=candidates[best], piece=B[from], victim=B[target];
    candidates[best]=candidates[--count];
    B[from]=0; B[target]=piece;
    const bool legal=!inCheck(side);
    B[from]=piece; B[target]=victim;
    if (legal) return from;
  }
  return -1;
}
static bool proSee(int move, int threshold) {
  const int from=move/100, target=move%100, piece=B[from], victim=B[target];
  if (proValue(victim) - proValue(piece) >= threshold) return true;
  if (proValue(victim) < threshold) return false;
  int8_t saved[90]; memcpy(saved,B,sizeof B);
  int gain[32], n=0;
  gain[0]=proValue(victim);
  B[from]=0; B[target]=piece;
  int side = piece > 0 ? BLACK : RED;
  while (n < 30 && abs(B[target]) != KING) {
    const int attacker=proLeastAttacker(target,side);
    if (attacker < 0) break;
    gain[n+1]=proValue(B[target])-gain[n];
    ++n;
    B[target]=B[attacker]; B[attacker]=0;
    side=-side;
  }
  while (n) { gain[n-1]=-max(-gain[n-1],gain[n]); --n; }
  memcpy(B,saved,sizeof B);
  return gain[0] >= threshold;
}

#if defined(V31_PLAN) && (defined(V31_PLAN_SHALLOW) || defined(V31_PLAN_STATS))
static CATCHESS_WORKER_STATE unsigned v31PlanShallowCalls = 0;
#endif

#ifdef V31_PLAN
static float proPlanAfterMove(int move, bool quietOnly = false) {
  Undo undo;
  makeMove(move, undo);
  if (quietOnly && inCheck(us)) {
    unmakeMove(move, undo);
    return std::numeric_limits<float>::quiet_NaN();
  }
  v31plan::ready = false;
  v31plan::armed = true;
  evalPosUncached(us);
  v31plan::armed = false;
  const float value = v31plan::ready ? -v31plan::lastOut[2] : 0.f;
  v31plan::ready = false;
  unmakeMove(move, undo);
  return value;
}
#endif

static int proHistory(int side, int move, int ply) {
  int result=quietHistory(side,move);
  const int piece=pidx(B[move/100])-1, to=move%100;
  for (int back : {1,2}) if (ply >= back && plyMove[ply-back])
#if defined(CATCHESS_V51_FLASH) || defined(CATCHESS_V52)
    result += continuationEntry(proPiece[ply-back],plyMove[ply-back]%100,piece,to);
#else
    result += continuation()[proPiece[ply-back]][plyMove[ply-back]%100][piece][to];
#endif
  return result;
}
static void proUpdateHistory(int side, int move, int ply, int bonus) {
  updateQuiet(side,move,bonus);
  const int piece=pidx(B[move/100])-1, to=move%100;
  for (int back : {1,2}) if (ply >= back && plyMove[ply-back]) {
#if defined(CATCHESS_V51_FLASH) || defined(CATCHESS_V52)
    int16_t& entry=continuationEntry(proPiece[ply-back],plyMove[ply-back]%100,piece,to);
#else
    int16_t& entry=continuation()[proPiece[ply-back]][plyMove[ply-back]%100][piece][to];
#endif
    entry += bonus - int(entry)*abs(bonus)/16384;
  }
}
#ifdef V9_PREDICT_TREE
#include "v9_predict.h"
#endif

struct ProMoves {
  int moves[128], scores[128], count;
  LegalProbe probe;
#ifdef V3_LAZY_SEE
  int deferred[128],deferredCount=0;
  bool ready=false;
#endif
#ifdef V4_LAZY_ORDER
  bool ordered=false;
  int savedSide,savedMove,savedPly;
#endif
#ifdef V6_SORT_ONCE
  bool presorted=false;
#endif
  explicit ProMoves(int side, int ttMove, int ply) : probe(side) {
    count=genPseudo(side,moves);
#ifdef V4_LAZY_ORDER
    savedSide=side;savedMove=ttMove;savedPly=ply;
  }
  void orderMoves(){
    if(ordered)return;ordered=true;
    const int side=savedSide,ttMove=savedMove,ply=savedPly;
#endif
    for (int i=0; i<count; ++i) {
      const int m=moves[i], victim=B[m%100];
      if (m == ttMove) scores[i]=2000000;
      else if (victim) {
#ifdef V3_LAZY_SEE
        scores[i]=16*PV[abs(victim)]-PV[abs(B[m/100])];
        deferred[deferredCount++]=i;
#else
        scores[i]=(proSee(m,0)?1000000:-1000000)+16*PV[abs(victim)]-PV[abs(B[m/100])];
#endif
#ifdef V4_CAPTURE_HISTORY
        scores[i]+=v4CaptureScore(m)/8;
#endif
      }
      else if (m == killers[0][ply]) scores[i]=900000;
      else if (m == killers[1][ply]) scores[i]=800000;
      else if (ply && plyMove[ply-1] && m == counterTbl[plyMove[ply-1]]) scores[i]=700000;
      else {
        scores[i]=proHistory(side,m,ply);
#ifdef V9_PREDICT_SEARCH
        // Danger-aware ordering: when a major piece is attacked (or king is
        // in check), evacuating an attacked big piece gets a strong priority.
        // This is ordering only and does not change any evaluation value.
        {
          const int from=m/100, pt=abs(B[from]);
          if ((pt==HORSE||pt==CANNON||pt==ROOK) && attacked(from, other(side)))
            scores[i]+=260000+PV[pt]*40;
        }
#endif
#ifdef V7_THREAT_ORDER
        // Evacuating an attacked big piece is a defensive forcing candidate.
        // Put it ahead of ordinary quiets (but still behind killers/captures),
        // so deep beam/LMR does not silently discard the only safe defence.
        const int from=m/100, pc=B[from], pt=abs(pc);
        if ((pt==HORSE||pt==CANNON||pt==ROOK) && attacked(from, other(side)))
          scores[i]+=250000+PV[pt]*40;
#endif
      }
    }
  }
  bool hasLegal() const {
    for (int i=0; i<count; ++i) if (probe.legal(moves[i])) return true;
    return false;
  }
  int next(int index) {
#ifdef V4_LAZY_ORDER
    orderMoves();
#endif
#ifdef V3_LAZY_SEE
#ifdef V5_SEARCH_PIPELINE
    if (!index && savedMove) {
      const int slot=int(find(moves,moves+count,savedMove)-moves);
      if (slot<count) {
        // The TT move outranks every exchange. Skip SEE if it cuts off.
        swap(moves[0],moves[slot]);
        swap(scores[0],scores[slot]);
        for (int i=0;i<deferredCount;++i) if (!deferred[i]) deferred[i]=slot;
        return moves[0];
      }
    }
#endif
    // Preserve entry-time quiet histories. Capture exchanges depend only on
    // this board, so delay them until the node survives all early pruning.
    if(!ready){
      for(int j=0;j<deferredCount;++j){const int i=deferred[j];scores[i]+=proSee(moves[i],0)?1000000:-1000000;}
      ready=true;
    }
#endif
#ifdef V6_SORT_ONCE
    // One sort instead of the n-times selection scan the loop below performs.
    // Re-selecting the maximum of the remaining tail yields exactly the order a
    // single sort produces (score desc, move asc as the deterministic tiebreak),
    // so the searched move sequence is identical - only the cost differs: O(n log n)
    // once instead of O(n^2) spread over every next() call.
    if(!presorted){
      presorted=true;
      std::pair<int,int> key[128];
      for(int i=index;i<count;++i) key[i]={scores[i],moves[i]};
      std::sort(key+index,key+count,[](const std::pair<int,int>&a,const std::pair<int,int>&b){
        return a.first!=b.first?a.first>b.first:a.second<b.second;});
      for(int i=index;i<count;++i){scores[i]=key[i].first;moves[i]=key[i].second;}
    }
    return moves[index];
#else
    int best=index;
    for (int i=index+1; i<count; ++i) if (scores[i]>scores[best] ||
        (scores[i]==scores[best] && moves[i]<moves[best])) best=i;
    swap(scores[index],scores[best]); swap(moves[index],moves[best]);
    return moves[index];
#endif
  }
};

static bool v7TacticalDanger(int side) {
#ifdef V7_THREAT_DANGER
  const int enemy=other(side);
  for (int s=0;s<90;++s) {
    const int p=B[s];
    if (p*side<=0) continue;
    const int a=abs(p);
    if (a!=HORSE && a!=ROOK && a!=CANNON) continue;
    if (attacked(s,enemy)) return true;
  }
  return false;
#else
  (void)side;
  return false;
#endif
}

#ifdef V51_SEARCH_TRACE
namespace v51pv {
#ifdef V31_LONG_TRACE
constexpr int Limit = 24;
#else
constexpr int Limit = 8;
#endif
struct Line {
    int length = 0;
    int moves[Limit]{};
#ifdef V31_LONG_TRACE
    const char* source = "search";
    uint64_t key = 0;
    int ply = 0, ttDepth = -1, ttBound = -1;
#endif
};
static CATCHESS_WORKER_STATE Line stack[Limit];
static CATCHESS_WORKER_STATE Line completed;
static CATCHESS_WORKER_STATE int depth = 0;

#ifdef V31_LONG_TRACE
static int leaf(int ply, int value, const char* source, const TTEntry* entry = nullptr) {
    if (ply < Limit) {
        auto& line = stack[ply];
        line.length = 0;
        line.source = source;
        line.key = KEY;
        line.ply = ply;
        line.ttDepth = entry ? entry->depth : -1;
        line.ttBound = entry ? entry->flag & 3 : -1;
    }
    return value;
}
#define V31_TRACE_VALUE(ply, value, ...) v51pv::leaf(ply, value, __VA_ARGS__)
#endif

static void prepend(int ply, int move, bool copyChild) {
    auto& line = stack[ply];
    line.length = 1;
    line.moves[0] = move;
    if (copyChild && ply + 1 < Limit) {
        const auto& child = stack[ply + 1];
        std::copy_n(child.moves, child.length, line.moves + 1);
        line.length += child.length;
#ifdef V31_LONG_TRACE
        line.source = child.source;
        line.key = child.key;
        line.ply = child.ply;
        line.ttDepth = child.ttDepth;
        line.ttBound = child.ttBound;
#endif
    }
}
}
#endif
#ifndef V31_TRACE_VALUE
#define V31_TRACE_VALUE(ply, value, ...) (value)
#endif

static int qsearch(int alpha, int beta, int ply, int qdepth=0) {
#if defined(V31_SEARCH_CHECK_CYCLES) || defined(V31_CYCLE_RULE_SCORE)
  V31HistoryScope historyScope;
#endif
#ifdef V31_DYNAMIC_PLAN
  if (v31TrackLine) v31Line[ply] = {};
#endif
#ifdef V31_LONG_TRACE
  v51pv::leaf(ply, 0, "qstatic");
#endif
#ifdef PRO2_SEARCH_TEST
  assert(alpha < beta);
#endif
  ++NODES;
  if (timeUp()) return 0;
  const int original=alpha;
  const uint64_t key=KEY;
#if defined(V5_SEARCH_PIPELINE)
  const bool cycle=repeated();
  TTEntry snapshot;
  const TTEntry* entry=!cycle && sharedTable.probe(key,snapshot)?&snapshot:nullptr;
  if (entry && beta-alpha==1 && proUseTtBounds()) {
    const int value=proFromTT(entry->score,ply),flag=entry->flag&3;
    if (flag==0 || (flag==1 && value>=beta) || (flag==2 && value<=alpha))
      return V31_TRACE_VALUE(ply, value, "qtt", entry);
  }
#elif defined(V4_EARLY_QTT)
  // A cached bound can avoid generating the whole quiet move set. Preserve
  // repetition precedence; terminal positions without moves are never cached.
  const bool cycle=repeated();
  if(!cycle && beta-alpha==1 && proUseTtBounds()){
    if(const TTEntry* cached=proProbe(key)){
      const int value=proFromTT(cached->score,ply),flag=cached->flag&3;
      if(flag==0 || (flag==1 && value>=beta) || (flag==2 && value<=alpha))
        return V31_TRACE_VALUE(ply, value, "qtt", cached);
    }
  }
#endif
  const LegalProbe legal(us);
  int moves[128], n=genPseudo(us,moves), first=0;
  while (first<n && !legal.legal(moves[first])) ++first;
  if (first==n) return V31_TRACE_VALUE(ply, -MATE+ply, "terminal");
#ifdef V5_SEARCH_PIPELINE
  if (cycle) {
#ifdef V31_DYNAMIC_PLAN
    if (v31TrackLine) v31Line[ply].repetition = true;
#endif
    const int value = proCycleValue(ply);
    return V31_TRACE_VALUE(ply, value, proCycleSource(value));
  }
#else
  if (repeated()) {
#ifdef V31_DYNAMIC_PLAN
    if (v31TrackLine) v31Line[ply].repetition = true;
#endif
    const int value = proCycleValue(ply);
    return V31_TRACE_VALUE(ply, value, proCycleSource(value));
  }
#endif
  if (ply>=MAXPLY-1) return evalPos(us);
#ifndef V5_SEARCH_PIPELINE
  TTEntry* entry=proProbe(key);
  TTEntry savedEntry;
  if(entry){savedEntry=*entry;entry=&savedEntry;}
  if (entry && beta-alpha==1 && proUseTtBounds()) {
    const int value=proFromTT(entry->score,ply), flag=entry->flag&3;
    if (flag==0 || (flag==1 && value>=beta) || (flag==2 && value<=alpha))
      return V31_TRACE_VALUE(ply, value, "qtt", entry);
  }
#endif
  const int ttMove=entry?entry->mv:0;
  const int rawEv=legal.checked?32000:entry?entry->eval:evalPos(us);
  const int ev=legal.checked?32000:correctedEval(rawEv);
  int best=legal.checked?-MATE:ev, bestMove=0;
  if (!legal.checked) {
    if (best>=beta) { proStore(key,0,best,1,0,rawEv,ply); return best; }
    alpha=max(alpha,best);
  }
  pair<int,int> order[128]; int count=0;
  for (int i=first; i<n; ++i) {
    const int m=moves[i], victim=B[m%100];
    if (!legal.checked && !victim) {
#ifdef V3_QCHECKS
      // At the first quiescence ply, quiet checks are forcing moves. The broad
      // null-window variant is gated because it is expensive at every leaf.
#ifdef V7_FULL_QCHECKS
      if(qdepth)continue;
#else
      if(qdepth || beta-alpha<=1)continue;
#endif
      const int from=m/100,to=m%100,piece=B[from];B[from]=0;B[to]=piece;
      const bool gives=inCheck(-us);B[from]=piece;B[to]=0;
      if(!gives)continue;
#else
      continue;
#endif
    }
    const int score=m==ttMove?2000000:victim?1000000+16*PV[abs(victim)]-PV[abs(B[m/100])]:500000+proHistory(us,m,ply);
    order[count++]={score,m};
  }
  sort(order,order+count,[](const auto& a,const auto& b){return a.first!=b.first?a.first>b.first:a.second<b.second;});
  for (int i=0; i<count; ++i) {
    const int move=order[i].second;
    if (move!=moves[first] && !legal.legal(move)) continue;
    const bool poor=!legal.checked && B[move%100] && !proSee(move,-70);
    if (!legal.checked && B[move%100] && ev+PV[abs(B[move%100])]+180<alpha && !poor) {
#if defined(V7_FULL_QCHECKS) || defined(V7_QDELTA_GUARD)
      // Never delta-prune a checking capture: it may start a mating attack even
      // when the immediate material gain is small.
      const int from=move/100,to=move%100,p=B[from],v=B[to];
      B[from]=0;B[to]=p;
      const bool gives=inCheck(-us);
      B[from]=p;B[to]=v;
      if(!gives) continue;
#else
      continue;
#endif
    }
    plyMove[ply]=move; proPiece[ply]=pidx(B[move/100])-1;
    Undo undo; makeMove(move,undo);
    if (poor && !inCheck(us)) { unmakeMove(move,undo); continue; }
    const int value=-qsearch(-beta,-alpha,ply+1,qdepth+1);
    unmakeMove(move,undo);
    if (STOP) return 0;
    if (value>best) {
      best=value; bestMove=move;
#ifdef V31_DYNAMIC_PLAN
      if (v31TrackLine) v31Line[ply] = {move, v31Line[ply+1].repetition};
#endif
#ifdef V31_LONG_TRACE
      if (ply < v51pv::Limit) v51pv::prepend(ply, move, true);
#endif
    }
    alpha=max(alpha,value);
    if (alpha>=beta) break;
  }
  proStore(key,0,best,best>=beta?1:best<=original?2:0,bestMove,rawEv,ply);
  return best;
}

#ifndef V6_RFP_IMPROVE
#define V6_RFP_IMPROVE 65
#endif
#ifndef V6_RFP_STABLE
#define V6_RFP_STABLE 85
#endif
#ifndef V6_RAZOR_CP
#define V6_RAZOR_CP 180
#endif
#ifndef V6_NULL_BASE
#define V6_NULL_BASE 3
#endif
#ifndef V6_NULL_DIV
#define V6_NULL_DIV 4
#endif
#ifndef V6_QUIET_FUTILITY
#define V6_QUIET_FUTILITY 110
#endif
#ifndef V6_QUIET_FUTILITY_HIST
#define V6_QUIET_FUTILITY_HIST 5000
#endif
static int negamax(int depth, int alpha, int beta, int ply, bool allowNull, int excluded=0) {
#ifdef V31_DYNAMIC_PLAN
  if (v31TrackLine) v31Line[ply] = {};
#endif
#if defined(V31_LONG_TRACE)
  v51pv::leaf(ply, 0, "search");
#elif defined(V51_SEARCH_TRACE)
  if (ply < v51pv::Limit) v51pv::stack[ply].length = 0;
#endif
#ifdef PRO2_SEARCH_TEST
  assert(alpha < beta);
#endif
  if (depth<=0) return qsearch(alpha,beta,ply);
#if defined(V31_SEARCH_CHECK_CYCLES) || defined(V31_CYCLE_RULE_SCORE)
  V31HistoryScope historyScope;
#endif
  ++NODES;
  if (timeUp()) return 0;
  if (ply>=MAXPLY-1) return qsearch(alpha,beta,ply);
  bool cycle = repeated();
#ifdef V31_VERIFY_CYCLE_EXITS
  bool cycleExit = false;
  if (cycle && v31LongProbe && !excluded && depth >= 2) {
    const auto witness = v31Cycle(ply);
    if (witness.checker && witness.nextMove) {
      cycleExit = true;
      v31OpeningCycle = true;
      cycle = false;
      if (witness.checker == us) excluded = witness.nextMove;
    }
  }
#endif
  if (cycle) {
#ifdef V31_DYNAMIC_PLAN
    if (v31TrackLine) v31Line[ply].repetition = true;
#endif
    const int value = proCycleValue(ply);
    return V31_TRACE_VALUE(ply, value, proCycleSource(value));
  }
  alpha=max(alpha,-MATE+ply); beta=min(beta,MATE-ply-1);
  if (alpha>=beta) return V31_TRACE_VALUE(ply, alpha, "mate-bound");
  const bool pvNode=beta-alpha>1;
  const int original=alpha;
#ifdef V31_SEARCH_QUIET_REPLIES
  // A deep root score depends on the opponent's best reply. Keep quiet
  // replies in the first two plies below the root eligible for PVS re-search.
  const bool protectReplies = ply <= 2 && depth >= 8;
#endif
  const uint64_t key=KEY;
  TTEntry* entry=proProbe(key);
  TTEntry savedEntry;
  if(entry){savedEntry=*entry;entry=&savedEntry;}
  const int ttMove=
#ifdef V31_DYNAMIC_PLAN
      v31LongProbe && ply == 1 && v31ReplyHint ? v31ReplyHint :
#endif
      entry?entry->mv:0;
  if (!excluded && entry && entry->depth>=depth && !pvNode && proUseTtBounds()) {
    const int value=proFromTT(entry->score,ply), flag=entry->flag&3;
    if (flag==0 || (flag==1 && value>=beta) || (flag==2 && value<=alpha))
      return V31_TRACE_VALUE(ply, value, "tt", entry);
  }
  ProMoves picker(us,ttMove,ply);
  if (!picker.hasLegal()) return V31_TRACE_VALUE(ply, -MATE+ply, "terminal");
  const bool checked=picker.probe.checked;
  const int rawEv=checked?32000:entry?entry->eval:evalPos(us);
  const int ev=checked?32000:correctedEval(rawEv);
#ifdef V4_TT_EVAL
  int boundEv=ev;
  if(!checked && entry && proUseTtBounds()){
    const int value=proFromTT(entry->score,ply),flag=entry->flag&3;
    if(abs(value)<12000 && (flag==0 || (flag==1 && value>ev) || (flag==2 && value<ev)))boundEv=value;
  }
#else
  const int boundEv=ev;
#endif
  proStatic[ply]=ev;
  const bool improving=ply>=2 && ev!=32000 && proStatic[ply-2]!=32000 && ev>proStatic[ply-2];
#if defined(V9_PREDICT_TREE) && defined(V9_PREDICT_SEARCH)
  // Prediction-tree safety gate at deep critical nodes only: keep attacked
  // major pieces / checked king from being cut by unsafe null-move/LMR at
  // depth>=10, where node count is small enough that the gate is cheap.
  const bool tacticalDanger=(depth>=10 && !checked && v9pred::tacticalDanger(us));
#else
  const bool tacticalDanger=(depth>=8 && !checked) ? v7TacticalDanger(us) : false;
#endif
  const bool prune=!excluded && !pvNode && !checked && abs(beta)<MATE-MAXPLY
#ifdef V31_VERIFY_CYCLE_EXITS
      && !cycleExit
#endif
      ;
  if (prune) {
    if (depth<=6 && boundEv-(improving?V6_RFP_IMPROVE:V6_RFP_STABLE)*depth>=beta && abs(boundEv)<12000)
      return V31_TRACE_VALUE(ply, boundEv, "reverse-futility");
    if (depth<=2 && ev+V6_RAZOR_CP*depth<alpha) {
      const int value=qsearch(alpha,beta,ply);
      if (value<=alpha) return value;
#ifdef V31_DYNAMIC_PLAN
      if (v31TrackLine) v31Line[ply] = {};
#endif
    }
    if (allowNull && !tacticalDanger && depth>=3 && ev>=beta && abs(ev)<1800 && matNonKing()>=NULL_MIN_MAT) {
      // Require an active piece on the moving side, not just enemy material.
      bool active=false;
      for (int i=0; i<90; ++i) if (B[i]*us>0 && abs(B[i])>=HORSE && abs(B[i])<=CANNON) {active=true;break;}
      if (active) {
        const int reduction=V6_NULL_BASE+depth/V6_NULL_DIV+min((ev-beta)/200,2);
        const int oldRep=repStart; const uint64_t oldKey=KEY;
        repStart=histLen+1; KEY^=ZSIDE; us=-us; plyMove[ply]=0;
        const int value=-negamax(depth-reduction,-beta,-beta+1,ply+1,false);
        us=-us; KEY=oldKey; repStart=oldRep;
        if (STOP) return 0;
        if (value>=beta && abs(value)<MATE-MAXPLY) return V31_TRACE_VALUE(ply, value, "null-move");
      }
    }
  }
#ifdef V4_PROBCUT
  // Verify promising captures at a raised threshold before a reduced search.
  // The speculative result remains a bound, never an exact score.
  if(prune && !tacticalDanger && depth>=5 && abs(beta)<10000){
    const int probBeta=min(12000,beta+170-40*improving);
    const bool contradicted=entry && proUseTtBounds() && entry->depth>=depth-3 && proFromTT(entry->score,ply)<probBeta && (entry->flag&3)!=1;
    if(!contradicted){
      int tried=0;
      for(int i=0;i<picker.count && tried<3;++i){
        const int move=picker.moves[i];
        if(!B[move%100] || !proSee(move,probBeta-ev) || !picker.probe.legal(move))continue;
        ++tried;plyMove[ply]=move;proPiece[ply]=pidx(B[move/100])-1;
        Undo undo;makeMove(move,undo);
        int value=-qsearch(-probBeta,-probBeta+1,ply+1);
        if(!STOP && value>=probBeta)value=-negamax(depth-4,-probBeta,-probBeta+1,ply+1,true);
        unmakeMove(move,undo);
        if(STOP)return 0;
        if(value>=probBeta){
          proStore(key,depth-3,value,1,move,rawEv,ply);
          return V31_TRACE_VALUE(ply, value, "probcut");
        }
      }
    }
  }
#endif
  if (depth>=5 && !ttMove
#ifdef V31_LONG_VERIFY
      && !(v31LongProbe && ply == 1)
#endif
  ) --depth;
  int singularMove=0,singularExtension=1;
#if defined(CATCHESS_MAX21) && !defined(MAX21_NO_SINGULAR)
  // Spend extra depth only when a cached principal move has no close rival.
  // Copy TT fields before verification, since recursion can replace its slot.
  if(!excluded && depth>=7 && entry && ttMove && !checked && ply<MAXPLY-8 && proUseTtBounds() &&
     entry->depth>=depth-3 && (entry->flag&3)!=2 && std::abs(entry->score)<12000) {
#ifdef PRO2_SEARCH_TEST
    ++max21SingularProbes;
#endif
    const int singularBeta=proFromTT(entry->score,ply)-2*depth;
    const int alternative=negamax((depth-1)/2,singularBeta-1,singularBeta,ply,false,ttMove);
    proStatic[ply]=ev;
    if(STOP) return 0;
#ifdef V31_DYNAMIC_PLAN
    if (v31TrackLine) v31Line[ply] = {};
#endif
    if(alternative<singularBeta){
      singularMove=ttMove;
#ifdef V4_DOUBLE_SINGULAR
      singularExtension=(!pvNode && alternative<singularBeta-60 && ply<24)?2:1;
#endif
    }
  }
#endif
  int best=-MATE, bestMove=0, searched=0, quietCount=0, quiets[128];
#ifdef V31_QUIET_BEAM_COUNT
  int quietSearched = 0;
#endif
#ifdef V31_QUIET_REPLY_SLOTS
  int reservedQuiet = 0;
#endif
#if defined(V31_PLAN) && defined(V31_PLAN_SHALLOW) && defined(V4_LAZY_ORDER)
#ifndef V31_SHALLOW_CANDIDATES
#define V31_SHALLOW_CANDIDATES 4
#endif
  if (!excluded && pvNode && !checked && ply <= 2 && depth >= 4 && abs(rawEv) <= 600
      && v31PlanShallowCalls < 24) {
    picker.orderMoves();
    constexpr int maxCandidates = V31_SHALLOW_CANDIDATES;
    int candidates[maxCandidates], count = 0;
    for (int i = 0; i < picker.count; ++i) {
      const int move = picker.moves[i];
      if (B[move % 100] || picker.scores[i] >= 700000 || !picker.probe.legal(move)) continue;
      int j = count;
      while (j > 0 && picker.scores[i] > picker.scores[candidates[j - 1]]) {
        if (j < maxCandidates) candidates[j] = candidates[j - 1];
        --j;
      }
      if (j < maxCandidates) candidates[j] = i;
      count = min(maxCandidates, count + 1);
    }
    if (count >= 2) {
      ++v31PlanShallowCalls;
      float planValue[maxCandidates], low = 400.f;
      for (int i = 0; i < count; ++i) {
        planValue[i] = proPlanAfterMove(picker.moves[candidates[i]], true);
        low = min(low, planValue[i]);
      }
      for (int i = 0; i < count; ++i) {
        const float advantage = planValue[i] - low;
        if (advantage >= 0.25f)
          picker.scores[candidates[i]] += std::lround(min(16.f, 4.f * advantage));
      }
    }
  }
#endif
#ifdef V6_BIGNODE
  // The predictor is read once per node and used to shape *depth*, not to throw moves away.
  // A discarded move is unrecoverable, and at margin 60 cp it already mis-pruned the true best
  // big node 29.5% of the time, which is why width gating bought ~10-17% nodes and never a ply
  // (one ply costs ~156% nodes here, EBF 2.56). The signal instead feeds (a) move ordering and
  // (b) the LMR differential below: the leading big node is searched a ply deeper, a big node far
  // behind is reduced one ply harder - and LMR re-searches on fail-high, so a wrong prediction is
  // paid back instead of silently accepted.
  float bigScore[v6bignode::Groups];
  int bigLead = -1;
  float bigBest = -1e30f;
  bool bigGate = false;
  bool bigDeepened = false;
  if (!excluded && depth >= 2 && picker.count >= V6_BIGNODE_MIN_MOVES) {
    v6bignode::logits(us, bigScore);
    const uint32_t bigSeen = v6bignode::presentMask(picker.moves, picker.count, us);
    for (int g = 0; g < v6bignode::Groups; ++g)
      if ((bigSeen >> g & 1u) && bigScore[g] > bigBest) { bigBest = bigScore[g]; bigLead = g; }
    bigGate = bigLead >= 0;
  }
  const float bigMargin = (V6_BIGNODE_MARGIN + (depth - V6_BIGNODE_MIN_DEPTH) * V6_BIGNODE_MARGIN_PER_PLY) / 100.f;
#endif
#ifdef V31_LONG_TRACE
  auto traceReply = [&](int move, const char* event, int count, int detail = 0) {
    if (ply == 1 && move && move == v31WatchedReply) {
      cerr << "info string v31reply " << moveStr(move) << ' ' << event
           << " depth " << depth << " searched " << count << " detail " << detail
           << " nodes " << NODES << '\n';
    }
  };
#endif
  for (int i=0; i<picker.count; ++i) {
    const int move=picker.next(i);
#ifdef V31_LONG_TRACE
    traceReply(move, "ordered", searched, i);
#endif
    if(move==excluded) continue;
#ifdef V6_BIGNODE
    // 0 = the big node the predictor leads with, 1 = competitive, 2 = far behind.
    int bigRel = 1;
    if (bigGate) {
      const float deficit = bigBest - bigScore[v6bignode::groupOf(move, us)];
      bigRel = deficit > bigMargin ? 2 : (deficit <= bigMargin * 0.5f ? 0 : 1);
    }
#endif
    if (!picker.probe.legal(move)) {
#ifdef V31_LONG_TRACE
      traceReply(move, "illegal", searched);
#endif
      continue;
    }
    const bool capture=B[move%100]!=0;
#ifdef V6_BIGNODE
    // Frontier cut. The nodes live at the leaf frontier, not at depth 8: measured, one ply costs
    // +82% nodes and a verified 2-3 ply reduction at depth 8 *adds* 35-75% nodes because every
    // mis-reduced move triggers a full-depth re-search. So the tail big node is dropped here
    // outright - no reduction, no re-search - but only at depth 1-2, where an error costs a single
    // ply of horizon, and only for quiet moves at a node the search is not fighting for.
    if (bigGate && bigRel != 0 && depth <= 3 &&
        searched >= (bigRel == 2 ? 2 : 6) && !capture && !checked && abs(ev) < 12000)
      continue;
#endif
#ifdef V4_BAD_CAPTURE_LMR
    const bool badCapture=capture && depth>=4 && searched>=3 && !proSee(move,0);
#endif
    const int history=capture?0:proHistory(us,move,ply);
    plyMove[ply]=move; proPiece[ply]=pidx(B[move/100])-1;
    Undo undo; makeMove(move,undo);
    const bool gives=inCheck(us);
#ifdef V6_DEEP_BEAM
    // Node-level sparse activation: only at deep layers keep a small active set of
    // quiet children (width depends on remaining depth); forcing moves always stay.
#ifndef V6_DEEP_BEAM_DEEP
#define V6_DEEP_BEAM_DEEP 3
#endif
#ifndef V6_DEEP_BEAM_MID
#define V6_DEEP_BEAM_MID 5
#endif
    const int activeWidth = depth >= 14 ? 2 : (depth >= 12 ? V6_DEEP_BEAM_DEEP : (depth >= 10 ? V6_DEEP_BEAM_MID : 0));
#ifdef V7_WIDE_DEEP_BEAM
    // 稀疏激活搜索：在 8-9 层也启用窄束，减少深搜末端的分支爆炸。
    const int activeWidthV7 = activeWidth > 0 ? activeWidth : (depth >= 9 ? 7 : (depth >= 8 ? 5 : 0));
#else
    const int activeWidthV7 = activeWidth;
#endif
    #ifdef V8_BEAM_MIN_PLY
    const bool beamAtThisPly = ply >= V8_BEAM_MIN_PLY;
#else
    const bool beamAtThisPly = true;
#endif
#ifdef V8_BEAM_SCALE
    const int beamWidth = activeWidthV7 > 0 ? activeWidthV7 * V8_BEAM_SCALE : 0;
#else
    const int beamWidth = activeWidthV7;
#endif
#ifdef V31_QUIET_REPLY_SLOTS
    // Give quiet opponent replies outside the beam a real (unskipped, low-LMR) search slot.
    const bool quietReplySlot = ply == 1 && !capture && !gives && !checked &&
#ifdef V31_QUIET_BEAM_COUNT
        quietSearched >= beamWidth &&
#else
        searched >= beamWidth &&
#endif
        reservedQuiet < V31_QUIET_REPLY_SLOTS;
#endif
#ifdef V31_QUIET_BEAM_COUNT
    if (beamAtThisPly && beamWidth > 0 && !tacticalDanger && quietSearched >= beamWidth && !capture && !gives && !checked
#else
    if (beamAtThisPly && beamWidth > 0 && !tacticalDanger && searched >= beamWidth && !capture && !gives && !checked
#endif
#ifdef V31_QUIET_REPLY_SLOTS
        && !quietReplySlot
#endif
#ifdef V31_SEARCH_QUIET_REPLIES
        && !protectReplies
#endif
#ifdef V31_VERIFY_CYCLE_EXITS
        && !cycleExit
#endif
#ifdef V31_DYNAMIC_PLAN
        && !(v31LongProbe && ply <= 2)
#endif
    ) {
#ifdef V31_LONG_TRACE
      traceReply(move, "beam", searched, beamWidth);
#endif
      unmakeMove(move,undo);
      continue;
    }
#ifdef V31_QUIET_REPLY_SLOTS
    if (quietReplySlot) ++reservedQuiet;
#endif
#endif
    if (searched && prune && !tacticalDanger && !capture && !gives && best>-MATE+MAXPLY) {
      if ((depth<=5 && quietCount>=(improving?5:3)+depth*depth) ||
          (depth<=3 && ev+V6_QUIET_FUTILITY*depth+history/90<=alpha && history<V6_QUIET_FUTILITY_HIST)) {
#ifdef V31_LONG_TRACE
        traceReply(move, "quiet-futility-or-count", searched);
#endif
        unmakeMove(move,undo); continue;
      }
#ifdef V7_LMP
      // 后期着法剪枝：浅层安静着法只保留最有希望的前若干个，历史分低的后续直接跳过。
      if (depth<=4 && searched >= 4 + depth*depth && history < 9000) {
#ifdef V31_LONG_TRACE
        traceReply(move, "late-move-prune", searched);
#endif
        unmakeMove(move,undo); continue;
      }
#endif
    }
    const int extension=move==singularMove?singularExtension:((gives && ply<2*depth+8 && ply<48)?1:0);
    const int nextDepth=depth-1+extension;
    int value;
    if (!searched) {
#ifdef V31_LONG_TRACE
      traceReply(move, "full-window", searched, nextDepth);
#endif
      value=-negamax(nextDepth,-beta,-alpha,ply+1,true);
    }
    else {
      int reduction=0;
#ifdef V31_QUIET_BEAM_COUNT
      const int lmrOrder = quietSearched;
#else
      const int lmrOrder = searched;
#endif
      if (depth>=3 && lmrOrder>=2 && !capture && !gives && !checked) {
        reduction=proReduction[min(depth,MAXPLY-1)][min(lmrOrder,127)];
        reduction+=!pvNode; reduction+=!improving;
        reduction-=history/5000;
        reduction-=move==killers[0][ply];
        reduction=clamp(reduction,0,max(0,nextDepth-1));
      }
#ifdef V4_BAD_CAPTURE_LMR
      if(badCapture && !gives && !checked)
        reduction=clamp(1+(!pvNode)+(searched>=8),0,max(0,nextDepth-1));
#endif
      #ifdef V6_DEEP_SELECTIVE
      if (depth >= 10 && lmrOrder >= 1 && !capture && !gives && !checked && !tacticalDanger)
#ifdef V31_LMR_DEEP_ADD
        reduction = clamp(reduction + V31_LMR_DEEP_ADD, 0, max(0, nextDepth - 1));
#else
        reduction = clamp(reduction + 3 + (depth >= 11 ? 1 : 0), 0, max(0, nextDepth - 1));
#endif
#endif
      if (tacticalDanger && reduction > 0 && !capture && !gives && !checked)
        reduction = max(0, reduction - 1);
#ifdef V31_SEARCH_QUIET_REPLIES
      if (protectReplies && !capture && !gives && !checked) reduction = min(3, reduction);
#endif
#ifdef V31_QUIET_REPLY_SLOTS
      // Reserved quiet opponent replies must get a REAL search (not LMR-reduced by 4 plies).
      if (quietReplySlot) reduction = min(reduction, 1);
#endif
#ifdef V31_DYNAMIC_PLAN
      if (v31LongProbe && ply <= 2) reduction = min(1, reduction);
#endif
#ifdef V31_LONG_TRACE
      traceReply(move, "scout-reduction", searched, reduction);
#endif
      value=-negamax(nextDepth-reduction,-alpha-1,-alpha,ply+1,true);
      // Only a positive reduction needs the full-depth re-search; the leading big node's -1 is an
      // extension and must not be folded back to a shallower score here.
      if (!STOP && reduction > 0 && value>alpha) {
#ifdef V31_LONG_TRACE
        traceReply(move, "full-depth-retry", searched, nextDepth);
#endif
        value=-negamax(nextDepth,-alpha-1,-alpha,ply+1,true);
      }
      if (!STOP && value>alpha && value<beta) {
#ifdef V31_LONG_TRACE
        traceReply(move, "full-window", searched, nextDepth);
#endif
        value=-negamax(nextDepth,-beta,-alpha,ply+1,true);
      }
    }
    unmakeMove(move,undo);
    if (STOP) return 0;
#ifdef V31_LONG_TRACE
    traceReply(move, "score", searched, value);
#endif
    ++searched;
#ifdef V31_QUIET_BEAM_COUNT
    if (!capture) ++quietSearched;
#endif
#if defined(V31_LONG_TRACE)
    if (value > best && ply < v51pv::Limit) v51pv::prepend(ply, move, true);
#elif defined(V51_SEARCH_TRACE)
    if (pvNode && ply < v51pv::Limit && value > alpha && value < beta)
      v51pv::prepend(ply, move, true);
#endif
    if (value>best) {
      best=value;bestMove=move;
#ifdef V31_DYNAMIC_PLAN
      if (v31TrackLine) v31Line[ply] = {move, v31Line[ply+1].repetition};
#endif
    }
    alpha=max(alpha,value);
    if (alpha>=beta) {
#ifdef V31_LONG_VERIFY
      if (v31LongProbe) break;
#endif
#if defined(V31_SEARCH_CHECK_CYCLES) || defined(V31_CYCLE_RULE_SCORE)
      if (historyScope.dependent) break;
#endif
#ifdef V4_CAPTURE_HISTORY
      if(capture)v4CaptureUpdate(move,min(1800,32*depth*depth));
#endif
      if (!capture) {
        killers[1][ply]=killers[0][ply];killers[0][ply]=move;
        const int bonus=min(1600,40*depth*depth);
        proUpdateHistory(us,move,ply,bonus);
        for (int q=0;q<quietCount;++q) proUpdateHistory(us,quiets[q],ply,-bonus/2);
        if (ply && plyMove[ply-1]) counterTbl[plyMove[ply-1]]=move;
      }
      break;
    }
    if (!capture) quiets[quietCount++]=move;
  }
#ifdef V6_BIGNODE
  // Every move is searched here, so the TT entry is exact whenever the search was not cut short.
#endif
#ifdef V31_VERIFY_CYCLE_EXITS
  if (cycleExit && !searched) {
    if (v31TrackLine) v31Line[ply].repetition = true;
    return V31_TRACE_VALUE(ply, proDrawValue(), "cycle-exit-unresolved");
  }
#endif
  if(excluded) return searched?best:original;
#ifdef V31_LONG_VERIFY
  if (v31LongProbe && ply == 1) v31ProbeReply = bestMove;
#endif
#ifdef V3_CORRECTION
  // Only learn from quiet, non-mate results consistent with the search bound.
  if(
#ifdef V31_LONG_VERIFY
     !v31LongProbe &&
#endif
#if defined(V31_SEARCH_CHECK_CYCLES) || defined(V31_CYCLE_RULE_SCORE)
     !historyScope.dependent &&
#endif
     !checked && abs(best)<12000 && (!bestMove || !B[bestMove%100]) &&
     !(best>=beta && best<ev) && !(best<=original && best>ev)) updateCorrection(rawEv,best,depth);
#endif
#ifdef V6_BIGNODE
  proStore(key,depth,best,best>=beta?1:best<=original?2:0,bestMove,rawEv,ply);
#else
  proStore(key,depth,best,best>=beta?1:best<=original?2:0,bestMove,rawEv,ply);
#endif
  return best;
}

#ifdef V3_MATE_PROBE
#ifdef V5_SHARED_SEARCH
#include "v5_mate.h"
#else
#include "v3_mate.h"
#endif
#endif
static CATCHESS_WORKER_STATE int rootBest=0;
static CATCHESS_WORKER_STATE int v5ForcedRoot=0;

#if defined(V31_LONG_VERIFY) || defined(V31_ROOT_TRACE)
static string moveStr(int move);
#endif
#ifdef V31_LONG_VERIFY
struct V31RootCoverage {
  int leadDepth = 0;
  int fullDepth = 0;
  int value = -MATE;
};

struct V31ProbeResult {
  int value = 0;
  bool complete = false;
};

#ifdef V31_DYNAMIC_PLAN
struct V31RootEvidence {
  int move = 0;
  int previousLead = 0;
  int leadScore = 0;
  int score = 0;
  int alpha = 0;
  int beta = 0;
  int childDepth = 0;
  int reduction = 0;
  int bound = 0;            // -1 upper, 0 exact, 1 lower (as returned by this search call)
  V31LineEvidence line;
  int risk = 0;
};
#endif

static V31ProbeResult v31VerifyMove(int move, int depth, long long nodes,
                                    chrono::steady_clock::duration time, ostream& out
#ifdef V31_DYNAMIC_PLAN
                                    , int replyHint
#endif
                                    ) {
  const auto start = chrono::steady_clock::now();
  const auto deadline = DEADLINE;
  const auto nodeLimit = NODE_LIMIT;
  const bool clockEveryNode = CLOCK_EVERY_NODE;
  const uint64_t firstNode = NODES;
  if (nodes > 0) NODE_LIMIT = min(nodeLimit, static_cast<long long>(NODES) + nodes);
  if (time > chrono::steady_clock::duration::zero()) {
    DEADLINE = min(deadline, start + time);
    CLOCK_EVERY_NODE = true;
  }

  plyMove[0] = move;
  proPiece[0] = pidx(B[move / 100]) - 1;
  Undo undo;
  makeMove(move, undo);
#ifdef V31_VERIFY_CHECK_CYCLES
  v31CheckCycles = 0;
#endif
  v31LongProbe = true;
  v31ProbeReply = 0;
#ifdef V31_DYNAMIC_PLAN
  v31ReplyHint = replyHint;
  v31OpeningCycle = false;
#endif
  const int value = -negamax(depth - 1, -MATE, MATE, 1, true);
  v31LongProbe = false;
#ifdef V31_DYNAMIC_PLAN
  v31ReplyHint = 0;
#endif
  unmakeMove(move, undo);
  const auto end = chrono::steady_clock::now();
  const bool complete = !STOP && (time == chrono::steady_clock::duration::zero() || end <= DEADLINE);
  DEADLINE = deadline;
  NODE_LIMIT = nodeLimit;
  CLOCK_EVERY_NODE = clockEveryNode;
  // The synchronous go command uses STOP only for the local node and time limits.
  STOP = (nodeLimit > 0 && NODES >= uint64_t(nodeLimit)) || end >= deadline;

  out << "info string v31verify arm " << moveStr(move) << " depth " << depth
      << " complete " << complete << " nodes " << NODES - firstNode
      << " us " << chrono::duration_cast<chrono::microseconds>(end - start).count();
  if (complete) {
    out << " value " << value;
    if (v31ProbeReply) out << " reply " << moveStr(v31ProbeReply);
#ifdef V31_LONG_TRACE
    const auto& line = v51pv::stack[1];
    out << " source " << line.source << " line " << moveStr(move);
    for (int i = 0; i < line.length; ++i) out << ' ' << moveStr(line.moves[i]);
#endif
  }
#ifdef V31_DYNAMIC_PLAN
  out << " cycleexit " << v31OpeningCycle;
  if (complete) out << " repetition " << v31Line[1].repetition;
#endif
#ifdef V31_VERIFY_CHECK_CYCLES
  out << " checkcycles " << v31CheckCycles;
#endif
  out << '\n';
  return {value, complete};
}
#endif
#if defined(V5_POLICY_DUMP) || defined(V5_ROOT_POLICY)
#include "v5_root_features.h"
#endif
#ifdef V5_ROOT_POLICY
#include "v5_root_policy_weights.h"

static void v5OrderRoot(int* moves,int n) {
    std::array<float,128> order{};
    for (int i=0;i<n;++i) {
        const auto features=v5RootFeatures(moves[i]);
        for (size_t j=0;j<features.size();++j) order[i]+=features[j]*v5RootPolicyWeights[j];
    }
    for (int i=1;i<n;++i) {
        const float score=order[i];
        const int move=moves[i];
        int j=i;
        while (j>0 && order[j-1]<score) {
            order[j]=order[j-1];moves[j]=moves[j-1];--j;
        }
        order[j]=score;moves[j]=move;
    }
}
#endif
#if defined(V6_ROOT_POLICY) || defined(V6_POLICY_EXPORT)
#include "v6_policy.h"
#endif
#ifdef V31_ROOT_TRACE
static void v31TraceRootOrder(ostream& log, const char* stage, const int* moves, int count) {
  log << "info string v31trace " << stage;
  for (int i = 0; i < count; ++i) log << ' ' << moveStr(moves[i]);
  log << '\n';
}
#endif
static int searchRoot(int maxDepth,int ms,ostream& cerr) {
#if defined(V31_PLAN) && (defined(V31_PLAN_SHALLOW) || defined(V31_PLAN_STATS))
  v31PlanShallowCalls = 0;
#endif
#if defined(V31_PLAN) && defined(V31_PLAN_SELECTIVITY) && defined(V31_PLAN_STATS)
  unsigned v31Extensions = 0, v31Reductions = 0;
#endif
#ifdef V51_SEARCH_TRACE
  v51pv::completed.length = 0;
  v51pv::depth = 0;
#endif
#ifdef V3_LAZY_ACC
  v3lazy::Scope lazyScope;
#endif
  STOP=false;NODES=0;proRootSide=us;
  proGeneration=uint8_t(proGeneration+4);
  fill_n(proStatic,MAXPLY+2,32000);
#ifdef V5_SEARCH_PIPELINE
  static thread_local int reductionMode=-1;
  const int mode=v5ForcedRoot?0:v4WorkerId;
  if (mode!=reductionMode) {
    reductionMode=mode;
#endif
  for (int d=1;d<MAXPLY;++d) for (int m=1;m<128;++m)
#ifndef V4_LMR_DIVISOR
#define V4_LMR_DIVISOR 2.4
#endif
#ifdef V31_WORKER_LMR_DIV1
    proReduction[d][m]=int(0.25+log(double(d))*log(double(m))/
      (v5ForcedRoot?V4_LMR_DIVISOR:v4WorkerId==1?V31_WORKER_LMR_DIV1:v4WorkerId==2?2.8:v4WorkerId==3?3.2:V4_LMR_DIVISOR));
#else
    proReduction[d][m]=int(0.25+log(double(d))*log(double(m))/
      (v5ForcedRoot?V4_LMR_DIVISOR:v4WorkerId==1?2.0:v4WorkerId==2?2.8:v4WorkerId==3?3.2:V4_LMR_DIVISOR));
#endif
#ifdef V5_SEARCH_PIPELINE
  }
#endif
  for (auto& side:butterfly) for (auto& from:side) for (int& h:from) h=h*3/4;
  CLOCK_EVERY_NODE=ms>0 && ms<=30;
  DEADLINE=chrono::steady_clock::now()+chrono::milliseconds(ms>0?ms:86400000);
  int moves[128],n=genLegal(us,moves);
#ifdef V31_ROOT_TRACE
  v31TraceRootOrder(cerr, "legal", moves, n);
#endif
  if (!n) return 0;
  if (!v5ForcedRoot) n=antiRepFilterRoot(moves,n);
#ifdef V31_ROOT_TRACE
  v31TraceRootOrder(cerr, "antirep", moves, n);
#endif
  if (!n) return 0;
  if (v5ForcedRoot) {
    if (find(moves,moves+n,v5ForcedRoot)==moves+n) return 0;
    moves[0]=v5ForcedRoot;
    n=1;
  }
#ifdef V8_OPENING_BOOK
  if (!v5ForcedRoot && gameHistLen <= 6) {
    const int bm = v8book::lookup(KEY);
    if (bm) for (int i = 0; i < n; ++i) if (moves[i] == bm) {
      moves[0] = bm;
      n = 1;
      break;
    }
  }
#endif
#ifdef V5_ROOT_POLICY
  if (!v5ForcedRoot && v4WorkerId==2) v5OrderRoot(moves,n);
#endif
#ifdef V4_SPLIT_ROOT
  {int count=0;for(int i=0;i<n;++i)if(i%3==v4WorkerId)moves[count++]=moves[i];n=count;}
  if(!n)return 0;
#endif
  rootBest=moves[0]; int bestScore=0;
  auto fmtMv = [](int m) -> string {
    string s;
    s += char('a' + (m / 100) % 9); s += char('9' - (m / 100) / 9);
    s += char('a' + (m % 100) % 9); s += char('9' - (m % 100) / 9);
    return s;
  };
#if defined(V3_PARTIAL_ROOT) && (defined(V31_GUARD_PARTIAL_ROOT) || defined(V31_GUARD_PARTIAL_ROOT_SCORE))
  bool hasCompletedDepth = false;
#endif
#ifdef V6_ROOT_POLICY
  if (!v5ForcedRoot) v6OrderRoot(moves, n);
#endif
#ifdef V9_PREDICT_TREE
  // Order by opponent-response risk and verify flagged moves at full depth.
  // Reject proved mate-in-1 blunders only when a safe alternative exists.
  bool v9RootFullDepth[128]{};
#if defined(V31_PLAN) || defined(V31_ROOT_TRACE) || defined(V31_DYNAMIC_PLAN) || defined(V31_PLAN_ROOT_REORDER)
  v9pred::RootPriority v9RootPriority[128];
#endif
  if (!v5ForcedRoot && n > 1) {
    const int kept = v9pred::orderRoot(moves, n, v9RootFullDepth
#if defined(V31_PLAN) || defined(V31_ROOT_TRACE) || defined(V31_DYNAMIC_PLAN)
                                     , v9RootPriority
#endif
    );
    if (kept > 0) n = kept;
  }
#ifdef V31_ROOT_TRACE
  cerr << "info string v31trace v9";
  for (int i = 0; i < n; ++i)
    cerr << ' ' << moveStr(moves[i]) << ':' << v9RootPriority[i].penalty
         << ':' << v9RootFullDepth[i] << ':' << v9RootPriority[i].protectedMove;
  cerr << '\n';
#endif
// Always bind LMR-exemption flags to the move itself (moves[] slots get swapped later).
  bool v9VerifyMove[9000]{};
  for (int i = 0; i < n; ++i) v9VerifyMove[moves[i]] = v9RootFullDepth[i];
#endif
#ifdef V31_DYNAMIC_PLAN
  const bool observeRoot = v4WorkerId == 0 && !v5ForcedRoot && n > 1 && (ms >= 100 || NODE_LIMIT > 0);
  v31TrackLine = observeRoot;
  uint8_t evidenceSlot[9000];
  V31RootEvidence evidence[128];
  if (observeRoot) for (int i = 0; i < n; ++i) {
    evidenceSlot[moves[i]] = uint8_t(i);
    evidence[i].move = moves[i];
#ifdef V9_PREDICT_TREE
    evidence[i].risk = v9RootPriority[i].penalty;
#endif
  }
  int completeLeader = 0;
#ifdef V31_DYNAMIC_PLAY
  long long spentProbeNodes = 0;
  chrono::steady_clock::duration spentProbeTime{};
  int lastProbeLeader = 0, lastProbeChallenger = 0;
  bool lastProbeCycle = false;
#endif
#endif
#ifdef V6_BIGNODE
  float bigDecay[v6bignode::Groups];
  for (int g = 0; g < v6bignode::Groups; ++g) bigDecay[g] = 0.f;
  const bool bigRoot = !v5ForcedRoot && n > 1;
  // First read of the predictor: the small nodes of the strongest big node are expanded first.
  if (bigRoot) v6bignode::order(proRootSide, moves, n, bigDecay);
#endif
#ifdef V32_ROOT_POLICY
  // Order root moves by a one-ply value lookahead before the first search
  // iteration. The lazy accumulator makes make/unmake exact, so this costs one
  // static evaluation per root move (only at the root). Late moves receive the
  // largest LMR reductions, so a sane initial order measurably improves them.
  {
    int cscore[128];
    for (int i = 0; i < n; ++i) {
      const int mv = moves[i];
      Undo u; makeMove(mv, u);
      cscore[i] = -evalPos(us);   // makeMove flips us; negate back to our view
      unmakeMove(mv, u);
    }
    for (int i = 1; i < n; ++i)
      for (int j = i; j > 0; --j)
        if (cscore[j] > cscore[j-1] || (cscore[j] == cscore[j-1] && moves[j] < moves[j-1])) {
          const int cs = cscore[j]; cscore[j] = cscore[j-1]; cscore[j-1] = cs;
          const int mv = moves[j]; moves[j] = moves[j-1]; moves[j-1] = mv;
        } else break;
  }
#endif
#ifdef V31_PLAN
  struct PlanCandidate { int move, slot, priority; float score; };
  PlanCandidate plan[4];
  int planCount = 0;
#endif
#if defined(V31_PLAN) && defined(V31_PLAN_ROOT_REORDER)
  bool planReordered = false;
  if (!v5ForcedRoot && n > 1 && maxDepth >= 4 && !inCheck(us) && abs(evalPosUncached(us)) <= 600) {
    for (int i = 0; i < n && planCount < 4; ++i) {
      int priority = 0;
#ifdef V9_PREDICT_TREE
#ifdef V31_LEGACY_ROOT_ORDER
      if (v9VerifyMove[moves[i]]) continue;
#else
      if (v9RootPriority[i].protectedMove) continue;
      priority = v9RootPriority[i].penalty;
#endif
#endif
      if (B[moves[i] % 100]) continue;
      plan[planCount++] = {moves[i], i, priority, proPlanAfterMove(moves[i])};
    }
#ifdef V31_ROOT_TRACE
    cerr << "info string v31trace plan";
    for (int i = 0; i < planCount; ++i)
      cerr << ' ' << moveStr(plan[i].move) << ':' << plan[i].slot << ':' << plan[i].score;
    cerr << '\n';
#endif
    for (int first = 0, last; first < planCount; first = last) {
      last = first + 1;
      while (last < planCount && plan[last].priority == plan[first].priority) ++last;
      if (last - first < 2) continue;
      const auto extremes = std::minmax_element(plan + first, plan + last,
          [](const PlanCandidate& a, const PlanCandidate& b) { return a.score < b.score; });
      const float span = extremes.second->score - extremes.first->score;
      if (span >= 0.25f) {
        int slots[4];
        for (int i = first; i < last; ++i) slots[i] = plan[i].slot;
        const float low = extremes.first->score;
        const float scale =
#ifdef V31_ABSOLUTE_ROOT_ORDER
            4.f;
#else
            16.f / span;
#endif
        const auto weight = [low, scale](const PlanCandidate& candidate) {
          return min(16.f, scale * (candidate.score - low)) - 4.f * candidate.slot;
        };
        std::stable_sort(plan + first, plan + last, [&weight](const PlanCandidate& a, const PlanCandidate& b) {
          return weight(a) > weight(b);
        });
        for (int i = first; i < last; ++i) {
          planReordered |= moves[slots[i]] != plan[i].move;
          moves[slots[i]] = plan[i].move;
        }
      }
    }
    rootBest = moves[0];
  }
#endif
#if defined(V31_PLAN) && defined(V31_PLAN_STATS) && defined(V31_PLAN_ROOT_REORDER)
#ifndef V31_ROOT_TRACE
  if (v4WorkerId == 0)
#endif
    cerr << "info string v31plan root " << planCount << " reordered " << planReordered << endl;
#endif
#ifdef V31_ROOT_TRACE
  v31TraceRootOrder(cerr, "initial", moves, n);
#endif
#if defined(V3_MATE_PROBE) && !defined(V6_NO_MATE_PROBE)
  if(!v5ForcedRoot && ms>=100
#if defined(V31_LONG_TRACE) || defined(V31_PLAN) || defined(V31_LONG_VERIFY)
     && !NODE_LIMIT
#endif
#if defined(V5_SEARCH_PIPELINE) || defined(V31_MATE_PROBE_MAIN_ONLY)
     && v4WorkerId==0
#endif
  ){
    const auto proof=v3mate::probe(min(V6_MATE_PROBE_MAX_MS, ms/V6_MATE_PROBE_DIV), V6_MATE_PROBE_NODES);
    if(proof.move && find(moves,moves+n,proof.move)!=moves+n){
      cerr<<"info string independent checking mate proved within "<<proof.plies<<" plies, "<<proof.nodes<<" proof nodes"<<endl;
      cerr<<"info depth "<<proof.plies<<" score "<<MATE-proof.plies<<" nodes "<<NODES<<" time 0 nps 0"<<endl;
#if defined(V31_VOTE_FIX) || defined(V31_VOTE_FIX2) || defined(V31_VOTE_FIX3) || defined(V31_VOTE_FIX4) || defined(V31_VOTE_CLEAN)
      cerr << "info string v31root depth " << proof.plies << " score " << (MATE - proof.plies)
           << " move " << fmtMv(proof.move) << '\n';
#endif
      return proof.move;
    }
  }
#endif
  int rbScore = 0;
  int compRootDepth = 0, compRootScore = 0;
  const auto start=chrono::steady_clock::now();
#if defined(V31_LONG_VERIFY) && !defined(V31_DYNAMIC_PLAN)
  V31RootCoverage coverage[9000];
  bool verifyPending = v4WorkerId == 0 && !v5ForcedRoot && n > 1 && (ms >= 100 || NODE_LIMIT > 0);
#ifdef V31_LONG_VERIFY_PLAY
  int verifiedLeader = 0, verifiedMove = 0, verifiedDepth = 0, verifiedScore = 0;
  int completedDepth = 0;
#endif
#endif
#ifdef V62_PRO_WORKERS
  // Lazy SMP stagger: helper threads begin their iterative deepening a few plies ahead
  // of where the main thread currently is, so they do not walk the same tree in
  // lockstep. They still fill the shared table, but from different depths, which is
  // what makes extra threads additive rather than redundant. `proDepthOffset` is
  // assigned per worker at startup (0 for the answering thread).
  const int startDepth = proDepthOffset > 0 ? 1 + proDepthOffset : 1;
#else
  const int startDepth = 1;
#endif
  #ifdef V3_LONG_PLAN
  // V3-flash: complete every iterative-deepening depth. The old step at
  // depth>=10 skipped odd iterations, so a long think could spend most of its
  // budget on an unreachable depth 12 instead of finishing depth 11 first.
  for (int depth=startDepth;depth<=maxDepth;++depth) {
#else
  for (int depth=startDepth;depth<=maxDepth;depth += ((depth>=10 && depth<maxDepth)?2:1)) {
#endif
    #ifdef V7_ASPIRATION
    int delta=45, alpha=depth>=5?max(-MATE,bestScore-delta):-MATE;
#else
    int delta=30, alpha=depth>=5?max(-MATE,bestScore-delta):-MATE;
#endif
    int beta=depth>=5?min(MATE,bestScore+delta):MATE;
    int best=-MATE,bestMove=0;
#ifdef V4_DIAG
    int lastBound=0;
#endif
    uint64_t effort[128]{};
#ifdef V31_ROOT_SORT_FIX
    int rootVal[128]; for (int k = 0; k < n; ++k) rootVal[k] = -MATE;
#endif
    while (true) {
#ifdef V31_ROOT_SORT_FIX
      for (int k = 0; k < n; ++k) rootVal[k] = -MATE;
#endif
#if defined(V3_PARTIAL_ROOT) && defined(V31_GUARD_PARTIAL_ROOT)
      int verifiedPartialMove = 0;
#endif
#ifdef V51_SEARCH_TRACE
      v51pv::stack[0].length = 0;
#endif
      best=-MATE;bestMove=0;
      int window=alpha;
      for (int i=0;i<n;++i) {
        const int move=moves[i];
        plyMove[0]=move;proPiece[0]=pidx(B[move/100])-1;
        Undo undo;makeMove(move,undo);
        const bool checking=inCheck(us);
        int extension=checking?1:0;
#if defined(V31_PLAN) && defined(V31_PLAN_SELECTIVITY)
        float planScore = 0.f, minPlan = 400.f, maxPlan = -400.f;
        bool hasPlan = false;
        for (int j = 0; j < planCount; ++j) {
          minPlan = min(minPlan, plan[j].score);
          maxPlan = max(maxPlan, plan[j].score);
          if (move == plan[j].move) { planScore = plan[j].score; hasPlan = true; }
        }
        const bool planQuiet = hasPlan && depth >= 5 && !undo.cap && !checking && maxPlan - minPlan >= 0.25f;
        if (planQuiet && planScore >= maxPlan - 0.1f * (maxPlan - minPlan)) {
          extension = 1;
#ifdef V31_PLAN_STATS
          ++v31Extensions;
#endif
        }
#endif
        const uint64_t before=NODES;
#if defined(V31_ROOT_TRACE) || defined(V31_LONG_TRACE) || defined(V31_DYNAMIC_PLAN)
        int lastReduction = 0;
        int lastBeta = i ? window + 1 : beta;
#endif
#ifdef V31_ROOT_TRACE
        bool traceFullRetry = false, traceWindowRetry = false;
#endif
        int value;
#if defined(V31_LONG_VERIFY) && !defined(V31_DYNAMIC_PLAN)
        bool fullDepth = true;
#endif
        if (!i) value=-negamax(depth-1+extension,-beta,-window,1,true);
        else {
#ifdef V3_ROOT_LMR
#ifdef V3_DEEP_ROOT
          int rootRed=depth>=4 && i>=3 && !undo.cap && !checking
#ifdef V9_PREDICT_TREE
#ifndef V31_NO_V9_ROOT_EXEMPT
            && !v9VerifyMove[move]
#endif
#endif
            ?
            clamp(proReduction[min(depth,MAXPLY-1)][min(i,127)]+(i>=8)-(depth<=5),0,depth-2):0;
#ifdef V31_NO_ROOT_LMR
          // Diagnostic: switch root late-move reductions off completely.
          rootRed = 0;
#endif
#ifdef V6_DEEP_SELECTIVE
#ifdef V31_ROOT_LMR_DEEP_ADD
          if (rootRed > 0 && depth >= 10) rootRed = clamp(rootRed + V31_ROOT_LMR_DEEP_ADD, 0, depth - 2);
#else
          if (rootRed > 0 && depth >= 10) rootRed = clamp(rootRed + 2 + (depth >= 11 ? 1 : 0), 0, depth - 2);
#endif
#endif
#if defined(V31_PLAN) && defined(V31_PLAN_SELECTIVITY)
          if (rootRed > 0 && rootRed < depth - 2 && planQuiet &&
              planScore <= minPlan + 0.1f * (maxPlan - minPlan)) {
            rootRed = min(rootRed + 1, depth - 2);
#ifdef V31_PLAN_STATS
            ++v31Reductions;
#endif
          }
#endif
#if defined(V31_PLAN) && defined(V31_VERIFY_ROOT_PLAN)
          // Keep a bounded verification depth for quiet moves sampled at the root.
          // Effort ordering can otherwise push them to the maximum late-move reduction.
          if (rootRed > 2) {
            for (int j = 0; j < planCount; ++j)
              if (move == plan[j].move) {
                rootRed = 2;
                break;
              }
          }
#endif
#ifdef V31_ROOT_LMR_CAP
          const int reduction=min(rootRed, V31_ROOT_LMR_CAP);
#else
          const int reduction=rootRed;
#endif
#else
          const int reduction=depth>=4 && i>=3 && !undo.cap && !checking?1+(depth>=7 && i>=12):0;
#endif
#if defined(V31_ROOT_TRACE) || defined(V31_LONG_TRACE) || defined(V31_DYNAMIC_PLAN)
          lastReduction = reduction;
#endif
#if defined(V31_LONG_VERIFY) && !defined(V31_DYNAMIC_PLAN)
          fullDepth = !reduction;
#endif
          value=-negamax(depth-1+extension-reduction,-window-1,-window,1,true);
          if (!STOP && reduction && value > window) {
#if defined(V31_LONG_VERIFY) && !defined(V31_DYNAMIC_PLAN)
            fullDepth = true;
#endif
#if defined(V31_ROOT_TRACE) || defined(V31_LONG_TRACE) || defined(V31_DYNAMIC_PLAN)
            lastReduction = 0;
#endif
#ifdef V31_ROOT_TRACE
            traceFullRetry = true;
#endif
            value=-negamax(depth-1+extension,-window-1,-window,1,true);
          }
#else
          value=-negamax(depth-1+extension,-window-1,-window,1,true);
#endif
          if (!STOP && value > window && value < beta) {
#if defined(V31_ROOT_TRACE) || defined(V31_LONG_TRACE) || defined(V31_DYNAMIC_PLAN)
            lastReduction = 0;
            lastBeta = beta;
#endif
#ifdef V31_ROOT_TRACE
            traceWindowRetry = true;
#endif
            value=-negamax(depth-1+extension,-beta,-window,1,true);
          }
        }
        unmakeMove(move,undo);
        effort[i]+=NODES-before;
#ifdef V31_ROOT_TRACE
        cerr << "info string v31trace search " << depth << ' ' << i << ' ' << moveStr(move)
             << " child " << depth - 1 + extension - lastReduction << " reduction " << lastReduction
             << " fullretry " << traceFullRetry << " windowretry " << traceWindowRetry
             << " stop " << STOP << " nodes " << NODES;
        if (!STOP) cerr << " value " << value << " alpha " << window << " beta " << lastBeta;
        cerr << '\n';
#endif
#ifdef V31_LONG_TRACE
        if (!STOP) {
          const auto& line = v51pv::stack[1];
          const char* bound = value <= window ? "upper" : value >= lastBeta ? "lower" : "exact";
          cerr << "info string v31long depth " << depth << " value " << value << " bound " << bound
               << " source " << line.source << " key " << line.key << " atply " << line.ply
               << " ttdepth " << line.ttDepth << " ttbound " << line.ttBound
               << " line " << moveStr(move);
          for (int j = 0; j < line.length; ++j) cerr << ' ' << moveStr(line.moves[j]);
          cerr << '\n';
        }
#endif
        if (STOP) break;
#ifdef V31_DYNAMIC_PLAN
        if (observeRoot) {
          auto& record = evidence[evidenceSlot[move]];
          record.score = value;
          record.alpha = window;
          record.beta = lastBeta;
          record.childDepth = depth - 1 + extension - lastReduction;
          record.reduction = lastReduction;
          record.bound = value <= window ? -1 : (value >= lastBeta ? 1 : 0);
          record.line = v31Line[1];
        }
#elif defined(V31_LONG_VERIFY)
        if (verifyPending) {
          auto& record = coverage[move];
          record.value = value;
          if (fullDepth) record.fullDepth = depth;
        }
#endif
        if (value>best) {best=value;bestMove=move;}
#ifdef V31_ROOT_SORT_FIX
        rootVal[i] = value;
#endif
#ifdef V51_SEARCH_TRACE
        if (value > window && value < beta) v51pv::prepend(0, move, true);
#endif
#if defined(V31_VOTE_FIX2) || defined(V31_VOTE_FIX3) || defined(V31_VOTE_FIX4) || defined(V31_VOTE_CLEAN)
        if(value>window){rootBest=move;rbScore=value;}
#elif defined(V31_VOTE_FIX)
        // Mid-iteration values are not complete: never overwrite rootBest until an iteration finishes.
#elif defined(V3_PARTIAL_ROOT)
#if defined(V31_GUARD_PARTIAL_ROOT_SCORE)
        // A fail-high can still establish a lower bound above the previous score.
        if (value > window && (!hasCompletedDepth || value > bestScore)) rootBest = move;
#elif defined(V31_GUARD_PARTIAL_ROOT)
        // An aspiration retry may be below the previous completed score.
        // Keep that iteration's move unless this pass verifies an improvement.
        if (value > window && value < beta && (!hasCompletedDepth || value > bestScore))
          verifiedPartialMove = move;
#else
        if(value>window)rootBest=move;
#endif
#endif
        window=max(window,value);
        // A fail-high is a lower bound. Widen before searching other moves;
        // continuing here would pass an inverted alpha-beta window.
        if (window>=beta) break;
      }
      if (STOP) {
#if defined(V3_PARTIAL_ROOT) && defined(V31_GUARD_PARTIAL_ROOT)
        if (verifiedPartialMove) rootBest = verifiedPartialMove;
#endif
        break;
      }
#ifdef V31_ROOT_SORT_FIX
      {
        // Rank root moves by this pass's actual searched values so next-pass LMR slots match strength order.
        int ordIdx[128];
        for (int k = 0; k < n; ++k) ordIdx[k] = k;
        std::stable_sort(ordIdx, ordIdx + n, [&](int a, int b) { return rootVal[a] > rootVal[b]; });
        int tmpMoves[128]; uint64_t tmpEff[128];
        for (int k = 0; k < n; ++k) { tmpMoves[k] = moves[ordIdx[k]]; tmpEff[k] = effort[ordIdx[k]]; }
        for (int k = 0; k < n; ++k) { moves[k] = tmpMoves[k]; effort[k] = tmpEff[k]; }
      }
#else
      const int position=int(find(moves,moves+n,bestMove)-moves);
      if (position<n) {swap(moves[0],moves[position]);swap(effort[0],effort[position]);}
#endif
#ifdef V6_BIGNODE
      // Second and later reads: if the leading big node cannot hold the window, take its
      // confidence away and re-rank the rest, so the deeper iterations spend their nodes on the
      // small nodes of the *other* big nodes instead of re-proving the same plan.
      if (bigRoot && bestMove && best <= alpha && alpha > -MATE) {
        bigDecay[v6bignode::groupOf(moves[0], proRootSide)] -= V6_BIGNODE_PIVOT_PENALTY / 100.f;
        if (n > 2) {
          int rest[128];
          const int m = n - 1;
          for (int i = 0; i < m; ++i) rest[i] = moves[i + 1];
          v6bignode::order(proRootSide, rest, m, bigDecay);
          for (int i = 0; i < m; ++i) moves[i + 1] = rest[i];
        }
      }
#endif
#ifdef V4_DIAG
      lastBound = (best<=alpha ? -1 : (best>=beta ? 1 : 0));
#endif
      if (best<=alpha && alpha>-MATE) alpha=max(-MATE,best-delta);
      else if (best>=beta && beta<MATE) beta=min(MATE,best+delta);
      else break;
      delta=min(MATE,delta*2);
    }
    if (STOP) break;
    rootBest=bestMove;bestScore=best;
    rbScore = best;
    compRootDepth = depth; compRootScore = best;
#if defined(V3_PARTIAL_ROOT) && (defined(V31_GUARD_PARTIAL_ROOT) || defined(V31_GUARD_PARTIAL_ROOT_SCORE))
    hasCompletedDepth = true;
#endif
#ifdef V51_SEARCH_TRACE
    v51pv::completed = v51pv::stack[0];
    v51pv::depth = depth;
#endif
#ifdef V31_DYNAMIC_PLAN
#ifdef V31_DYNAMIC_PLAY
    int nextChallenger = 0;
#endif
    if (observeRoot && bestMove && abs(best) < MATE - MAXPLY) {
      const auto& leader = evidence[evidenceSlot[bestMove]];
      const V31RootEvidence* former = nullptr;
      const V31RootEvidence* cycleFormer = nullptr;
      const V31RootEvidence* independent = nullptr;
      bool cycleEvent = leader.line.repetition;
      for (int i = 0; i < n; ++i) {
        auto& e = evidence[i];
#ifdef V31_ROOT_TRACE
        cerr << "info string v31dynamic record " << depth << ' ' << moveStr(e.move)
             << " score " << e.score << " alpha " << e.alpha << " beta " << e.beta
             << " child " << e.childDepth << " reduction " << e.reduction
             << " bound " << e.bound
             << " reply " << (e.line.move ? moveStr(e.line.move) : "-")
             << " repetition " << e.line.repetition << " lead " << e.previousLead
             << " risk " << e.risk << " nodes " << NODES << '\n';
#endif
        if (e.move == bestMove) continue;
        if (e.line.repetition && !e.reduction && e.previousLead && e.leadScore > e.score + 50 &&
            (!cycleFormer || e.previousLead > cycleFormer->previousLead))
          cycleFormer = &e;
        cycleEvent |= e.move == completeLeader && e.line.repetition && !e.reduction;
        if (e.line.repetition || abs(e.score) >= MATE - MAXPLY) continue;
        if (e.previousLead && e.reduction && (!former || e.previousLead > former->previousLead))
          former = &e;
        if (e.score < best - 120) continue;
        if (!independent || e.risk < independent->risk ||
            (e.risk == independent->risk && e.score > independent->score))
          independent = &e;
      }
      auto& current = evidence[evidenceSlot[bestMove]];
      if (!leader.line.repetition || !current.previousLead) {
        current.previousLead = depth;
        current.leadScore = best;
      }
      completeLeader = bestMove;
      const auto* challenger = former;
      if (independent && (cycleEvent || !former || independent->risk < former->risk))
        challenger = independent;
      if (cycleFormer && (cycleEvent || depth - cycleFormer->previousLead <= 3)) {
        challenger = cycleFormer;
        cycleEvent = true;
      }
      const bool trigger = challenger && depth < maxDepth &&
          (cycleEvent || (depth >= 6 && (former || best - challenger->score <= 45)));
      if (trigger) {
        const char* reason = cycleEvent ? "cycle" : challenger == former ? "former-leader" : "independent";
#if defined(V31_ROOT_TRACE) || !defined(V31_DYNAMIC_PLAY)
        cerr << "info string v31dynamic trigger " << depth << " reason " << reason
             << " leader " << moveStr(bestMove) << " challenger " << moveStr(challenger->move)
             << " nodes " << NODES << '\n';
#endif
#ifdef V31_DYNAMIC_PLAY
        const auto now = chrono::steady_clock::now();
        const bool late = NODE_LIMIT ? NODES >= uint64_t(NODE_LIMIT / 2)
                                    : now - start >= chrono::milliseconds(ms / 2);
        const int totalMs = ms <= 1000 ? min(35, ms * 4 / 100) : ms / 20;
        const auto stageTime = chrono::milliseconds(late ? totalMs : totalMs / 3);
        const auto probeTime = min(stageTime - spentProbeTime, DEADLINE - now - chrono::milliseconds(2));
        const long long totalNodes = (NODE_LIMIT / 100) * V31_VERIFY_PERCENT
            + (NODE_LIMIT % 100) * V31_VERIFY_PERCENT / 100;
        const long long capNodes = NODE_LIMIT
            ? min((late ? totalNodes : totalNodes / 3) - spentProbeNodes,
                  NODE_LIMIT - static_cast<long long>(NODES)) : 0;
        const bool newPair = bestMove != lastProbeLeader || challenger->move != lastProbeChallenger
            || (cycleEvent && !lastProbeCycle);
        if (newPair && (ms <= 0 || probeTime >= chrono::milliseconds(2)) &&
            (!NODE_LIMIT || capNodes >= 600)) {
          const uint64_t beforeProbe = NODES;
          const auto armTime = ms > 0 ? probeTime / 2 : chrono::steady_clock::duration::zero();
          const int verifyDepth = min(depth, ms > 0 && ms <= 100 ? 4 : V31_VERIFY_DEPTH);
          const auto first = v31VerifyMove(bestMove, verifyDepth, capNodes / 2, armTime, cerr, leader.line.move);
          V31ProbeResult second;
          const auto remaining = probeTime - (chrono::steady_clock::now() - now);
          if (!STOP && (ms <= 0 || remaining > chrono::steady_clock::duration::zero())) {
            const auto secondTime = ms > 0 ? remaining : chrono::steady_clock::duration::zero();
            const auto secondNodes = NODE_LIMIT ? capNodes - static_cast<long long>(NODES - beforeProbe) : 0;
            if (!NODE_LIMIT || secondNodes > 0)
              second = v31VerifyMove(challenger->move, verifyDepth, secondNodes, secondTime, cerr,
                                     challenger->line.move);
          }
          spentProbeNodes += NODES - beforeProbe;
          spentProbeTime += chrono::steady_clock::now() - now;
          lastProbeLeader = bestMove;
          lastProbeChallenger = challenger->move;
          lastProbeCycle = cycleEvent;
          if (first.complete && second.complete && second.value >= first.value + 50)
            nextChallenger = challenger->move;
          cerr << "info string v31dynamic pair " << depth << " reason " << reason
               << " leader " << moveStr(bestMove) << " challenger " << moveStr(challenger->move)
               << " compared " << (first.complete && second.complete)
               << " promoted " << bool(nextChallenger) << " spentnodes " << spentProbeNodes
               << " spentus " << chrono::duration_cast<chrono::microseconds>(spentProbeTime).count() << '\n';
        }
#endif
      }
    }
#elif defined(V31_LONG_VERIFY)
#ifdef V31_LONG_VERIFY_PLAY
    completedDepth = depth;
    int nextChallenger = 0;
#endif
    if (verifyPending && abs(best) < MATE - MAXPLY) {
      coverage[bestMove].leadDepth = depth;
      const int maxVerifyDepth = V31_VERIFY_DEPTH == 8 && ms >= 3000 && !NODE_LIMIT ? 10 : V31_VERIFY_DEPTH;
      const int verifyDepth = min(maxVerifyDepth, depth + 1);
      if (depth >= 6 && depth <= (V31_VERIFY_DEPTH == 6 ? 8 : maxVerifyDepth)) {
        int challenger = 0;
        for (int i = 1; i < n; ++i) {
          const int move = moves[i];
          const auto& record = coverage[move];
          if (!record.leadDepth || record.fullDepth >= depth) continue;
          if (!challenger || record.leadDepth > coverage[challenger].leadDepth) challenger = move;
        }
        const char* reason = "former-leader";
#ifdef V31_VERIFY_RIVALS
        if (!challenger) {
          reason = "rival";
          for (int i = 1; i < n; ++i) {
            const int move = moves[i];
            if (coverage[move].value < best - 100) continue;
            if (!challenger || coverage[move].value > coverage[challenger].value) challenger = move;
          }
        }
#endif
        const auto now = chrono::steady_clock::now();
        const int probeMs = ms <= 1000 ? min(35, ms * 4 / 100) : ms / 20;
        const auto probeTime = min(chrono::steady_clock::duration(chrono::milliseconds(probeMs)),
                                   DEADLINE - now - chrono::milliseconds(2));
        const long long probeNodes = NODE_LIMIT > 0
            ? min(NODE_LIMIT / 100 * V31_VERIFY_PERCENT, NODE_LIMIT - static_cast<long long>(NODES)) : 0;
        const bool needsTime = ms > 0 || !NODE_LIMIT;
        if (challenger && (!needsTime || probeTime >= chrono::milliseconds(2))
            && (!NODE_LIMIT || probeNodes >= 1000)) {
          verifyPending = false;
          cerr << "info string v31verify pair rootdepth " << depth << " depth " << verifyDepth
               << " reason " << reason << " leader " << moveStr(bestMove)
               << " challenger " << moveStr(challenger) << " nodes " << NODES
               << " capnodes " << probeNodes << " capus "
               << (needsTime ? chrono::duration_cast<chrono::microseconds>(probeTime).count() : 0) << '\n';
          const auto armTime = needsTime ? probeTime / 2 : chrono::steady_clock::duration::zero();
          const auto leader = v31VerifyMove(bestMove, verifyDepth, probeNodes / 2, armTime, cerr);
          V31ProbeResult rival;
          const auto secondTime = min(armTime, now + probeTime - chrono::steady_clock::now());
          if (!STOP && (!needsTime || secondTime > chrono::steady_clock::duration::zero()))
            rival = v31VerifyMove(challenger, verifyDepth, probeNodes / 2, secondTime, cerr);
#ifdef V31_LONG_VERIFY_PLAY
          if (leader.complete && rival.complete && abs(leader.value) < MATE - MAXPLY &&
              abs(rival.value) < MATE - MAXPLY && rival.value >= leader.value + 50) {
            verifiedLeader = bestMove;
            verifiedMove = challenger;
            verifiedScore = rival.value;
            verifiedDepth = verifyDepth;
            nextChallenger = challenger;
          }
#endif
          cerr << "info string v31verify compared " << (leader.complete && rival.complete) << '\n';
        }
      }
    }
#endif
    // Keep the PV first; expensive alternatives are examined early next time.
    for (int i=1;i<n;++i) for (int j=i+1;j<n;++j) if (effort[j]>effort[i]) {
      swap(moves[i],moves[j]);swap(effort[i],effort[j]);
    }
#if defined(V31_LONG_VERIFY_PLAY) || defined(V31_DYNAMIC_PLAY)
    if (nextChallenger) {
      const int slot = int(find(moves + 1, moves + n, nextChallenger) - moves);
      if (slot < n) swap(moves[1], moves[slot]);
    }
#endif
    const auto elapsed=chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now()-start).count();
    cerr<<"info depth "<<depth<<" score "<<best<<" nodes "<<NODES<<" time "<<elapsed
        <<" nps "<<(elapsed?NODES*1000/elapsed:0)
#ifdef V4_DIAG
        <<" bound "<<(lastBound<0?"upper":lastBound>0?"lower":"exact")
#endif
        <<" pv "<<char('a'+(rootBest/100)%9)<<char('9'-(rootBest/100)/9)<<char('a'+(rootBest%100)%9)<<char('9'-(rootBest%100)/9)
        <<endl;
    if (abs(best)>MATE-MAXPLY) break;
  }
#ifdef V31_LONG_VERIFY_PLAY
  if (verifiedMove && rootBest == verifiedLeader && completedDepth <= verifiedDepth) {
    rootBest = verifiedMove;
    const auto elapsed = chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now() - start).count();
    cerr << "info string v31verify selected " << moveStr(rootBest) << '\n';
    cerr << "info depth " << verifiedDepth << " score " << verifiedScore << " nodes " << NODES
         << " time " << elapsed << " nps " << (elapsed ? NODES * 1000 / elapsed : 0)
         << " pv " << moveStr(rootBest) << '\n';
  }
#endif
#if defined(V31_PLAN) && defined(V31_PLAN_STATS)
#ifndef V31_ROOT_TRACE
  if (v4WorkerId == 0) {
#else
  {
#endif
    cerr << "info string v31plan shallow " << v31PlanShallowCalls;
#ifdef V31_PLAN_SELECTIVITY
    cerr << " extensions " << v31Extensions << " reductions " << v31Reductions;
#endif
    cerr << endl;
  }
#endif
#ifdef V31_VOTE_CLEAN
  // Honest record: never fabricate depth=1 when zero iterations completed (compRootDepth stays 0).
  // rootBest/rbScore stay paired on the most recent root update.
  cerr << "info string v31root move " << fmtMv(rootBest) << " score " << rbScore
       << " depth " << std::max(0, compRootDepth) << '\n';
#else
  if (compRootDepth <= 0) { compRootDepth = 1; compRootScore = bestScore; }
#ifdef V31_VOTE_FIX
  cerr << "info string v31root depth " << compRootDepth << " score " << compRootScore
       << " move " << fmtMv(rootBest) << '\n';
#endif
#if defined(V31_VOTE_FIX2) || defined(V31_VOTE_FIX3) || defined(V31_VOTE_FIX4)
  cerr << "info string v31root move " << fmtMv(rootBest) << " score " << rbScore << " depth " << compRootDepth << '\n';
#endif
#endif
  return rootBest;
}
