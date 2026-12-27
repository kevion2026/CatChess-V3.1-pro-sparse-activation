// GeoLite C++ 閹兼粎鍌ㄥ鏇熸惛閿涘牅鑵戦崶鍊熻杽濡绱?
// 鐟欏嫬鍨稉?GeoLite 娑撯偓閼疯揪绱癒ING=1,ADVISOR=2,ELEPHANT=3,HORSE=4,ROOK=5,CANNON=6,PAWN=7閿涙稓瀛╁锝夌拨鐠愮喆鈧?
// 鐠х増纭剁紓鏍垳 mv = from*100 + to閿涘q = y*9+x閿涘瘔=0 姒涙垵绨崇痪鍖＄礉y=9 缁俱垹绨崇痪瑁も偓?
// UCI 鐎涙劙娉﹂敍姝禼i / isready / position fen ... [moves ...] / go movetime N | go depth N
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifndef CATCHESS_LITE2
#include <iostream>
#include <sstream>
#include <vector>
#endif
#include <string>
#include <utility>
#ifdef V5_SHARED_SEARCH
#include <atomic>
#include <memory>
#define CATCHESS_WORKER_STATE thread_local
#else
#define CATCHESS_WORKER_STATE
#endif
#if defined(CATCHESS_V3NEXT2) || defined(CATCHESS_V3NEXT3)
#define CATCHESS_V3NEXT
#endif
#ifdef CATCHESS_V3NEXT
#define CATCHESS_V3PRO
#endif
#ifdef CATCHESS_V3PRO
// Reuse the verified Max search profile, with an independent V3 evaluator.
#define CATCHESS_MAX21
#endif
#ifdef CATCHESS_V3STATIC
#define CATCHESS_MAX21
#endif

#ifdef CATCHESS_LITE2
#include "lite2_config.h"
#include <string_view>
#endif
#if defined(CATCHESS_FLASH2) || defined(CATCHESS_PRO2) || defined(CATCHESS_LITE2) || defined(CATCHESS_MAX21)
#ifndef CATCHESS_V2
#define CATCHESS_V2
#endif
#endif
#if (defined(CATCHESS_PRO2) || defined(CATCHESS_MAX21)) && !defined(PRO2_LEGACY_SEARCH)
#ifndef PRO2_SEARCH
#define PRO2_SEARCH
#endif
#endif

#if defined(CATCHESS_LITE2) || defined(CATCHESS_SELFPLAY)
// Lite carries only its own model, not the historical plane/RBF evaluators.
#elif defined(USE_STATIC)
#include "linear_weight_static.h"
#else
#include "linear_weight_aug.h"
#endif
#if defined(USE_GEO) && !defined(CATCHESS_SELFPLAY)
#include "geo_eval.h"
#endif
#ifdef CATCHESS_V2
#if defined(CATCHESS_V6_COMPACT)
#include "v6_compact_eval.h"
namespace v2engine = v6compact;
#elif defined(CATCHESS_V52)
// V5.2 Flash閿?6 鐎逛粙娈ｇ仦?+ 閹帞鐡戝▓瀣▕ + Open/End 閸欏苯銇旈敍灞藉殤娴ｆ洘顔岄幑銏″灇 v5 娴ｅ秵顥愰惄?
// 鐎圭偟骞囬敍鍫滅瑢 V4 閻?64 娑擃亞鍤庣捄顖滃瀵颁焦瀵滄担宥勭閼疯揪绱氶敍宀冪翻閸忋儱绔风仦鈧禒宥勮礋 192+32+160閵?
#include "v3_next3_features.h"
#ifdef V5_BITBOARD_GEOMETRY
#include "v5_geometry.h"
namespace v3next3 { inline void v5LineGeometry(const int8_t* board,int side,float* out) {
  v5geometry::lineGeometry(board,side,out);
} }
#define lineGeometry v5LineGeometry
#endif
#include "v4_next_eval.h"
#ifdef V5_BITBOARD_GEOMETRY
#undef lineGeometry
#endif
namespace v2engine = v4pro;
#elif defined(CATCHESS_V4)
#ifdef V4_PRO_RESIDUAL
#include "v4pro_eval.h"
#else
#include "v4_next_eval.h"
#endif
namespace v2engine = v4pro;
#elif defined(CATCHESS_V3PRO)
#ifdef CATCHESS_V3NEXT
#ifdef CATCHESS_V3NEXT3
#ifdef V4_COMPILED_BANKS
#ifdef V5_BITBOARD_GEOMETRY
#include "v3_next3_features.h"
#include "v5_geometry.h"
namespace v3next3 { inline void v5LineGeometry(const int8_t* board,int side,float* out) {
  v5geometry::lineGeometry(board,side,out);
} }
#define lineGeometry v5LineGeometry
#include "v4_fused_eval.h"
#undef lineGeometry
#else
#include "v4_fused_eval.h"
#endif
#else
#include "v3_next3_eval.h"
#endif
#elif defined(CATCHESS_V3NEXT2)
#include "v3_next2_eval.h"
#else
#include "v3_next_eval.h"
#endif
#else
#include "v3_eval.h"
#endif
namespace v2engine = v3pro;
#elif defined(CATCHESS_MAX21)
#include "max21_eval.h"
namespace v2engine = max21;
#else
#include "flash2_eval.h"
namespace v2engine = flash2;
#endif
#endif
#if defined(USE_MLP)
#include "mlp_eval.h"
#ifndef MLP_SCALE
#define MLP_SCALE 1.0f
#endif
#endif
#ifndef MIX_W
#define MIX_W 0
#endif
/* 缁岃櫣娼冪憗浣稿閻ㄥ嫬鐡欓崝娑楃瑓闂勬劧绱欓崣灞炬煙闂堢偛鐨㈢€涙劕濮忛幀璇叉嫲閿涘鈧倷缍嗘禍搴㈩劃閸婅壈顫嬫稉鐑樼暙鐏炩偓閿涘瞼顩﹂悽銊р敄閻偓閵?*/
#ifndef NULL_MIN_MAT
#define NULL_MIN_MAT 1800
#endif
/* qsearch 閻ㄥ嫭娓剁亸?ply 閺?2閿涘牊鐗撮懞鍌滃仯 negamax 閻?ply 娑?1閿涘绱濋梼鍫濃偓鐓庡晸閹?1 娴兼俺顔€鐞涖儱鍘?
   鐏忓棗鍟楅惃鍕敩閻焦妗堟潻婊€绗夐幍褑顢戦敍鍫濆嚒妤犲矁鐦夐敍姘磻娑撳簼绗夊鈧紒鎾寸亯闁劒缍呴惄绋挎倱閿涘鈧?*/
#ifndef QS_CHECK_PLY
#define QS_CHECK_PLY 4
#endif

using namespace std;

static const int RED = 1, BLACK = -1;
enum { EMPTY = 0, KING = 1, ADVISOR = 2, ELEPHANT = 3, HORSE = 4, ROOK = 5, CANNON = 6, PAWN = 7 };
static const int PV[8] = {0, 0, 200, 200, 450, 900, 450, 100};
static const int MATE = 30000;
#ifdef CATCHESS_LITE2
static const int MAXPLY = 64;
#else
static const int MAXPLY = 96;
#endif

static CATCHESS_WORKER_STATE int8_t B[90];
#ifdef CATCHESS_V2
static CATCHESS_WORKER_STATE v2engine::Accumulator flashAcc;
#endif
static CATCHESS_WORKER_STATE int us = RED;
static CATCHESS_WORKER_STATE uint64_t KEY = 0;
static CATCHESS_WORKER_STATE uint64_t Z[90][15];
static const uint64_t ZSIDE = 0x9e3779b97f4a7c15ULL;
/* 闁插秴顦茬仦鈧棃銏犲坊閸欒绱伴悳顖氳埌缂傛挸鍟块妴鍌氬斧鐎圭偟骞囬悽?2048 鐎规岸鏆遍弫鎵矋娑撴柨褰ч崘娆忓煂 2048 鐏忓崬浠犻敍?
   闂€鍨嚠鐏炩偓閸?keyHist 閸忋劍妲搁弮褍鈧》绱辩槐銏犵穿娑旂喎浜告禍鍡曠娴ｅ稄绱濈€圭偤妾禒搴㈡弓閸涙垝鑵戞潻鍥櫢婢跺秴鐪棃顫偓?*/
static const int HIST_BITS = 12;
static const int HIST_SIZE = 1 << HIST_BITS;
static const int HIST_MASK = HIST_SIZE - 1;
static CATCHESS_WORKER_STATE uint64_t keyHist[HIST_SIZE];
#ifdef V31_CYCLE_RULE_SCORE
// Per-ply move/capture codes for exact cycle flag reconstruction (ring parallel to keyHist;
// active indices < histLen are always the latest writers, so unmakeMove needs no restore).
static CATCHESS_WORKER_STATE int moveCodeHist[HIST_SIZE];
static CATCHESS_WORKER_STATE int8_t capHist[HIST_SIZE];
#endif
// Shared cross-thread stop flag (set by UCI `stop` from coordinator thread).
static std::atomic<bool> g_stopSearch{false};
static CATCHESS_WORKER_STATE int gameHistLen = 0;
static CATCHESS_WORKER_STATE uint64_t gameKeyHist[HIST_SIZE];
static CATCHESS_WORKER_STATE int gameMoveHist[HIST_SIZE];
static CATCHESS_WORKER_STATE uint8_t gameFlagHist[HIST_SIZE];
static CATCHESS_WORKER_STATE int8_t gameSideHist[HIST_SIZE];
static CATCHESS_WORKER_STATE int histLen = 0;
static CATCHESS_WORKER_STATE int repStart = 0;   // 缁岃櫣娼冩稊瀣閻ㄥ嫬宸婚崣韫瑝閼宠棄寮稉搴＄秼閸撳秴鐡欓弽鎴犳畱闁插秴顦插Λ鈧ù?

static inline int fx(int s) { return s % 9; }
static inline int fy(int s) { return s / 9; }
static inline int pidx(int p) { return p > 0 ? p : 7 - p; }
static inline int other(int s) { return -s; }
static inline bool onBoard(int x, int y) { return x >= 0 && x < 9 && y >= 0 && y < 10; }
static inline int sqOf(int x, int y) { return y * 9 + x; }
static inline bool inPalace(int x, int y, int side) {
  return x >= 3 && x <= 5 && (side == RED ? (y >= 7 && y <= 9) : (y >= 0 && y <= 2));
}
static inline bool crossedRiver(int y, int side) { return side == RED ? y <= 4 : y >= 5; }

// ---------------------------------------------------------------- Zobrist
static uint64_t splitmix64(uint64_t &s) {
  uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}
static void initZobrist() {
  uint64_t s = 20261115ULL;
  for (int i = 0; i < 90; i++)
    for (int p = 0; p < 15; p++) Z[i][p] = 0;
  for (int i = 0; i < 90; i++)
    for (int p = 1; p < 15; p++) Z[i][p] = splitmix64(s);
}

// ---------------------------------------------------------------- 濡娲?
static uint64_t computeKey() {
  uint64_t k = 0;
  for (int i = 0; i < 90; i++) if (B[i]) k ^= Z[i][pidx(B[i])];
  if (us == BLACK) k ^= ZSIDE;
  return k;
}
#ifdef V3_CORRECTION
static CATCHESS_WORKER_STATE uint64_t STRUCTKEY;
static inline bool structurePiece(int p){return p && (abs(p)<=ELEPHANT || abs(p)==PAWN);}
static uint64_t computeStructureKey(){uint64_t k=0;for(int s=0;s<90;++s)if(structurePiece(B[s]))k^=Z[s][pidx(B[s])];return k;}
#endif


/* FEN 鐟欙絾鐎介敍姘帥鐟欙絽鍩屾稉瀛樻閻╂﹫绱濋崗銊╁劥閺嶏繝鐛欓柅姘崇箖閹靛秵褰佹禍銈冣偓?
   閸樼喎鐤勯悳鎷岀珶鐟欙綀绔熼崘?B[]閿涘矂浜ｉ崚?"position fen garbage" 娴兼碍濡稿Λ瀣磸濞撳懐鈹栭崡瀵稿弾鐢憡鎮崇槐顫礉
   閻绗傞崢璁崇瑝瀹曗晪绱濈€圭偤妾弰顖氭躬缁岃櫣娲忔稉濠佽础鐠у府绱辨潻娆撳櫡鐟曚焦鐪?10 鐞涘被鈧焦鐦＄悰?閳? 閸掓ぜ鈧礁寮婚弬鐟版倗閹澘銈芥稉鈧亸鍡愨偓?*/
#ifdef CATCHESS_LITE2
using CommandText = std::string_view;
#else
using CommandText = const string&;
#endif
static bool setFen(CommandText fen) {
  int8_t nb[90] = {0};
  int x = 0, y = 0;
  size_t i = 0;
  for (; i < fen.size(); i++) {
    char c = fen[i];
    if (c == ' ' || c == '\t') break;
    if (c == '/') {
      if (x != 9) return false;        // 濮ｅ繗顢戣箛鍛淬€忛幁鏉裤偨 9 閺嶇》绱欏銈呭閸欘亝鐓?x>9閿涘瞼鈹栫悰?閻叀顢戞导姘础鏉╁浄绱?
      if (++y > 9) return false;
      x = 0;
      continue;
    }
    if (c >= '1' && c <= '9') {
      x += c - '0';
      if (x > 9) return false;
      continue;
    }
    int p = 0;
    switch (tolower(c)) {
      case 'k': p = KING; break;
      case 'a': p = ADVISOR; break;
      case 'b': p = ELEPHANT; break;
      case 'n': p = HORSE; break;
      case 'r': p = ROOK; break;
      case 'c': p = CANNON; break;
      case 'p': p = PAWN; break;
      default: return false;
    }
    if (c >= 'a' && c <= 'z') p = -p;   // 鐏忓繐鍟?姒涙垶鏌?
    if (x >= 9) return false;
    nb[sqOf(x, y)] = (int8_t)p;
    x++;
  }
  if (x != 9) return false;              // 閺堚偓閸氬簼绔寸悰灞界箑妞ょ粯浼嗘總?9 閺嶇》绱欏銈呭閸欘亝鐓℃禍?x>9閿涘瞼鐓悰灞肩窗濠曞繗绻冮敍?
  if (y != 9) return false;             // 韫囧懘銆忓锝呫偨 10 鐞?
  int rk = 0, bk = 0;
#ifdef CATCHESS_LITE2
  constexpr int pieceLimit[] = {0, 1, 2, 2, 2, 2, 2, 5};
  int counts[2][8]{};
#endif
  for (int sIdx = 0; sIdx < 90; sIdx++) {
    if (nb[sIdx] == KING) rk++;
    else if (nb[sIdx] == -KING) bk++;
#ifdef CATCHESS_LITE2
    const int piece = nb[sIdx], type = std::abs(piece);
    if (piece && ++counts[piece < 0][type] > pieceLimit[type]) return false;
#endif
  }
  if (rk != 1 || bk != 1) return false; // 鐏忓棗绔荤紓鍝勩亼閹存牠鍣告径宥囨畱鐏炩偓闂堫澀绗夐幒銉ュ綀

  memcpy(B, nb, sizeof(B));
#ifdef CATCHESS_V2
  flashAcc.reset(B);
#endif
  us = RED;
  while (i < fen.size() && (fen[i] == ' ' || fen[i] == '\t')) i++;
  if (i < fen.size() && (fen[i] == 'b' || fen[i] == 'B')) us = BLACK;
  histLen = 0;
  repStart = 0;
  KEY = computeKey();
#ifdef V3_CORRECTION
  STRUCTKEY=computeStructureKey();
#endif
  keyHist[0] = KEY;
  gameHistLen = 0;
  gameKeyHist[0] = KEY;
  return true;
}

static string fenOf() {
  string out;
  for (int y = 0; y < 10; y++) {
    int empty = 0;
    for (int x = 0; x < 9; x++) {
      int p = B[sqOf(x, y)];
      if (!p) { empty++; continue; }
      if (empty) { out += char('0' + empty); empty = 0; }
      char c = "?kabnrcp"[abs(p)];
      out += (p > 0) ? (char)toupper(c) : c;
    }
    if (empty) out += char('0' + empty);
    if (y != 9) out += '/';
  }
  out += (us == RED ? " w" : " b");
  return out;
}

// ---------------------------------------------------------------- 鐠х増纭堕悽鐔稿灇
struct Move { int mv; int score; };
#ifdef V4_FAST_MOVES
#include "v4pro_moves.h"
#endif
#ifdef V6_BENCH_COUNT
// Diagnostic counters (never shipped): how often each hot primitive runs per node.
CATCHESS_WORKER_STATE uint64_t cEval, cPseudo, cLegalMove, cMake;
#endif
static int genPseudo(int side, int *out) {
#ifdef V6_BENCH_COUNT
  ++cPseudo;
#endif
#ifdef V4_FAST_MOVES
  return v4moves::generate(B,side,out);
#endif
  int n = 0;
  auto push = [&](int from, int x, int y) {
#ifdef CATCHESS_LITE2
    // Unreachable FENs may have more pseudo-moves than a legal game.
    if (n >= 128) return;
#endif
    out[n++] = from * 100 + sqOf(x, y);
  };
  for (int s = 0; s < 90; s++) {
    int p = B[s];
    if (!p || (p > 0) != (side > 0)) continue;
    int x = fx(s), y = fy(s), a = abs(p);
    if (a == KING) {
      static const int dx[4] = {0, 0, 1, -1}, dy[4] = {1, -1, 0, 0};
      for (int d = 0; d < 4; d++) {
        int nx = x + dx[d], ny = y + dy[d];
        if (!onBoard(nx, ny) || !inPalace(nx, ny, side)) continue;
        if (B[sqOf(nx, ny)] && (B[sqOf(nx, ny)] > 0) == (side > 0)) continue;
        push(s, nx, ny);
      }
      continue;
    }
    if (a == ADVISOR) {
      static const int dx[4] = {1, 1, -1, -1}, dy[4] = {1, -1, 1, -1};
      for (int d = 0; d < 4; d++) {
        int nx = x + dx[d], ny = y + dy[d];
        if (!onBoard(nx, ny) || !inPalace(nx, ny, side)) continue;
        if (B[sqOf(nx, ny)] && (B[sqOf(nx, ny)] > 0) == (side > 0)) continue;
        push(s, nx, ny);
      }
      continue;
    }
    if (a == ELEPHANT) {
      static const int dx[4] = {2, 2, -2, -2}, dy[4] = {2, -2, 2, -2};
      for (int d = 0; d < 4; d++) {
        int nx = x + dx[d], ny = y + dy[d];
        if (!onBoard(nx, ny)) continue;
        if (side == RED ? ny < 5 : ny > 4) continue;  // 鐠炩€茬瑝鏉╁洦娓?
        int mx = x + dx[d] / 2, my = y + dy[d] / 2;
        if (B[sqOf(mx, my)]) continue;                 // 婵夌偠钖勯惇?
        if (B[sqOf(nx, ny)] && (B[sqOf(nx, ny)] > 0) == (side > 0)) continue;
        push(s, nx, ny);
      }
      continue;
    }
    if (a == HORSE) {
      static const int dx[8] = {1, 2, 2, 1, -1, -2, -2, -1};
      static const int dy[8] = {2, 1, -1, -2, -2, -1, 1, 2};
      for (int d = 0; d < 8; d++) {
        int nx = x + dx[d], ny = y + dy[d];
        if (!onBoard(nx, ny)) continue;
        int lx = x + (abs(dx[d]) == 2 ? (dx[d] > 0 ? 1 : -1) : 0);
        int ly = y + (abs(dy[d]) == 2 ? (dy[d] > 0 ? 1 : -1) : 0);
        if (B[sqOf(lx, ly)]) continue;  // 闊晠鈹堥懙?
        if (B[sqOf(nx, ny)] && (B[sqOf(nx, ny)] > 0) == (side > 0)) continue;
        push(s, nx, ny);
      }
      continue;
    }
    if (a == ROOK || a == CANNON) {
      static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
      for (int d = 0; d < 4; d++) {
        int nx = x, ny = y, screen = 0;
        while (true) {
          nx += dx[d]; ny += dy[d];
          if (!onBoard(nx, ny)) break;
          int q = B[sqOf(nx, ny)];
          if (a == ROOK) {
            if (!q) push(s, nx, ny);
            else {
              if ((q > 0) != (side > 0)) push(s, nx, ny);
              break;
            }
          } else {
            if (!q) { if (!screen) push(s, nx, ny); continue; }
            if (!screen) { screen = 1; continue; }
            if ((q > 0) != (side > 0)) push(s, nx, ny);
            break;
          }
        }
      }
      continue;
    }
    if (a == PAWN) {
      int fyStep = (side == RED ? -1 : 1);
      int nx = x, ny = y + fyStep;
      if (onBoard(nx, ny)) {
        int q = B[sqOf(nx, ny)];
        if (!q || (q > 0) != (side > 0)) push(s, nx, ny);
      }
      if (crossedRiver(y, side)) {
        for (int d = -1; d <= 1; d += 2) {
          nx = x + d; ny = y;
          if (!onBoard(nx, ny)) continue;
          int q = B[sqOf(nx, ny)];
          if (!q || (q > 0) != (side > 0)) push(s, nx, ny);
        }
      }
      continue;
    }
  }
  return n;
}

// ---------------------------------------------------------------- 閺€璇插毊濡偓濞?
static bool attacked(int target, int by) {
  int tx = fx(target), ty = fy(target);
  /* 閻?婢诡偄褰ч崷銊ょ瘈鐎诡偄鍞撮敍灞惧 9 閺嶈壈鈧奔绗夐弰顖氬弿閻?90 閺?*/
  int ylo = (by == RED ? 7 : 0), yhi = (by == RED ? 9 : 2);
  for (int y = ylo; y <= yhi; y++) {
    for (int x = 3; x <= 5; x++) {
      int p = B[sqOf(x, y)];
      if (!p) continue;
      if (p == (by > 0 ? KING : -KING)) {
        /* 鏉╂瑩鍣烽惃?attacked 閸欘亜娲栫粵鏂烩偓宀冾嚉閺嶅吋妲搁崥锕侇潶閺€璇插毊閵嗗稄绱濇稉?JS/Python 閻楃懓绶涢崣锝呯窞娑撯偓閼疯揪绱?
           鐏忓棗绔婚崣顏勬躬閻╂悂鍋﹂弽鍏肩€幋鎰暰閸戜紮绱辨鐐茬殺閸欙妇鏁?kingsFacing() 閸?inCheck 闁插苯顦╅悶鍡愨偓?
           閸樼喎鐤勯悳鐗堝Ω閵嗗苯鎮撻崚妤佹￥闁喗灏呴妴宥勭瘍缁犳绻橀弶銉礉娴兼俺顔€ 6 娑擃亙绡€鐎诡偄鈻夐懗浣哄瀵颁礁婀亸鍡楃閻撗囨桨閺冭泛浜哥粋鏄忣唲缂佸啫鍨庣敮鍐︹偓?*/
        if (abs(x - tx) + abs(y - ty) == 1) return true;
      } else if (p == (by > 0 ? ADVISOR : -ADVISOR)) {
        /* 婢?娴犳洖褰ч懗钘夋躬娑旀繂顔傞崘鍛灘鐞涘矉绱濋惄顔界垼閺嶉棿绡冭箛鍛淬€忛拃钘夋躬閸氬奔绔存稊婵嗩唫閿涘苯鎯侀崚娆庣窗鐠囶垱濮ゆ稊婵嗩唫婢舵牞顫﹂弨璇插毊 */
        if (tx >= 3 && tx <= 5 && ty >= ylo && ty <= yhi &&
            abs(x - tx) == 1 && abs(y - ty) == 1) return true;
      }
    }
  }
  /* 鐠炩€冲涧閸?7 娑擃亜娴愮€规氨鍋ｆ担?*/
  static const int ex[7] = {2, 6, 0, 4, 8, 2, 6};
  static const int ey[7] = {0, 0, 2, 2, 2, 4, 4};
  for (int i = 0; i < 7; i++) {
    int x = ex[i], y = (by == RED ? 9 - ey[i] : ey[i]);
    int p = B[sqOf(x, y)];
    if (p != (by > 0 ? ELEPHANT : -ELEPHANT)) continue;
    if (abs(x - tx) != 2 || abs(y - ty) != 2) continue;
    if (by == RED ? ty < 5 : ty > 4) continue;  // 鐠炩€茬瑝閼冲€熺箖濞岃櫕鏁鹃崙?
    int mx = (x + tx) / 2, my = (y + ty) / 2;
    if (!B[sqOf(mx, my)]) return true;
  }
  // 妞?
  static const int hdx[8] = {1, 2, 2, 1, -1, -2, -2, -1};
  static const int hdy[8] = {2, 1, -1, -2, -2, -1, 1, 2};
  for (int d = 0; d < 8; d++) {
    int x = tx + hdx[d], y = ty + hdy[d];
    if (!onBoard(x, y)) continue;
    int p = B[sqOf(x, y)];
    if (!p || p != (by > 0 ? HORSE : -HORSE)) continue;
    /* 娴犲酣鈹?x,y)閻鎮滈惄顔界垼(tx,ty)閿涙岸鈹堥懙鍨躬闂€鑳叡閺傜懓鎮滅槐褔鍋︽す顒傛畱闁絼绔撮弽?*/
    int ox = tx - x, oy = ty - y;
    int lx, ly;
    if (abs(ox) == 2) { lx = x + (ox > 0 ? 1 : -1); ly = y; }
    else { lx = x; ly = y + (oy > 0 ? 1 : -1); }
    if (!B[sqOf(lx, ly)]) return true;
  }
  // 鏉?閻?
  static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
  for (int d = 0; d < 4; d++) {
    int x = tx, y = ty, screen = 0;
    while (true) {
      x += dx[d]; y += dy[d];
      if (!onBoard(x, y)) break;
      int p = B[sqOf(x, y)];
      if (!p) continue;
      if (screen == 0) {
        if (p == (by > 0 ? ROOK : -ROOK)) return true;
        screen = 1;
      } else {
        if (p == (by > 0 ? CANNON : -CANNON)) return true;
        break;
      }
    }
  }
  // 閸?閸?
  if (by == RED) {
    if (onBoard(tx, ty + 1)) {
      int p = B[sqOf(tx, ty + 1)];
      if (p == PAWN) return true;
    }
    for (int d = -1; d <= 1; d += 2) {
      int x = tx + d, y = ty;
      if (!onBoard(x, y)) continue;
      if (B[sqOf(x, y)] == PAWN && crossedRiver(y, RED)) return true;
    }
  } else {
    if (onBoard(tx, ty - 1)) {
      int p = B[sqOf(tx, ty - 1)];
      if (p == -PAWN) return true;
    }
    for (int d = -1; d <= 1; d += 2) {
      int x = tx + d, y = ty;
      if (!onBoard(x, y)) continue;
      if (B[sqOf(x, y)] == -PAWN && crossedRiver(y, BLACK)) return true;
    }
  }
  return false;
}

static int kingSq(int side) {
  int ylo = (side == RED ? 7 : 0), yhi = (side == RED ? 9 : 2);
  for (int y = ylo; y <= yhi; y++)
    for (int x = 3; x <= 5; x++) {
      int p = B[sqOf(x, y)];
      if (p == (side > 0 ? KING : -KING)) return sqOf(x, y);
    }
  return -1;
}
#ifdef V4_FAST_CHECK
#include "v4pro_check.h"
#endif
static bool inCheck(int side) {
  int k = kingSq(side);
  if (k < 0) return true;
#ifdef V4_FAST_CHECK
  return v4check::checked(B,k,side);
#endif
  if (attacked(k, other(side))) return true;
  /* 妞嬬偛鐨㈤敍姘殺鐢懎鎮撻崚妞剧瑬娑擃參妫块弮鐘茬摍閿涘瞼鐡戦崥宀冾潶鐏忓棎鈧繘ttacked() 娑撳秴鍟€閹垫寧濯存潻娆庣閺夆槄绱?
     閸ョ姳璐熺€瑰啫鎮撻弮鑸垫箛閸?45 缂佸澹掑浣烘畱閵嗗奔绡€鐎诡偉顫﹂弨璇插毊閺嶅吋鏆熼妴宥忕礉韫囧懘銆忔稉?JS/Python 閸欙絽绶炴稉鈧懛娣偓?*/
  int ek = kingSq(other(side));
  if (ek >= 0 && fx(k) == fx(ek)) {
    int lo = min(fy(k), fy(ek)) + 1, hi = max(fy(k), fy(ek));
    bool clear = true;
    for (int y = lo; y < hi; y++) if (B[sqOf(fx(k), y)]) { clear = false; break; }
    if (clear) return true;
  }
  return false;
}

// ---------------------------------------------------------------- make / unmake
struct Undo {
  int cap;
  uint64_t key, overwritten;
#ifdef V3_CORRECTION
  uint64_t structure;
#endif
#ifdef CATCHESS_V2
  int priorRepStart;
#endif
};
#ifdef V3_LAZY_ACC
#ifdef V5_SHARED_SEARCH
#include "v5_lazy_acc.h"
#else
#include "v3_lazy_acc.h"
#endif
#endif
static inline int makeMove(int mv, Undo &u) {
#ifdef V6_BENCH_COUNT
  ++cMake;
#endif
  int f = mv / 100, t = mv % 100;
  int cap = B[t];
  u.cap = cap; u.key = KEY;
  if (cap) KEY ^= Z[t][pidx(cap)];
  int p = B[f];
#ifdef V3_CORRECTION
  u.structure=STRUCTKEY;
  if(structurePiece(p))STRUCTKEY^=Z[f][pidx(p)]^Z[t][pidx(p)];
  if(structurePiece(cap))STRUCTKEY^=Z[t][pidx(cap)];
#endif
#ifdef CATCHESS_V2
#ifdef V3_LAZY_ACC
  if(v3lazy::active)v3lazy::push(f,t,p,cap);
  else
#endif
  flashAcc.move<false>(f, t, p, cap);
#endif
  KEY ^= Z[f][pidx(p)];
  KEY ^= Z[t][pidx(p)];
  B[t] = (int8_t)p; B[f] = 0;
  KEY ^= ZSIDE;
  us = other(us);
  histLen++;
#ifdef CATCHESS_V2
  u.priorRepStart = repStart;
  if (cap) repStart = histLen;  // Positions before an irreversible capture cannot repeat.
#endif
  u.overwritten = keyHist[histLen & HIST_MASK];
  keyHist[histLen & HIST_MASK] = KEY;
#ifdef V31_CYCLE_RULE_SCORE
  moveCodeHist[histLen & HIST_MASK] = mv;
  capHist[histLen & HIST_MASK] = (int8_t)cap;
#endif
  return cap;
}
static inline void unmakeMove(int mv, const Undo &u) {
  int f = mv / 100, t = mv % 100;
#ifdef CATCHESS_V2
#ifdef V3_LAZY_ACC
  if(v3lazy::active)v3lazy::pop();
  else
#endif
  flashAcc.move<true>(f, t, B[t], u.cap);
  repStart = u.priorRepStart;
#endif
  B[f] = B[t]; B[t] = (int8_t)u.cap;
  KEY = u.key;
#ifdef V3_CORRECTION
  STRUCTKEY=u.structure;
#endif
  us = other(us);
  if (histLen > 0) {
    keyHist[histLen & HIST_MASK] = u.overwritten;
    histLen--;
  }
}

#ifdef CATCHESS_V2
// Trial moves for legality are not search nodes. Keep the evaluator, hash and
// repetition history untouched while temporarily probing the board.
struct LegalProbe {
  int side, king;
  bool checked;
#ifdef V4_FAST_CHECK
  explicit LegalProbe(int s) : side(s), king(kingSq(s)), checked(king<0 || v4check::checked(B,king,s)) {}
#else
  explicit LegalProbe(int s) : side(s), king(kingSq(s)), checked(inCheck(s)) {}
#endif
  bool legal(int mv) const {
    if (king < 0) return false;
    const int f = mv / 100, t = mv % 100, p = B[f], cap = B[t];
    if (!checked && std::abs(p) != KING) {
      auto distant = [&](int sq) {
        const int dx = std::abs(fx(sq) - fx(king)), dy = std::abs(fy(sq) - fy(king));
        return dx && dy && (dx > 2 || dy > 2);
      };
      if (distant(f) && distant(t)) return true;
    }
    B[t] = p; B[f] = 0;
    const bool ok = !inCheck(side);
    B[f] = p; B[t] = cap;
    return ok;
  }
};
#endif

static int genLegal(int side, int *out) {
  int tmp[128];
  int n = genPseudo(side, tmp), m = 0;
#if defined(CATCHESS_V2)
  const LegalProbe probe(side);
  for (int i = 0; i < n; ++i) if (probe.legal(tmp[i])) out[m++] = tmp[i];
#elif defined(GENLEGAL_FAST)
  /* 閸欘亝婀佹潻娆庣瑏缁崵娼冨▔鏇熷閸欘垵鍏橀幎濠呭殰鐎硅泛鐨㈤弳鎾苟閸戠儤娼甸敍灞藉従娴ｆ瑧娲块幒銉︽杹鐞涘矉绱?
       閳?瀹歌鲸鏌熷锝堫潶鐏忓棴绱欐禒璁崇秿閻偓濞夋洟鍏樼憰浣割槻閺嶉潻绱?
       閳?鐠ф澘鐨?
       閳?鐠ч鍋ｆ稉搴＄殺閵嗗苯鎮撶悰?閸氬苯鍨妴宥忕礄鏉烇负鈧胶鍋栭妴浣哥殺閻撗囨桨閿涘绱濋幋鏍獩鐏忓棗鍨忓В鏃堟穿婢额偉绐涚粋?閳?2閿涘牓鈹堥懙鍖＄礆
     鐠炩剝顥愬▽鈩冩箒閺傛粎鍤庨梹鍨徍閸ｎ煉绱濈挒?婢诡偉铔嬮弬婊呭殠娑撳秵鐎幋鎰閸掕绱濋幍鈧禒銉ㄧ箹閺勵垰鐣ㄩ崗銊ょ瑐閻ｅ被鈧?*/
  const int k = kingSq(side);
  const bool inChk = inCheck(side);   // 閸氼偊顥ｇ亸鍡礉娑撳秷鍏橀崣顏囩殶 attacked()
  const int kx = k % 9, ky = k / 9;
  for (int i = 0; i < n; i++) {
    int mv = tmp[i], f = mv / 100, t2 = mv % 100;
    int pt = B[f]; pt = pt > 0 ? pt : -pt;
    /* 鐠ч鍋ｆ稉搴ｇ矒閻愬綊鍏樼憰浣烘箙閿涙俺鎯ら崷銊ョ殺閻ㄥ嫯顢戦崚妞剧瑐娴兼氨绮伴悙顔肩秼閻愵喗鐏﹂敍灞芥倱閺嶇柉鍏橀柅浣哥殺閵?*/
    const int fx = f % 9, fy = f / 9, tx = t2 % 9, ty = t2 / 9;
    const int dxf = fx > kx ? fx - kx : kx - fx, dyf = fy > ky ? fy - ky : ky - fy;
    const int dxt = tx > kx ? tx - kx : kx - tx, dyt = ty > ky ? ty - ky : ky - ty;
    const bool nearF = (dxf <= 2 && dyf <= 2), nearT = (dxt <= 2 && dyt <= 2);
    const bool lineF = (dxf == 0 || dyf == 0), lineT = (dxt == 0 || dyt == 0);
    if (!inChk && pt != KING && !nearF && !nearT && !lineF && !lineT) { out[m++] = mv; continue; }
    Undo u;
    makeMove(mv, u);
    if (!inCheck(other(us))) out[m++] = mv;
    unmakeMove(mv, u);
  }
#else
  for (int i = 0; i < n; i++) {
    Undo u;
    makeMove(tmp[i], u);
    if (!inCheck(other(us))) out[m++] = tmp[i];
    unmakeMove(tmp[i], u);
  }
#endif
  return m;
}

// ---------------------------------------------------------------- 鐠囧嫪鍙?
// 200k 閻喖宕辨ジ鍏肩垼缁涙崘顔勭紒鍐畱缁炬寧鈧勵棎鐎涙劕閽╅棃銏∧侀崹瀣剁窗缁涘鐜禍搴☆劅娑旂姴鍩岄惃鍕摍閸?PST閿涘(濡鐡欓弫?閵?
#if !defined(CATCHESS_LITE2) && !defined(CATCHESS_SELFPLAY)
static int evalPosPlane(int side) {
  float s = LB;
  int pawnR[9] = {0}, pawnB[9] = {0};
  int ownR[10], ownP[10], nR = 0, nP = 0;
  int ksq = -1, ownAdv = 0, ownEle = 0;
  for (int i = 0; i < 90; i++) {
    int p = B[i];
    if (!p) continue;
    int a = abs(p), x = fx(i), y = fy(i);
    int nx = side > 0 ? x : 8 - x;
    int ny = side > 0 ? y : 9 - y;
    bool own = (p > 0) == (side > 0);
    int ch = (a - 1) + (own ? 0 : 7);
    s += LW[ch][ny * 9 + nx];
    if (a == PAWN) { if (p > 0) pawnR[x]++; else pawnB[x]++; }
    if (own && a == ROOK && nR < 10) ownR[nR++] = i;
    if (own && a == PAWN && nP < 10) ownP[nP++] = i;
    if (own && a == KING) ksq = i;
    if (own && a == ADVISOR) ownAdv++;
    if (own && a == ELEPHANT) ownEle++;
  }
  if (ksq < 0) return -MATE / 2;  /* 閻滃顫﹂崥鍐跨窗閹兼粎鍌ㄦ稉顓濈瑝鎼存柨鍤悳甯礉閸忔粌绨?*/
#ifndef USE_STATIC
  /* 8 娑擃亜鍤戞担鏇犲瀵颁緤绱伴弶鍐櫢閻?20 娑撳洨姣婇崡锟犲閺嶅洨顒烽崶鐐茬秺鐎涳缚绡勯敍灞肩瑝閸愬秵澧滅拫?*/
  float f[8] = {0};
  {
    int kx = fx(ksq), ky = fy(ksq);
    static const int dx4[4] = {1, -1, 0, 0}, dy4[4] = {0, 0, 1, -1};
    for (int d = 0; d < 4; d++) {
      int cx = kx, cy = ky, seen = 0;
      while (true) {
        cx += dx4[d]; cy += dy4[d];
        if (!onBoard(cx, cy)) break;
        int q = B[sqOf(cx, cy)];
        if (!q) continue;
        bool enemy = (q > 0) != (side > 0);
        int a = abs(q);
        if (seen == 0) {
          if (enemy && a == ROOK) f[0] += 1;
          seen = 1;
        } else {
          if (enemy && a == CANNON) f[1] += 1;
          break;
        }
      }
    }
    static const int hx[8] = {1, 2, 2, 1, -1, -2, -2, -1};
    static const int hy[8] = {2, 1, -1, -2, -2, -1, 1, 2};
    for (int k = 0; k < 8; k++) {
      int cx = kx + hx[k], cy = ky + hy[k];
      if (!onBoard(cx, cy)) continue;
      int q = B[sqOf(cx, cy)];
      if (q && (q > 0) != (side > 0) && abs(q) == HORSE) f[2] += 1;
    }
    for (int d = 0; d < 4; d++) {
      int cx = kx + dx4[d], cy = ky + dy4[d];
      if (!onBoard(cx, cy)) continue;
      int q = B[sqOf(cx, cy)];
      if (q && (q > 0) != (side > 0) && abs(q) == PAWN) f[3] += 1;
    }
    f[4] = (float)ownAdv;
    f[5] = (float)ownEle;
  }
  /* 鏉烇妇娈戦張鍝勫З閹?*/
  for (int k = 0; k < nR; k++) {
    int i = ownR[k], x = fx(i), y = fy(i), mob = 0;
    static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
    for (int d = 0; d < 4; d++) {
      int cx = x, cy = y;
      while (true) {
        cx += dx[d]; cy += dy[d];
        if (!onBoard(cx, cy)) break;
        int q = B[sqOf(cx, cy)];
        if (q) { if ((q > 0) != (side > 0)) mob++; break; }
        mob++;
      }
    }
    f[6] += (float)min(mob, 14);
  }
  /* 闁俺鐭鹃崗纰夌礄閸?闁崵鍤庨弮鐘差嚠閺傜懓鍙洪敍?*/
  for (int k = 0; k < nP; k++) {
    int i = ownP[k], x = fx(i);
    int blocked = 0;
    for (int ff = max(0, x - 1); ff <= min(8, x + 1); ff++) {
      if (B[i] > 0) blocked += pawnB[ff]; else blocked += pawnR[ff];
    }
    if (blocked == 0) f[7] += 1;
  }
  for (int k = 0; k < 8; k++) s += WF[k] * f[k];
#endif
  return (int)lroundf(s);
}

// 閸欒泛鐡欑拠鍕強閸忋儱褰涢敍姝嶴E_GEO 閺冩儼铔?45 缂佹潙鍤戞担鏇熺埐閿涘牅绗?JS 瀵洘鎼搁崥灞肩婵傛膩閸ㄥ绱氶敍灞芥儊閸掓瑨铔?1260 楠炴娊娼扮痪鎸庘偓褋鈧?
// MIX_W > 0 閺冭埖濡搁獮鎶芥桨濡€崇€烽幐澶嬬槷娓氬璐╅崗銉⑩偓鏂衡偓鏂垮殤娴ｆ洘鐖查幎濠傚А閸斿灝甯囩紓鈺佸煂 ~0.53 閸婂稄绱欓崶鐐茬秺 tree閳?.53璺痯lane+96閿涘绱?
// 楠炴娊娼板Ο鈥崇€风悰銉ф畱濮濓絾妲搁妴灞藉З閹浇瀵栭崶娣偓宥忕礉閸戠姳缍嶉弽鎴Ｋ夐惃鍕Ц閵嗗瞼绮ㄩ弸鍕灲閺傤厹鈧稄绱濇稉銈堚偓鍛暙瀹?sd 149cp 鐠囧瓨妲戞穱鈩冧紖娴滄帟藟閵?
#endif
#ifdef V6_BENCH_COUNT
// Diagnostic counters (never shipped): how often each hot primitive runs per node.
#endif
static int evalPosUncached(int side) {
#ifdef V6_BENCH_COUNT
  ++cEval;
#endif
#if defined(CATCHESS_V2)
#ifdef V3_LAZY_ACC
  return v2engine::score(v3lazy::current(), side);
#else
  return v2engine::score(flashAcc, side);
#endif
#elif defined(USE_MLP) && defined(USE_MLP_BLEND)
  /* 濞ｅ嘲鎮庨敍姝丩P 娴犲嘲鈧厧銇旂拹鐔荤煑缁儳瀹抽敍灞炬＋閵嗗苯鍤戞担鏇熺埐 + 楠炴娊娼伴妴宥堢鐠愶絿菙鐎规碍鈧佲偓?
     娑撱倛鈧懎鏄傛惔锕€鍑＄紒蹇擃嚠姒绘劧绱橫LP鑴?.75 閳?閺冄嗙€洪崥鍫礆閿涘瞼娲块幒銉﹀瘻濮ｆ柧绶ラ獮鍐叉綆閸楀啿褰查妴?*/
  const int pf = evalPosPlane(side);
  const int g = geo::evalBoard(B, side);
  const int oldf = (65 * g + 35 * pf) / 100;
  float f[45];
  geo::feats45(B, side, f);
  float in[46];
  for (int i = 0; i < 45; i++) in[i] = f[i];
  in[45] = pf * (1.f / 200.f);
  const float m = mlpval::score(in) * MLP_SCALE;
  return (int)std::lroundf((MLP_W * m + (100 - MLP_W) * oldf) / 100.f);
#elif defined(USE_MLP)
  /* v2 娴犲嘲鈧厧銇旈敍?5 缂佹潙鍤戞担鏇犲瀵?+ 楠炴娊娼伴崚?200 閳?MLP(192,96) 閳?cp閵?
     閾诲秴鎮庢稉宥呭晙闂堢姵澧滅拫鍐╃槷娓氬绱扮純鎴犵捕閼奉亜绻侀崷?20 娑撳洤鐪棃顫瑐鐎涳箑鍤禍鍡愨偓灞藉殤娴ｆ洜顓哥紒鎾寸€妴浣搁挬闂堛垻顓哥亸鍝勫閵嗗秲鈧?*/
  const int pf = evalPosPlane(side);
  float f[45];
  geo::feats45(B, side, f);
  float in[46];
  for (int i = 0; i < 45; i++) in[i] = f[i];
  in[45] = pf * (1.f / 200.f);
  return (int)std::lroundf(mlpval::score(in) * MLP_SCALE);
#elif defined(USE_GEO) && (MIX_W > 0)
  const int g = geo::evalBoard(B, side);
  const int p = evalPosPlane(side);
#ifdef GEO_CAL
  /* 閸忓牊濡搁弽鎴炵墡閸戝棗鍩岄獮鎶芥桨閻ㄥ嫬鏄傛惔锔跨瑢闂嗗墎鍋ｉ敍姘礀瑜版帒绶?tree 閳?0.530璺痯lane + 95.6閿?
     閺?plane 閳?(tree 閳?95.6)/0.530閵嗗倷绗夐弽鈥冲櫙閻ㄥ嫯鐦介敍灞剧埐閻?+96 閸嬪繒鐤嗘导姘楠炶埖璐╂潻娑欐降閿?
     鐎靛湱袨瀵偓鐏炩偓鐏忓彉绱扮悮顐︾彯娴?+60cp閿涘牆鐤勫ù瀣磻鐏炩偓 eval=71閿涘鈧?*/
  const int gc = (int)std::lround((g - 95.6f) * 1.887f);
  return (MIX_W * gc + (100 - MIX_W) * p) / 100;
#else
  return (MIX_W * g + (100 - MIX_W) * p) / 100;
#endif
#elif defined(USE_GEO)
  return geo::evalBoard(B, side);
#else
  return evalPosPlane(side);
#endif
}

#ifdef V8_EVAL_CACHE
static int evalPos(int side) {
  struct EvalEntry { uint64_t key = 0; int16_t value = 0; uint16_t pad = 0; };
  static EvalEntry cache[1 << 20];
#if defined(CATCHESS_V2) && defined(V3_LAZY_ACC)
  // Cached hits still have to materialize the current lazy frame so descendants
  // extend the right incremental accumulator state.
  (void)v3lazy::current();
#endif
  // KEY already includes ZSIDE; use an unrelated salt only as a safety tag for side.
  const uint64_t k = KEY ^ (side > 0 ? 0ULL : 0x517cc1b727220a95ULL);
  EvalEntry& e = cache[(k * 0x9e3779b97f4a7c15ULL) >> 44];
  if (e.key == k) return e.value;
  const int v = evalPosUncached(side);
  e.key = k; e.value = int16_t(v); e.pad = 0;
  return v;
}
#else
static int evalPos(int side) { return evalPosUncached(side); }
#endif

#ifdef USE_GEO_ORDER
/* 閸戠姳缍嶉崗鍫ョ崣閿涘牆褰ч悽銊ょ艾閹烘帒绨敍灞肩瑝閸欏倷绗岀拠鍕強閿涘绱版稉鈧銉︻棎閹跺﹤鐡欓拃钘夊煂閵嗗本鏅亸鍡欐畱 line 缁屾椽妫挎潪瀵稿殠閵嗗秳绗傛禍鍡楁偋閿?
   line 缁屾椽妫块崷?engine3d.js 闁插瞼娈戠€规矮绠熼弰顖樷偓灞芥倱鐞?閸氬苯鍨稉鏃堜紕閹?閳?6閵嗗稄绱遍幒鎺戠碍娑撳秹娓剁憰渚€鍋呮稊鍫濐啍閿?
   閸欘亙绻氶悾娆撲紕閹?0閿涘牐婧?閸?鐏忓棛娲块柅姘剧礆娑撳酣浼勯幐?1閿涘牏鍋栭弸璁圭礆娑撱倗顫掗惇鐔封枆閼充降鈧窘(9)閿涘奔绗夋潻?RBF 閺嶆垯鈧?
   鏉╂柨娲?0=閺冪媴绱?=闂呮柧绔寸€涙劖鍨氶悙顔界仸閿?=閻╂挳鈧哎鈧?*/
static inline int geoLinePress(int f, int t, int side, int ek) {
  if (ek < 0) return 0;
  int p = B[f];
  if (!p) return 0;
  int pt = p > 0 ? p : -p;
  if (pt != ROOK && pt != CANNON && pt != PAWN) return 0;
  int tx = t % 9, ty = t / 9, kx = ek % 9, ky = ek / 9;
  if (tx != kx && ty != ky) return 0;
  /* 娑撳秷鐦挧鑸偓浣风瑝閸愭瑦顥愰惄姗堢窗鐠ч鍋ｉ弽鐓庢躬閹殿偅寮块弮鎯扮儲鏉╁洤宓嗛崣顖ょ礄鐎涙劕鍑＄粋璇茬磻閿涘绱?
     鏉╂瑦鐗遍弮銏㈢搼娴犲嘲寮垫稉宥勭窗閻潙娼栫紓鏍槯閸ｃ劌顕?B 閻ㄥ嫬褰х拠璇蹭海鐠侀敮鈧柡鈧梹甯撴惔蹇旀Ц濮ｅ繗濡悙瑙勭槨閻偓濞夋洟鍏樼憰浣界殶閻ㄥ嫨鈧?*/
  int dx = (kx > tx) - (kx < tx), dy = (ky > ty) - (ky < ty);
  int x = tx + dx, y = ty + dy, blk = 0;
  while ((x != kx || y != ky) && blk <= 1) {
    const int s2 = y * 9 + x;
    if (s2 != f && B[s2]) blk++;
    x += dx; y += dy;
  }
  if (pt == CANNON) return blk == 1 ? 2 : 0;
  return blk == 0 ? 2 : 0;
}
#endif

// ---------------------------------------------------------------- 缂冾喗宕茬悰?
struct TTEntry {
  uint64_t key;
  int16_t score;
#ifdef PRO2_SEARCH
  int16_t eval;
#endif
  uint8_t depth;
  uint8_t flag;  // 0 exact, 1 lower, 2 upper
  uint16_t mv;
};
/* Flash閿涙氨鐤嗛幑銏ｃ€冪紓鈺佸煂 2^18 鑴?16B = 4MB閵?
   閺嶅洤鍣悧?2^22 閺?64MB 闂堟瑦鈧?BSS閿涘矁绔熺紓妯款啎婢跺浄绱欑捄顖滄暠閸?瀵偓閸欐垶婢?閹靛婧€閿涘鎮嗘稉宥勭瑓閵?*/
#if defined(CATCHESS_V2)
#ifndef FLASH2_TT_BITS
#if defined(CATCHESS_PRO2) || defined(CATCHESS_MAX21)
#define FLASH2_TT_BITS 22
#else
#define FLASH2_TT_BITS 20
#endif
#endif
static const int TT_BITS = FLASH2_TT_BITS;
#elif defined(FLASH)
static const int TT_BITS = 18;
#else
static const int TT_BITS = 22;
#endif
static const int TT_SIZE = 1 << TT_BITS;
#ifdef V5_SHARED_SEARCH
#include "v5_shared_table.h"
#else
static TTEntry TT[TT_SIZE];
static inline void ttClear() { memset(TT, 0, sizeof(TT)); }
static inline TTEntry *ttProbe(uint64_t k) {
  unsigned index = unsigned(k * 0x9e3779b97f4a7c15ULL >> (64 - TT_BITS));
#ifdef PRO2_SEARCH
  index &= ~3u;
#endif
  return &TT[index];
}
#endif

// ---------------------------------------------------------------- 閹兼粎鍌?
static CATCHESS_WORKER_STATE chrono::steady_clock::time_point DEADLINE;
static CATCHESS_WORKER_STATE bool STOP = false;
static CATCHESS_WORKER_STATE bool CLOCK_EVERY_NODE = false;
static CATCHESS_WORKER_STATE uint64_t NODES = 0;
static CATCHESS_WORKER_STATE long long NODE_LIMIT = 0;   // >0 閺冭埖瀵滈懞鍌滃仯閺佹澘浠犲顫礉閻劋绨粵澶岀暬閸旀稑鐔€閸?
static CATCHESS_WORKER_STATE int killers[2][MAXPLY];
static CATCHESS_WORKER_STATE int historyTbl[90][90];
#ifdef CATCHESS_V2
static CATCHESS_WORKER_STATE int butterfly[2][90][90];
static inline int& quietHistory(int side, int mv) {
  return butterfly[side == RED ? 0 : 1][mv / 100][mv % 100];
}
static inline void updateQuiet(int side, int mv, int bonus) {
  int& h = quietHistory(side, mv);
  h += bonus - h * std::abs(bonus) / 16384;
}
#endif
/* 閸欏秴鍩楅惈鈧▔鏇窗鐠佹澘缍嶉妴灞筋嚠閹靛鍨扮挧?mv閿涘本鍨滄禒顒佹付娴ｅ啿绨查幍瀣Ц X閵嗗秲鈧倹鐦?killer 閺囨潙鍙挎担鎿勭礉
   娑撴柧绗夋笟婵婄濞ｅ崬瀹抽垾鏂衡偓鏂捐厬鐏炩偓鏉烆剙鍙嗛崶鍝勭暰缂佹挻鐎惃鍕暙鐏炩偓閺冭泛鎸ㄩ崗鑸垫箒閺佸牄鈧?
   缁便垹绱╅弰顖滄絻濞夋洜绱惍?from*100+to閿涘牊娓舵径?89*100+89=8989閿涘绱濇稉宥堝厴閻?90*90=8100閵?*/
static CATCHESS_WORKER_STATE int counterTbl[9000];
static CATCHESS_WORKER_STATE int plyMove[MAXPLY];   // 閺堫剙鐪扮€圭偤妾挧鎵畱閻偓濞夋洩绱濇笟娑楃瑓娑撯偓鐏炲倹鐓￠崣宥呭煑鐞?

/* 閸欏本鏌熼棃鐐茬殺鐎涙劕濮忛幀璇叉嫲閿涙氨鈹栭惈鈧憗浣稿閸︺劋缍嗙€涙劕濮忓▓瀣湰闁插奔绗夐幋鎰彌閿涘牊顨熼弽鍏兼閿涘绱濊箛鍛淬€忛幐澶婄摍閸旀稑鍙ч幒澶堚偓?*/
static inline int matNonKing() {
#ifdef CATCHESS_V2
#ifdef V3_LAZY_ACC
  return v3lazy::current().geo[0][29];
#else
  return flashAcc.geo[0][29];
#endif
#else
  int s = 0;
  for (int i = 0; i < 90; i++) {
    int p = B[i];
    if (p) { int a = p > 0 ? p : -p; if (a != KING) s += PV[a]; }
  }
  return s;
#endif
}

static inline bool timeUp() {
  if (STOP) return true;
  if (g_stopSearch.load(std::memory_order_relaxed)) { STOP = true; return true; }
  /* 缁涘濡悙鐟板經瀵板嫸绱伴懞鍌滃仯閺侀绗岀拠鍕強鐎圭偟骞囩€瑰苯鍙忕涵顔肩暰閿涘苯浠?A/B 閺冩湹绗夌敮锔芥闂勬劖濮堥崝?*/
  if (NODE_LIMIT > 0 && (long long)NODES >= NODE_LIMIT) { STOP = true; return true; }
#ifdef CLOCK_THROTTLE
  /* 濮?512 閼哄倻鍋ｉ幍宥堫嚢娑撯偓濞嗏剝妞傞柦鐕傜窗2.5纰宻/閼哄倻鍋ｉ惃鍕槑娴奸绗?20ns 閸欘亝妲搁梿璺恒仈閿?
     娴ｅ棗婀?0.5纰宻/閼哄倻鍋ｉ惃鍕ガ鐏炲倽濡悙閫涚瑐閼宠棄宕伴崚?4%閵?
     濞夈劍鍓伴敍姘舵姜 512 閸婂秵鏆熼惃鍕Ν閻愮懓绻€妞よ崵娲块幒銉ㄧ箲閸ョ儑绱濋崥锕€鍨导姘虫儰閸掗绗呴棃銏㈡畱濮ｅ繗濡悙纭咁嚢闁界喕鐭惧鍕剁礉
     閼哄倹绁﹁ぐ銏犳倱閾忔俺顔曢妴?*/
  if (CLOCK_EVERY_NODE || (NODES & 511) == 0) {
    if (chrono::steady_clock::now() > DEADLINE) { STOP = true; return true; }
    return false;
  }
#else
  /* 濮ｅ繗濡悙褰掑厴鐠囩粯妞傞柦鐕傜窗clock_gettime 缁?20ns閿涘瞼娴夌€?2.5纰宻 閻ㄥ嫬褰剧€涙劘鐦庢导鏉垮涧閺?~1% 瀵偓闁库偓閿?
     娴ｅ棜鍏樻穱婵婄槈閵嗗本婀￠張娑氱崶閸欙綀绻涚紒顓熸杹鐎瑰鈧秷绻栫猾璁崇瑝濞戙劏濡悙瑙勬殶閻ㄥ嫯鐭惧鍕瘍娑撯偓鐎规岸鈧偓瀵版鍤弶銉ｂ偓?*/
  if (chrono::steady_clock::now() > DEADLINE) STOP = true;
#endif
  return STOP;
}

// ---------------------------------------------------------------- V8 anti-perpetual-check/chase
// Conservative Chinese-chess repetition guard. A cycle is a violation only when one side's
// every move in the cycle gives check, or (when neither side only checks) one side's every
// move threatens a profitable capture of a non-king, non-pawn piece. Pawn chases and
// mutual cycles stay draws.
// Exact pseudo-attack geometry shared by chase detection AND defense checks (mirrors
// catchess-go/scripts/xq_rules.py::attacks_square; coordinates y=0 black home, y=9 red home).
static bool antiRepAttacksOn(const int8_t* bd, int from, int to) {
  if (from == to || from < 0 || from >= 90 || to < 0 || to >= 90) return false;
  const int piece = bd[from];
  const int p = std::abs(int(piece));
  if (!p) return false;
  const int side = piece > 0 ? RED : BLACK;
  const int x1 = fx(from), y1 = fy(from), x2 = fx(to), y2 = fy(to);
  const int dx = x2 - x1, dy = y2 - y1;
  auto clearLine = [&](int sx, int sy) {
    int x = x1 + sx, y = y1 + sy;
    while (x != x2 || y != y2) {
      if (!onBoard(x, y) || bd[sqOf(x, y)] != 0) return false;
      x += sx; y += sy;
    }
    return true;
  };
  if (p == ROOK) {
    if (dx && dy) return false;
    return clearLine(dx ? (dx > 0 ? 1 : -1) : 0, dy ? (dy > 0 ? 1 : -1) : 0);
  }
  if (p == CANNON) {
    if (dx && dy) return false;
    int sx = dx ? (dx > 0 ? 1 : -1) : 0, sy = dy ? (dy > 0 ? 1 : -1) : 0;
    int x = x1 + sx, y = y1 + sy, screens = 0;
    while (x != x2 || y != y2) {
      if (!onBoard(x, y)) return false;
      if (bd[sqOf(x, y)]) ++screens;
      x += sx; y += sy;
    }
    return screens == 1;
  }
  if (p == HORSE) {
    if (!((std::abs(dx) == 2 && std::abs(dy) == 1) || (std::abs(dx) == 1 && std::abs(dy) == 2)))
      return false;
    const int lx = x1 + (std::abs(dx) == 2 ? (dx > 0 ? 1 : -1) : 0);
    const int ly = y1 + (std::abs(dy) == 2 ? (dy > 0 ? 1 : -1) : 0);
    return onBoard(lx, ly) && bd[sqOf(lx, ly)] == 0;
  }
  if (p == ADVISOR) return std::abs(dx) == 1 && std::abs(dy) == 1 && inPalace(x2, y2, side);
  if (p == ELEPHANT) {
    if (std::abs(dx) != 2 || std::abs(dy) != 2 || !onBoard(x2, y2)) return false;
    if (side == RED ? (y2 < 5) : (y2 > 4)) return false;  // elephant may not cross river
    return bd[sqOf(x1 + dx / 2, y1 + dy / 2)] == 0;
  }
  if (p == KING) return std::abs(dx) + std::abs(dy) == 1 && inPalace(x2, y2, side);
  if (p == PAWN) {
    // Forward only (never backward); sideways only after this pawn crossed the river.
    if (dx == 0 && dy == (side == RED ? -1 : 1)) return true;
    return crossedRiver(y1, side) && std::abs(dx) == 1 && dy == 0;
  }
  return false;
}

static bool antiRepAttacks(int from, int to) { return antiRepAttacksOn(B, from, to); }

static bool antiRepChaseOn(const int8_t* bd, int to, int mover) {
  const int p = bd[to];
  if (!p) return false;
  for (int e = 0; e < 90; ++e) {
    const int q = bd[e];
    if (!q || ((q > 0 ? 1 : -1) == mover)) continue;
    const int ty = std::abs(int(q));
    if (ty == KING || ty == PAWN) continue;
    if (!antiRepAttacksOn(bd, to, e)) continue;
    bool defended = false;
    for (int d = 0; d < 90; ++d) {
      if (d == e) continue;
      const int dq = bd[d];
      if (!dq || (dq > 0 ? 1 : -1) != -mover) continue;
      if (antiRepAttacksOn(bd, d, e)) { defended = true; break; }
    }
    if (!defended || PV[std::abs(int(p))] <= PV[ty]) return true;
  }
  return false;
}
static bool antiRepChase(int from, int to, int mover) { return antiRepChaseOn(B, to, mover); }

static uint8_t antiRepMoveFlag(int from, int to, int mover) {
  if (inCheck(-mover)) return 1;
  return antiRepChase(from, to, mover) ? 2 : 0;
}

static int antiRepViolator(int startPly, uint8_t candFlag, int candSide) {
  bool has[2] = {false, false}, hasCheck[2] = {false, false};
  bool allCheck[2] = {true, true}, allChase[2] = {true, true};
  auto add = [&](int side, uint8_t fl) {
    const int k = side == 1 ? 0 : 1;
    has[k] = true;
    if (fl & 1) hasCheck[k] = true; else allCheck[k] = false;
    if (!(fl & 2)) allChase[k] = false;
  };
  for (int k = startPly; k < gameHistLen; ++k) add(gameSideHist[k], gameFlagHist[k]);
  add(candSide, candFlag);
  const bool check0 = has[0] && hasCheck[0] && allCheck[0];
  const bool check1 = has[1] && hasCheck[1] && allCheck[1];
  if (check0 != check1) return check0 ? 1 : -1;
  const bool chase0 = has[0] && allChase[0];
  const bool chase1 = has[1] && allChase[1];
  if (chase0 != chase1) return chase0 ? 1 : -1;
  return 0;
}

static int antiRepFilterRoot(int* moves, int n) {
  if (n <= 1 || gameHistLen < 4) return n;
  bool forbidden[128] = {};
  int removed = 0;
  for (int i = 0; i < n; ++i) {
    const int m = moves[i], f = m / 100, t = m % 100;
    const int mover = us;
    Undo u; makeMove(m, u);
    const uint64_t nk = KEY;
    const uint8_t fl = antiRepMoveFlag(f, t, mover);
    int last = -1;
    for (int j = gameHistLen; j >= 0; --j) {
      if (gameKeyHist[j] == nk) { last = j; break; }
    }
    // Conservative guard: do not even create the FIRST repetition of a cycle in
    // which we are the sole side checking/chasing on every move. Waiting for the
    // third occurrence lets the opponent complete the cycle and the checking side
    // is still the one penalised by Xiangqi long-check/long-chase rules.
    if (last >= 0 && antiRepViolator(last, fl, mover) == mover) {
      forbidden[i] = true;
      ++removed;
    }
    unmakeMove(m, u);
  }
  if (!removed || removed == n) return n;
  int w = 0;
  for (int i = 0; i < n; ++i) if (!forbidden[i]) moves[w++] = moves[i];
  return w;
}

static bool repeated() {
  const int available = histLen - repStart;
  const int maxBack = min(available, HIST_SIZE - 2);
  for (int back = 2; back <= maxBack; back += 2) {
    if (keyHist[(histLen - back) & HIST_MASK] == KEY) return true;
  }
  return false;
}

#ifdef V31_CYCLE_RULE_SCORE
// Exact in-tree cycle perpetrator check using the SAME flag rules as antiRepViolator
// and the external referee. Reconstructs boards backwards along the active repetition
// segment so every move's check/chase flag is evaluated on its true post-move board.
static bool pureInCheckOn(const int8_t* bd, int side) {
  int ksq = -1, osq = -1;
  for (int s = 0; s < 90; ++s) {
    if (bd[s] == (side == RED ? KING : -KING)) ksq = s;
    else if (bd[s] == (side == RED ? -KING : KING)) osq = s;
  }
  if (ksq < 0) return true;
  if (osq >= 0 && fx(osq) == fx(ksq)) {
    int a = min(fy(osq), fy(ksq)), b = max(fy(osq), fy(ksq));
    bool clear = true;
    for (int y = a + 1; y < b; ++y) if (bd[sqOf(fx(ksq), y)]) { clear = false; break; }
    if (clear) return true;
  }
  for (int s = 0; s < 90; ++s) {
    const int q = bd[s];
    if (!q || (q > 0 ? 1 : -1) != -side) continue;
    if (antiRepAttacksOn(bd, s, ksq)) return true;
  }
  return false;
}

static uint8_t pureMoveFlagOnBoard(const int8_t* bdAfter, int to, int mover) {
  if (pureInCheckOn(bdAfter, -mover)) return 1;
  return antiRepChaseOn(bdAfter, to, mover) ? 2 : 0;
}

// Returns violator side (RED=+1 / BLACK=-1) or 0 for ordinary draw repetition / none.
static int cycleRuleViolatorFromHistory() {
  const int maxBack = min(histLen - repStart, HIST_SIZE - 2);
  int distance = 0;
  for (int back = 2; back <= maxBack; back += 2) {
    if (keyHist[(histLen - back) & HIST_MASK] == KEY) { distance = back; break; }
  }
  if (distance <= 0 || distance > 120) return 0;
  int8_t pos[90];
  memcpy(pos, B, sizeof pos);
  int fls[128], mvs[128], n = 0;
  int mover = other(us);  // side that made the move arriving at current position
  for (int step = 0; step < distance; ++step) {
    const int idx = (histLen - step) & HIST_MASK;
    const int mv = moveCodeHist[idx];
    if (mv <= 0) return 0;
    fls[n] = pureMoveFlagOnBoard(pos, mv % 100, mover);
    mvs[n++] = mover;
    const int f = mv / 100, t = mv % 100;
    pos[f] = pos[t];
    pos[t] = capHist[idx];
    mover = other(mover);
  }
  bool has[2] = {false, false}, allCheck[2] = {true, true}, allChase[2] = {true, true};
  for (int i = 0; i < n; ++i) {
    const int k = mvs[i] == RED ? 0 : 1;
    has[k] = true;
    if (!(fls[i] & 1)) allCheck[k] = false;
    if (!(fls[i] & 2)) allChase[k] = false;
  }
  const bool c0 = has[0] && allCheck[0], c1 = has[1] && allCheck[1];
  if (c0 != c1) return c0 ? RED : BLACK;
  const bool h0 = has[0] && allChase[0], h1 = has[1] && allChase[1];
  if (h0 != h1) return h0 ? RED : BLACK;
  return 0;
}
#endif

#ifdef PRO2_SEARCH
#if defined(V3_IMPROVED_SEARCH)
#if defined(CATCHESS_V4PRO) || defined(CATCHESS_V52)
#include "v5_parallel_search.h"
#else
#include "v3_next_search.h"
#endif
#elif defined(CATCHESS_V3PRO) && !defined(V3_BASE_SEARCH)
#include "v3_search.h"
#else
#include "pro2_search.h"
#endif
#else
static int qsearch(int alpha, int beta, int ply) {
  NODES++;
  if (timeUp()) return 0;
  int lm[128];
#ifdef CATCHESS_V2
  const LegalProbe probe(us);
  const int nl = genPseudo(us, lm);
  int first = 0;
  while (first < nl && !probe.legal(lm[first])) ++first;
  if (first == nl) return -MATE + ply;
#else
  const int nl = genLegal(us, lm);
  constexpr int first = 0;
  // 娑擃厼娴楃挒鈩冾棎閸ョ増鐦烽崥灞剧壉閸掋倛绀嬮敍灞肩瑝閼宠棄鍘?stand-pat 閹搭亝鏌囬妴?
  if (!nl) return -MATE + ply;
#endif
  if (repeated()) return 0;
  if (ply >= MAXPLY) return evalPos(us);

#ifdef CATCHESS_V2
  if (probe.checked) {
#else
  if (inCheck(us)) {
#endif
    int n = nl;
    int best = -MATE;
    for (int i = first; i < n; i++) {
#ifdef CATCHESS_V2
      if (i != first && !probe.legal(lm[i])) continue;
#endif
      Undo u; makeMove(lm[i], u);
      int v = -qsearch(-beta, -alpha, ply + 1);
      unmakeMove(lm[i], u);
      if (STOP) return 0;
      if (v > best) best = v;
      if (v > alpha) alpha = v;
      if (alpha >= beta) return alpha;
    }
    return best;
  }

  int stand = evalPos(us);
  if (stand >= beta) return stand;
  if (stand > alpha) alpha = stand;

  int caps[128], n = 0;
#if defined(CATCHESS_V2)
  static const int DELTA_MARGIN = 230;
#elif defined(FLASH)
  static const int DELTA_MARGIN = 120;   // Flash閿涙矮缍戦柌蹇撳晙閺€?20cp閿涘苯顦块崥鍐╁竴娑撯偓閹电鎷锋稉宥勭瑐閻ㄥ嫬鎮嗙€?
#elif defined(QS_DELTA_SMALL)
  static const int DELTA_MARGIN = 140;
#elif defined(SEARCH_CONSERVATIVE)
  static const int DELTA_MARGIN = 200;
#elif defined(USE_MLP)
  static const int DELTA_MARGIN = 300;   // 閺傛媽鐦庢导鏉挎槀鎼达妇瀹?1.5 閸婂稄绱濇担娆撳櫤閸氬本鐦弨鎯с亣
#else
  static const int DELTA_MARGIN = 200;
#endif
  for (int i = first; i < nl; i++) {
    int t = lm[i] % 100;
    if (!B[t]) continue;
    /* delta 鐟佷礁澹€閿涙艾宓嗘担璺ㄦ閸氬啳绻栨稉顏勭摍娑旂喕鎷锋稉宥勭瑐 alpha閿涘矁绻栭弶锛勫殠娑撳秴褰查懗钘夊閸濆秶绮ㄩ弸?*/
    if (stand + PV[abs(B[t])] + DELTA_MARGIN <= alpha) continue;
    caps[n++] = lm[i];
  }
  // MVV-LVA閿涙艾鍘涢悽銊ｂ偓宀冾潶閸氬啫鐡欐禒宄扳偓绗衡偓宥呭晙閻劊鈧矁铔嬬€涙劒鐜崐绗衡偓宥嗙槷鏉堝喛绱濇稉銈嗩劄闁棄绻€妞よ褰囬懛顏勬倱娑撯偓閻偓濞?
  int cs[128];
  for (int i = 0; i < n; i++)
    cs[i] = PV[abs(B[caps[i] % 100])] * 16 - PV[abs(B[caps[i] / 100])];
  std::pair<int, int> cpo[128];
  for (int i = 0; i < n; i++) cpo[i] = {cs[i], caps[i]};
  std::sort(cpo, cpo + n, [](const std::pair<int, int> &a, const std::pair<int, int> &b) {
    return a.first != b.first ? a.first > b.first : a.second < b.second;
  });
  for (int i = 0; i < n; i++) caps[i] = cpo[i].second;
#if defined(CATCHESS_V2)
  static const int DELTA2 = 200;
#elif defined(FLASH)
  static const int DELTA2 = 90;
#elif defined(QS_DELTA_SMALL)
  static const int DELTA2 = 120;
#else
  static const int DELTA2 = 180;
#endif
  for (int i = 0; i < n; i++) {
    int victim = B[caps[i] % 100];
    if (stand + PV[abs(victim)] + DELTA2 < alpha) continue;
#ifdef CATCHESS_V2
    if (caps[i] != lm[first] && !probe.legal(caps[i])) continue;
#endif
    Undo u; makeMove(caps[i], u);
    int v = -qsearch(-beta, -alpha, ply + 1);
    unmakeMove(caps[i], u);
    if (STOP) return 0;
    if (v >= beta) return v;
    if (v > alpha) alpha = v;
  }
#ifdef QS_CHECK
  /* 鐠炩剝顥愰惃鍕絻濞夋洖銇囬柌蹇曟暠閵嗗矂娼ら惈鈧?+ 鐏忓棗鍟楅妴宥嗙€幋鎰剁礉閸欘亝鎮抽崥鍐ㄧ摍娴兼碍鏆ｉ弶鈩冨灛閺堫垳鍤庡蹇斿竴閵?
     閸欘亜婀幒銉ㄧ箮 alpha 閺冩儼藟閿涘矂浼╅崗宥嗘￥鐠嬫捁鍟懗鈧敍娑㈡婢剁繝琚辩仦鍌樷偓?*/
  if (ply < QS_CHECK_PLY && n < 96 && stand + 220 >= alpha) {
    for (int i = 0; i < nl && n < 110; i++) {
      int mv = lm[i];
      if (B[mv % 100]) continue;                 // 閸氬啫鐡欏鑼病閸︺劋绗傞棃銏℃偝鏉?
      Undo u; makeMove(mv, u);
      bool gaveCheck = inCheck(us);              // us 瀹歌尙鐐曢崚鏉款嚠閺?
      bool legal = !inCheck(other(us));
      if (gaveCheck && legal) {
        int v = -qsearch(-beta, -alpha, ply + 1);
        unmakeMove(mv, u);
        if (STOP) return 0;
        if (v >= beta) return v;
        if (v > alpha) alpha = v;
        continue;
      }
      unmakeMove(mv, u);
    }
  }
#endif
  return alpha;
}

static int negamax(int depth, int alpha, int beta, int ply, bool allowNull) {
  NODES++;
  if (timeUp()) return 0;
  if (ply >= MAXPLY) return qsearch(alpha, beta, ply);
  /* 闁插秴顦茬仦鈧棃銏犲灲閸滃矉绱辩粚铏规絻閹兼粎鍌ㄧ€涙劖鐖叉稉宥呯安閹跺﹦鈹栭惈鈧稊瀣閻ㄥ嫬宸婚崣鍙夎穿閸忋儱鍨介弬顓溾偓?*/
  if (repeated()) return 0;

  bool chk = inCheck(us);
  if (depth <= 0) return qsearch(alpha, beta, ply);
#ifdef CATCHESS_V2
  const bool pvNode = beta - alpha > 1;
  const bool canPrune = !chk && !pvNode && std::abs(beta) < MATE - MAXPLY;
#endif

  /* 缂冾喗宕茬悰銊ュ讲閼宠姤濮?alpha / 閸樺缍?beta閿涙稒娼惄?flag 韫囧懘銆忛幐澶堚偓宀冪箻閸忋儲婀伴懞鍌滃仯閺冨墎娈戦崢鐔奉潗缁愭褰涢妴?
     閸掋倕鐣鹃敍灞芥儊閸?fail-low 娴兼俺顫︾拠顖濐唶閹?exact閵?*/
  const int alphaOrig = alpha, betaOrig = beta;

  uint64_t k = KEY;
  TTEntry *e = ttProbe(k);
  int ttMove = 0;
  if (e->key == k) {
    ttMove = e->mv;
    if (e->depth >= depth && abs(e->score) < MATE - 100) {
      if (e->flag == 0) return e->score;
      if (e->flag == 1 && e->score > alpha) alpha = e->score;
      if (e->flag == 2 && e->score < beta) beta = e->score;
      if (alpha >= beta) return e->score;
    }
  }

  int lm[128];
  int n = genLegal(us, lm);
  if (!n) return -MATE + ply;

  int se = 32000;
  auto staticEval = [&]() {
    if (se == 32000) se = evalPos(us);
    return se;
  };

  // 閸擃亝鐏婇梼鍫濃偓鐓庣箑妞ゆ槒绐＄拠鍕強鐏忓搫瀹崇挧甯窗v2 娴犲嘲鈧厧銇旀潏鎾冲毉閹恒儴绻庨惇鐔风杽 cp閿涘瞼瀹虫稉鐑樻＋閾诲秴鎮庨崚鍡欐畱 1.5 閸婂稄绱?
  // 闂冨牆鈧棿绗夐弨鎯с亣鐏忓彉绱扮拋?razoring/futility 閸戠姳绠稉宥埿曢崣鎴礉閼哄倻鍋ｉ弫鎵倳閸婂秲鈧?
  /* 闂冨牆鈧吋銆傛担宥勭瑢鐠囧嫪鍙婄亸鍝勫鐟欙綀鈧讣绱癝EARCH_CONSERVATIVE 閺勬儳绱￠幐鍥х暰娣囨繂鐣у锝忕礉
     娓氬じ绨崷銊ユ倱娑撯偓娴犳垝鐜崐鐓庛仈娑撳﹤浠涢妴灞藉閺嬫繂宸辨惔锔衡偓宥囨畱 A/B 鐎圭偤鐛欓妴?*/
#if defined(CATCHESS_V2)
  static const int RAZOR_K = 85, NULL_CAP = 1800;
#elif defined(FLASH)
  /* Flash 濡楋綇绱版稉宥嗙湴濡澹撻敍灞藉涧濮瑰倶鈧瞼婀呭妤勭箖閸?+ 閻胶鐣婚崝娑栤偓宥冣偓鍌炴閸婂吋鏂佸妤€绶㈤弶鎾呯礉
     濞村懎鐪扮亸杈ㄥΩ閺勫孩妯夋稉宥嗗灇缁斿娈戠痪璺ㄧ埆閹哄鈧?*/
  static const int RAZOR_K = 45, FUTIL_K = 50, NULL_CAP = 900;
#elif defined(SEARCH_CONSERVATIVE)
  static const int RAZOR_K = 70, FUTIL_K = 80, NULL_CAP = 1200;
#elif defined(USE_MLP) && !defined(MLP_SMALL_SCALE)
  static const int RAZOR_K = 105, FUTIL_K = 120, NULL_CAP = 1800;
#else
  static const int RAZOR_K = 70, FUTIL_K = 80, NULL_CAP = 1200;
#endif
  // 閸欏秴鎮滈弮鐘虫櫏閻偓鐟佷礁澹€閿涙岸娼ら幀浣稿瀻瀹歌尪绻欑搾?beta閿涘瞼娲块幒銉ㄧ箲閸?
#ifdef CATCHESS_V2
  if (canPrune && depth <= 4 && ply > 0) {
#else
  if (!chk && depth <= 3 && ply > 0) {
#endif
    int ev = staticEval();
    if (ev - RAZOR_K * depth >= beta) return ev;
  }
  // 閺冪姵鏅ラ惈鈧憗浣稿閿涙碍绻佹惔锔界ガ娑撴棃娼ら幀浣稿瀻鏉╂粈缍嗘禍?alpha
#ifndef CATCHESS_V2
  if (!chk && depth <= 2 && ply > 0) {
    int ev = staticEval();
    if (ev + FUTIL_K * depth <= alpha) return ev;
  }
#endif

  // 缁岃櫣娼冪憗浣稿
  /* 鐎涙劕濮忛梻銊﹀付閻?O(90) 閹殿偅寮块崣顏勬躬缁岃櫣娼冪憗浣稿绾喖鐤勬导姘愁潶鐏忔繆鐦弮鑸靛閸嬫熬绱?
     閹?matNonKing() 娴犲孩娼禒璺哄閹割亜鍩岄弶鈥叉閸愬拑绱漜hk/濞村懎鐪?婢堆囨饯閹礁鍨庨懞鍌滃仯娑撳秴鍟€閻ц姤澹傛稉鈧柆宥嗩棎閻╂ǜ鈧?*/
#if defined(CATCHESS_V2)
  if (allowNull && canPrune && depth >= 3 && ply > 0 && beta <= staticEval() && std::abs(se) < NULL_CAP) {
    int R = depth >= 6 ? 3 : 2;
#elif defined(FLASH)
  /* Flash閿涙氨鈹栭惈鈧憗浣稿閹绘劕澧犻崚?depth 2閿涘瞼缂夐崙蹇涘櫤娑旂喐娲挎径?*/
  if (allowNull && !chk && depth >= 2 && ply > 0 && abs(staticEval()) < NULL_CAP) {
    int R = depth >= 5 ? 3 : 2;
#else
  if (allowNull && !chk && depth >= 3 && ply > 0 && abs(staticEval()) < NULL_CAP) {
    int R = depth >= 6 ? 3 : 2;
#endif
#ifdef NULL_MAT_GATE
    /* 濞堝鐪柌灞烩偓灞肩瑝鐠х増顥愰妴宥呯窔瀵扳偓濮ｆ棁铔嬪Λ瀣纯瀹割噯绱欏Δ姘壐閺冨搫寮芥笟瀣剁礆閿涘瞼鈹栭惈鈧憗浣稿娴兼氨绮伴崙鍝勪海娑撳﹦鏅敍?
       閻╁瓨甯撮幎濠冾劀绾喚娼冨▔鏇炲閹哄鈧倸鐡欓崝娑楃秵娴滃酣妲囬崐鍏兼楠炶尪鍓㈡稉宥囨暏閵?*/
    if (matNonKing() >= NULL_MIN_MAT) {
#endif
      Undo u; u.key = KEY; u.cap = 0;
      const int oldRepStart = repStart;
      repStart = histLen + 1;
      KEY ^= ZSIDE; us = other(us); NODES++;
      int v = -negamax(depth - 1 - R, -beta, -beta + 1, ply + 1, false);
      KEY = u.key; us = other(us);
      repStart = oldRepStart;
      if (STOP) return 0;
      if (v >= beta) return v;
#ifdef NULL_MAT_GATE
    }
#endif
  }

  // 閹烘帒绨?
  int score[128];
#ifdef USE_GEO_ORDER
  const int ek = kingSq(-us);   // 濮ｅ繗濡悙鐟板涧閹靛彞绔村▎鈩冩櫕鐏忓棴绱濋幒鎺戠碍闁插苯顦查悽?
#endif
  for (int i = 0; i < n; i++) {
    int mv = lm[i], f = mv / 100, t = mv % 100;
    int sc = 0;
    if (mv == ttMove) sc = 10000000;
    else if (B[t]) sc = 1000000 + PV[abs(B[t])] * 16 - PV[abs(B[f])];
    else if (mv == killers[0][ply]) sc = 50000;
    else if (mv == killers[1][ply]) sc = 30000;
#ifdef CM_ORDER
    else if (ply > 0 && mv == counterTbl[plyMove[ply - 1]]) sc = 24000;
#endif
#ifdef USE_GEO_ORDER
    else {
      /* 閸戠姳缍嶉崗鍫ョ崣閹绘帒婀?killer 娑斿鎮楅妴涔璱story 娑斿澧犻敍?
         闂堟瑧娼冮柌灞烩偓灞藉殤娴ｆ洑绗傞惄瀛樺复閸樺鍩岄弫灞界殺 line 鏉炴番鈧秶娈戦敍宀勨偓姘埗鐏忚鲸妲告稉瀣╃濮濄儳娈戝鍝勫煑閹靛鈧?*/
      const int gp = geoLinePress(f, t, us, ek);
      sc = historyTbl[f][t] + (gp == 2 ? 24000 : (gp == 1 ? 12000 : 0));
    }
#elif defined(CATCHESS_V2)
    else sc = quietHistory(us, mv);
#else
    else sc = historyTbl[f][t];
#endif
    score[i] = sc;
  }
  /* 閹烘帒绨敍姝埉?28 閻ㄥ嫬鍟嬪▔鈩冨床閹?std::sort閿涘瞼鍎归懞鍌滃仯娑撳﹦娓?20閳?0% 閹烘帒绨弮鍫曟？閿涙稓鐡戦崚鍡樻閹稿娼冨▔鏇犵椽閻?
     閸愬啿鍤崬顖欑妞ゅ搫绨敍灞肩箽鐠囦礁鎮撶仦鈧棃顫偓浣告倱鏉堟挸鍙嗘稉瀣偓鎰秴閸欘垰顦查悳鑸偓?*/
  std::pair<int, int> ord[128];
  for (int i = 0; i < n; i++) ord[i] = {score[i], lm[i]};
  std::sort(ord, ord + n, [](const std::pair<int, int> &a, const std::pair<int, int> &b) {
    return a.first != b.first ? a.first > b.first : a.second < b.second;
  });
  for (int i = 0; i < n; i++) lm[i] = ord[i].second;

  int best = -MATE, bestMove = 0, moveCount = 0;
#ifdef CATCHESS_V2
  int quietTried[128], quietCount = 0;
#endif
  for (int i = 0; i < n; i++) {
    int mv = lm[i];
    bool isCap = B[mv % 100] != 0;
#if defined(CATCHESS_V2)
    const int history = isCap ? 0 : quietHistory(us, mv);
#elif defined(FLASH)
    /* Flash閿涙岸娼ら惈鈧崣顏嗘殌閸撳秴鍤戦弨顖ょ礉濞ｅ崬顦╂稊鐔峰涧缂?10 閺€顖ょ幢閸氬海鐢婚惈鈧▔鏇炲殤娑斿簼绗夐崣顖濆厴閹存劒璐熼張鈧担?*/
    if (!isCap && depth <= 3 && moveCount >= (depth <= 1 ? 6 : 10)) { moveCount++; continue; }
#else
    if (!isCap && depth <= 2 && moveCount >= (depth <= 1 ? 8 : 14)) { moveCount++; continue; }
#endif
    plyMove[ply] = mv;
    Undo u; makeMove(mv, u);
    /* makeMove 娴兼碍濡?us 缂堣鍩岀€佃鏌熼敍灞惧娴犮儯鈧本鍨滄禒顒佹Ц閸氾箑鐨㈤崘娑栤偓? inCheck(us)閵?
       閸樺棗褰剁€圭偟骞囬崘娆愬灇 inCheck(other(us))閿涘苯顕崥鍫熺《閻偓濞夋洘浜芥稉鍝勪海閳ユ柡鈧柨鐨㈤崘娑樻娴奸晲绮犻張顏嗘晸閺佸牄鈧?*/
#ifdef CHKEXT
    bool gives = inCheck(us);
    int ext = gives ? 1 : 0;
    if (ext && (ply > 48 || depth > 14)) ext = 0;   // 闂勬劕鍩楀鏈靛嚑閹鍣洪敍宀勬Щ濮濄垺娼冨Λ瀣毐闁惧墽鍨庨弽?
#else
    bool gives = inCheck(other(us));
    int ext = gives ? 1 : 0;
#endif
#ifdef CATCHESS_V2
    // Skip only quiet late moves in narrow windows. Always look at evasions
    // and moves giving check, and never prune away a node's first legal move.
    if (canPrune && !isCap && !gives && depth <= 3 && best > -MATE + MAXPLY &&
        history < 1000 && quietCount >= 5 + depth * depth) {
      unmakeMove(mv, u);
      continue;
    }
#endif
    int v;
    if (moveCount == 0) {
      v = -negamax(depth - 1 + ext, -beta, -alpha, ply + 1, true);
    } else {
      int red = 0;
#if defined(CATCHESS_V2)
      if (depth >= 3 && moveCount >= (pvNode ? 4 : 2) && !isCap && !gives && !chk) {
        red = 1 + (moveCount >= 6) + (moveCount >= 14 && depth >= 5);
        red -= (history >= 3500 || mv == killers[0][ply]);
        red = std::clamp(red, 0, depth - 2);
      }
#elif defined(FLASH)
      /* Flash閿涙氨顑?2 閺€顖滄絻濞夋洖姘ㄥ鈧慨瀣級閿涘瞼缂夊妞剧瘍閺囧瀚?*/
      if (depth >= 2 && moveCount >= 2 && !isCap && !gives && !chk) {
        red = 1;
        if (moveCount >= 4) red++;
        if (moveCount >= 9 && depth >= 5) red++;
        if (red > depth - 1) red = depth - 1;
      }
#elif defined(LMR_LOG)
      /* 缂佸繐鍚€鐎佃鏆熺紓鈺佸櫤閿涙岸娼崥搴ｆ畱闂堟瑧娼冮幐?log(depth)璺痩og(idx) 缂傗晪绱濆В鏂挎祼鐎规艾褰撮梼鑸垫纯楠炶櫕绮?*/
      if (depth >= 3 && moveCount >= 3 && !isCap && !gives && !chk) {
        red = (int)(0.8 + std::log((double)depth) * std::log((double)moveCount) / 2.1);
        if (red > depth - 1) red = depth - 1;
        if (red < 0) red = 0;
      }
#else
      if (depth >= 3 && moveCount >= 3 && !isCap && !gives && !chk) {
        red = 1;
        if (moveCount >= 7) red++;
        if (moveCount >= 14 && depth >= 6) red++;
        if (red > depth - 1) red = depth - 1;
      }
#endif
      v = -negamax(depth - 1 - red + ext, -alpha - 1, -alpha, ply + 1, true);
      if (!STOP && v > alpha && red)
        v = -negamax(depth - 1 + ext, -alpha - 1, -alpha, ply + 1, true);
      // 闂嗗墎鐛ラ崣?fail-high 閸欘亝妲告稉瀣櫕閿涙稖鎯ら崷銊ョ暚閺佸鐛ラ崣锝呭敶閺冭泛绻€妞ゅ鍣搁幖婊勫閼宠棄鐡?exact閵?
      if (!STOP && v > alpha && v < beta)
        v = -negamax(depth - 1 + ext, -beta, -alpha, ply + 1, true);
    }
    unmakeMove(mv, u);
    if (STOP) return 0;
    if (v > best) { best = v; bestMove = mv; }
    if (v > alpha) alpha = v;
    if (alpha >= beta) {
      if (!isCap) {
        killers[1][ply] = killers[0][ply];
        killers[0][ply] = mv;
        /* 閸樺棗褰剁悰銊︽￥娑撳﹪妾烘导姘舵鐎电懓鐪弮鍫曟毐閸楁洝鐨熼懚銊ㄥ剦閿涘潟nt 濠с垹鍤?+ 閹烘帒绨径杈╂埂閿涘绱濈亸渚€銆婇獮鏈电矝娣囨繄鏆€閻╃顕径褍鐨?*/
#ifdef CATCHESS_V2
        const int bonus = std::min(1200, 32 * depth * depth);
        updateQuiet(us, mv, bonus);
        for (int q = 0; q < quietCount; ++q) updateQuiet(us, quietTried[q], -bonus / 2);
#else
        int &h = historyTbl[mv / 100][mv % 100];
        h += depth * depth;
        if (h > 16384) h = 16384;
#endif
      }
#ifdef CM_ORDER
      if (ply > 0 && plyMove[ply - 1]) counterTbl[plyMove[ply - 1]] = mv;
#endif
      break;
    }
#ifdef CATCHESS_V2
    if (!isCap) quietTried[quietCount++] = mv;
#endif
    moveCount++;
  }

  int flag;
  if (best >= betaOrig) flag = 1;
  else if (best <= alphaOrig) flag = 2;
  else flag = 0;
  if (abs(best) < MATE - 100) {
    uint64_t k2 = k;
    TTEntry *ee = ttProbe(k2);
#ifdef TT_DEPTH_PREF
    /* 濞ｅ崬瀹虫导妯哄帥閿涙碍鏌婇弶锛勬窗濮ｆ梹妫弶锛勬窗濞村懎銇婃径姘娑撳秷顩惄鏍电礉娣囨繀缍囧ǎ杈ㄦ偝缁便垻绮ㄩ弸?*/
    const bool replace = (ee->key == k2) ? (ee->depth <= depth)
                                         : (ee->key == 0 || ee->depth < (uint8_t)(depth + 3));
    if (replace) {
#else
    if (ee->key != k2 || ee->depth <= depth) {
#endif
      ee->key = k2; ee->score = (int16_t)best; ee->depth = (uint8_t)depth;
      ee->flag = (uint8_t)flag; ee->mv = (uint16_t)bestMove;
    }
  }
  return best;
}

static int rootBest = 0;
static int searchRoot(int maxDepth, int ms, ostream& cerr) {
  STOP = false;
  NODES = 0;
  for (int i = 0; i < 90; i++)
    for (int j = 0; j < 90; j++) historyTbl[i][j] /= 2;
#ifdef CATCHESS_V2
  for (auto& bySide : butterfly)
    for (auto& byFrom : bySide)
      for (int& h : byFrom) h /= 2;
#endif
  CLOCK_EVERY_NODE = ms > 0 && ms <= 30;
  DEADLINE = chrono::steady_clock::now() + chrono::milliseconds(ms > 0 ? ms : 86400000);

  int lm[128];
  int n = genLegal(us, lm);
  if (!n) return 0;
  int order[128], rscore[128];
  for (int i = 0; i < n; i++) { order[i] = lm[i]; rscore[i] = 0; }
  rootBest = order[0];
  int bestScore = 0;
  auto t0 = chrono::steady_clock::now();

#if defined(FLASH)
  static const int ASP_DELTA = 25, ASP_MIN_D = 5;   // 缁愬嫮鐛?+ 閹绘劕澧犲鈧粣妤嬬礉閻線鍣搁幖?
#else
  static const int ASP_DELTA = 45, ASP_MIN_D = 6;
#endif
  for (int d = 1; d <= maxDepth; d++) {
    int delta = ASP_DELTA;
    int widen = 0;
    int alpha = (d >= ASP_MIN_D) ? bestScore - delta : -MATE;
    int beta = (d >= ASP_MIN_D) ? bestScore + delta : MATE;
    int best = -MATE, bestMv = 0;
    while (true) {
      best = -MATE; bestMv = 0;
      int a = alpha;
      for (int i = 0; i < n; i++) {
        int mv = order[i];
        Undo u; makeMove(mv, u);
#ifdef CHKEXT
        int ext = inCheck(us) ? 1 : 0;
#else
        int ext = inCheck(other(us)) ? 1 : 0;
#endif
        int v;
        if (i == 0) v = -negamax(d - 1 + ext, -beta, -a, 1, true);
        else {
          v = -negamax(d - 1 + ext, -a - 1, -a, 1, true);
          if (!STOP && v > a) v = -negamax(d - 1 + ext, -beta, -a, 1, true);
        }
        unmakeMove(mv, u);
        if (STOP) break;
        rscore[i] = v;
        if (v > best) { best = v; bestMv = mv; }
        if (v > a) a = v;
#ifdef CATCHESS_LITE2
        // Widen before searching another move with an invalid window.
        if (a >= beta) break;
#endif
        if (STOP) break;
      }
      if (STOP) break;
      /* 閺堢喐婀滅粣妤€褰涢張鈧径姘杹鐎?4 濞嗏槄绱辨禒宥嗘弓閺€鑸垫殐鐏忚京娲块幒銉ョ磻閸忋劎鐛ラ崣锝忕礉闁灝鍘ら崷銊︾€粩顖氱湰闂堫澀绗傞崣宥咁槻闁插秵鎮抽妴?*/
      if (d >= ASP_MIN_D && ++widen <= 4 && (best <= alpha || best >= beta)) {
        if (best <= alpha) alpha = max(-MATE, alpha - delta);
        if (best >= beta) beta = min(MATE, beta + delta);
        delta *= 2;
        if (widen == 4) { alpha = -MATE; beta = MATE; }
        continue;
      }
      break;
    }
    if (STOP) break;
    // 娑撳绔寸仦鍌涘瘻閺堫剙鐪伴崚鍡樻殶闁插秵甯?
    std::pair<int, int> ro[128];
    for (int i = 0; i < n; i++) ro[i] = {rscore[i], order[i]};
    std::sort(ro, ro + n, [](const std::pair<int, int> &a, const std::pair<int, int> &b) {
      return a.first != b.first ? a.first > b.first : a.second < b.second;
    });
    for (int i = 0; i < n; i++) { rscore[i] = ro[i].first; order[i] = ro[i].second; }
    rootBest = bestMv;
    bestScore = best;
    auto now = chrono::steady_clock::now();
    long long ms = chrono::duration_cast<chrono::milliseconds>(now - t0).count();
#ifdef CATCHESS_LITE2
    fprintf(stderr, "info depth %d score %d nodes %llu time %lld nps %llu\n", d, best,
            static_cast<unsigned long long>(NODES), ms,
            static_cast<unsigned long long>(ms > 0 ? NODES * 1000 / ms : 0));
#else
    cerr << "info depth " << d << " score " << best << " nodes " << NODES
         << " time " << ms << " nps " << (ms > 0 ? (NODES * 1000 / ms) : 0) << endl;
#endif
    if (abs(best) > MATE - 100) break;
  }
  (void)bestScore;
  return rootBest;
}
#endif // PRO2_SEARCH

// ---------------------------------------------------------------- UCI
static int parseMove(CommandText u) {
  if (u.size() != 4) return 0;
  int fx0 = u[0] - 'a', fy0 = 9 - (u[1] - '0');
  int fx1 = u[2] - 'a', fy1 = 9 - (u[3] - '0');
  if (!onBoard(fx0, fy0) || !onBoard(fx1, fy1)) return 0;
  const int from = sqOf(fx0, fy0), to = sqOf(fx1, fy1);
  if (from == to) return 0;              // 閸樼喎婀存稉宥呭З娴兼碍濡稿Λ瀣摍娴犲孩顥愰惄妯圭瑐閹惰甯€
  return from * 100 + to;
}
static string moveStr(int mv) {
  int f = mv / 100, t = mv % 100;
  string s;
  s += char('a' + fx(f)); s += char('0' + (9 - fy(f)));
  s += char('a' + fx(t)); s += char('0' + (9 - fy(t)));
  return s;
}

/* 鎼存梻鏁ゆ稉鈧弶?UCI 閻偓濞夋洩绱濋棃鐐寸《閸掓瑥甯弽鐤箲閸?false 娑撴柧绗夐崝銊︻棎閻╂ǜ鈧?
   閸樼喎鐤勯悳鐗堟￥閺夆€叉 makeMove閿涙矮绔撮弮锔跨瑐濞撴悂鈧浇绻?"a1a1" 閹存牕寮介懝鑼絻濞夋洩绱濆Λ瀣摍娴兼俺顫﹂幎瑙勫竴/婢跺秴鍩楅敍?
   閺佺繝閲滅仦鈧棃顫矤濮濄倖宕崸蹇ョ礄鐞涖劎骞囨稉鍝勬倵缂侇厽鎮崇槐顫础鐠у府绱氶敍宀冪箹闁插矁藟娑撳﹤娲撻柆鎾搭梾閺屻儻绱?
   鐠ч鍋ｈ箛鍛淬€忛張澶庡殰瀹歌京娈戠€涙劑鈧胶绮撻悙閫涚瑝閼宠姤妲搁懛顏勭箒閻ㄥ嫬鐡欓妴浣烘絻濞夋洖绻€妞よ婀崥鍫熺《閻偓濞夋洟娉﹂柌灞烩偓浣芥儰鐎涙劕鎮楀杈ㄦ煙娑撳秷鍏樼悮顐㈢殺閵?*/
static bool applyUci(CommandText u) {
  int m = parseMove(u);
  if (!m) return false;
  const int f = m / 100, t = m % 100;
  const int p = B[f];
  if (!p || (p > 0) != (us > 0)) return false;
  if (B[t] && (B[t] > 0) == (us > 0)) return false;
  /* 閸撳秳琚遍弶鈥冲涧閹糕€茬秶閵嗗矁铔嬮崚顐℃眽閻ㄥ嫬鐡?閸氬啳鍤滃杈╂畱鐎涙劑鈧稄绱濋幐鈥茬瑝娴ｅ繐鍤戞担鏇氱瑐闂堢偞纭堕惃鍕絻濞?
     閿涘牆顩ф竟顐ｆ灘閻偓閸戝搫顔傞妴渚€鈹堥煫鈺勫悪绾剝鐑﹂敍澶涚窗鏉╂瑧琚惈鈧▔鏇″閹澘銈芥稉宥夆偓浣哥殺閿涘奔绱伴幎濠冾棎閻╂铔嬮崸蹇嬧偓?*/
  int lm[128];
  int n = genLegal(us, lm);
  bool legal = false;
  for (int i = 0; i < n; i++) if (lm[i] == m) { legal = true; break; }
  if (!legal) return false;
  const int mover = us;
  Undo uu; makeMove(m, uu);
  if (gameHistLen + 1 < HIST_SIZE) {
    gameMoveHist[gameHistLen] = m;
    gameSideHist[gameHistLen] = (int8_t)mover;
    gameFlagHist[gameHistLen] = antiRepMoveFlag(f, t, mover);
    gameHistLen++;
    gameKeyHist[gameHistLen] = KEY;
  }
  return true;   // genLegal 瀹歌弓绻氱拠浣芥儰鐎涙劕鎮楁稉宥堫潶鐏?
}

static long long perft(int depth) {
  if (depth == 0) return 1;
  int lm[128];
  int n = genLegal(us, lm);
  if (depth == 1) return n;
  long long tot = 0;
  for (int i = 0; i < n; i++) {
    Undo u; makeMove(lm[i], u);
    tot += perft(depth - 1);
    unmakeMove(lm[i], u);
  }
  return tot;
}

#ifdef CATCHESS_LITE2
#include "lite2_uci.h"
#else
static void initializeWorker() {
#ifdef V5_SHARED_SEARCH
#if !defined(CATCHESS_V51_FLASH) && !defined(CATCHESS_V52)
  /* V5.1 Flash / V5.2 閻劌鐣鹃梹璺ㄧ敾濮濄儱宸婚崣鑼躲€冮敍灞肩瑝闂団偓鐟?per-thread 鐎涙ê鍋嶇€电钖勯妴?*/
  continuationStorage = std::make_unique<ContinuationStorage>();
#endif
#endif
  initZobrist();
  setFen("rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w");
#ifndef V5_SHARED_SEARCH
  ttClear();
#endif
}

#ifdef V31_PROOF_LAB
#include "v31_mate_proof.h"
#endif
static bool processCommand(const string& line, ostream& cout, ostream& cerr) {
    if (line.empty()) return true;
    istringstream is(line);
    string cmd; is >> cmd;
    if (cmd == "uci") {
#if defined(CATCHESS_V52)
      cout << "id name CatChess-V5.2-flash" << endl;
#elif defined(CATCHESS_V4PRO)
      cout << "id name CatChess-V4-pro" << endl;
#elif defined(V32_ROOT_POLICY) || defined(V32_RELEASE)
      cout << "id name CatChess-V3.2" << endl;
#elif defined(CATCHESS_V3PRO) || defined(CATCHESS_V3STATIC)
      cout << "id name CatChess-V3-pro" << endl;
#elif defined(CATCHESS_MAX21)
      cout << "id name CatChess-V2.1-max" << endl;
#elif defined(CATCHESS_PRO2)
      cout << "id name CatChess-V2-pro" << endl;
#elif defined(CATCHESS_V2)
      cout << "id name CatChess-V2-flash" << endl;
#elif defined(CATCHESS_FLASH) || defined(FLASH)
      /* 鏉堝湱绱拋锛勭暬閻楀牞绱?MB 缂冾喗宕茬悰?+ 濠碘偓鏉╂稖顥嗛崜顏庣礉濡濮忛幑銏ｇカ濠?*/
      cout << "id name CatChess-V1.0-flash" << endl;
#elif defined(CATCHESS_FORMAL) || defined(CATCHESS_V11)
      /* 1.0 濮濓絽绱￠悧鍫窗192/96 娴犲嘲鈧厧銇?+ 濞堝鐪弫鐗堝祦 + 閹兼粎鍌ㄧ仦鍌氭磽妞ら€涙叏濮?*/
      cout << "id name CatChess-V1.0-pro" << endl;
#elif defined(USE_MLP) && defined(MLP_EG)
      /* 1.0 閸婃瑩鈧澧楅敍鍧甤1閿涘绱版稉搴㈩劀瀵繒澧楅崥灞肩娴犲€熺槑娴煎府绱濇担鍡樻￥閹兼粎鍌ㄧ仦鍌欐叏濮?*/
      cout << "id name CatChess-V1.0-pro-rc1" << endl;
#elif defined(USE_MLP)
      cout << "id name CatChess-v2.0" << endl;
#else
      cout << "id name CatChess-v1.0pro-preview" << endl;
#endif
      cout << "id author GeoLite / CatChess" << endl;
      cout << "uciok" << endl;
    } else if (cmd == "isready") {
      cout << "readyok" << endl;
    } else if (cmd == "ucinewgame") {
#ifndef V5_SHARED_SEARCH
      ttClear();
#endif
      memset(killers, 0, sizeof(killers));
      memset(historyTbl, 0, sizeof(historyTbl));
#ifdef CATCHESS_V2
      memset(butterfly, 0, sizeof(butterfly));
#endif
#ifdef PRO2_SEARCH
#if defined(CATCHESS_V51_FLASH) || defined(CATCHESS_V52)
      clearContinuation();
#else
      memset(continuation(), 0, sizeof(continuation()));
#endif
#endif
#ifdef V4_CAPTURE_HISTORY
      memset(v4CaptureHistory,0,sizeof(v4CaptureHistory));
#endif
#ifdef V3_CORRECTION
      memset(v3Correction,0,sizeof(v3Correction));
#endif
      memset(counterTbl, 0, sizeof(counterTbl));   // 閸欏秴鍩楃悰銊ょ瑢鐠ф澘鐡欓弽鍫ｆ硶鐏炩偓濞堝鏆€娴兼碍钖勯弻鎾茬瑓娑撯偓鐏炩偓閹烘帒绨?
      memset(plyMove, 0, sizeof(plyMove));
      histLen = 0;
      repStart = 0;
      keyHist[0] = KEY;
      gameHistLen = 0;
      gameKeyHist[0] = KEY;
      gameMoveHist[0] = 0;
      gameFlagHist[0] = 0;
    } else if (cmd == "position") {
      /* 闁?token 鐟欙絾鐎介敍灞肩瑝閸愬秳绶风挧?" moves " 鏉╂瑤閲滅划鍓р€樼€涙劒瑕嗛敍?
         婢舵氨鈹栭弽?Tab閵嗕笚EN 閸氬海娲块幒銉ㄧ moves閵嗕焦鍨ㄩ崣顏呮箒 startpos 闁€熷厴濮濓絿鈥樻径鍕倞閵?*/
      vector<string> tok;
      string w;
      while (is >> w) tok.push_back(w);
      if (!tok.empty()) {
        // Atomic position setup: on illegal move in the list, restore previous board+history
        // and emit stdout `positionerror <uci>` (referee syncs with an isready fence).
        const string savedFen = fenOf();
        vector<string> savedMoves;
        for (int k = 0; k < gameHistLen; ++k) savedMoves.push_back(moveStr(gameMoveHist[k]));
        size_t i = 0;
        bool ok = true;
        string badMove;
        if (tok[0] == "fen") {
          string fen;
          for (i = 1; i < tok.size() && tok[i] != "moves"; i++) {
            if (!fen.empty()) fen += ' ';
            fen += tok[i];
          }
          if (!setFen(fen)) { ok = false; badMove = "badfen"; }
        } else {
          setFen("rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w");
          i = 1;
        }
        if (ok && i < tok.size() && tok[i] == "moves") {
          for (++i; i < tok.size(); i++) {
            if (!applyUci(tok[i])) { ok = false; badMove = tok[i]; break; }
          }
        }
        if (!ok) {
          setFen(savedFen);
          for (const auto& sm : savedMoves) applyUci(sm);
          cerr << "info string position rejected (" << badMove << "), rolled back" << endl;
          cout << "positionerror " << badMove << "\n" << flush;
        }
      }
    } else if (cmd == "gameflags") {
      // Read-only diagnostic: per-move anti-repetition flags from current history.
      // Optional UCI move argument also reports last-occurrence index and violator verdict
      // for that candidate move (for offline cross-checking against Python rules).
      string candUci;
      is >> candUci;
      cout << "gameflags";
      for (int k = 0; k < gameHistLen; ++k) cout << ' ' << int(gameFlagHist[k]);
      cout << '\n';
      if (!candUci.empty()) {
        const int m = parseMove(candUci);
        int fl = -1, viol = 0, last = -1;
        if (m) {
          const int mover = us, f = m / 100, t = m % 100;
          Undo uu; makeMove(m, uu);
          fl = antiRepMoveFlag(f, t, mover);
          const uint64_t nk = KEY;
          unmakeMove(m, uu);
          for (int j = gameHistLen; j >= 0; --j) {
            if (gameKeyHist[j] == nk) { last = j; break; }
          }
          // antiRepViolator scans [startPly, gameHistLen); compute with candidate appended manually.
          if (last >= 0) {
            bool has[2] = {false, false}, hasCheck[2] = {false, false};
            bool allCheck[2] = {true, true}, allChase[2] = {true, true};
            auto addSide = [&](int sd, uint8_t f2) {
              const int kk = sd == RED ? 0 : 1;
              has[kk] = true;
              if (f2 & 1) hasCheck[kk] = true; else allCheck[kk] = false;
              if (!(f2 & 2)) allChase[kk] = false;
            };
            for (int k2 = last; k2 < gameHistLen; ++k2) addSide(int(gameSideHist[k2]), gameFlagHist[k2]);
            addSide(mover, uint8_t(fl));
            const bool c0 = has[0] && hasCheck[0] && allCheck[0];
            const bool c1 = has[1] && hasCheck[1] && allCheck[1];
            if (c0 != c1) viol = c0 ? RED : BLACK;
            else {
              const bool h0 = has[0] && allChase[0], h1 = has[1] && allChase[1];
              if (h0 != h1) viol = h0 ? RED : BLACK;
            }
          }
        }
        cout << "candflag " << fl << " last " << last << " viol " << viol << "\n";
      }
      cout.flush();
    } else if (cmd == "plancheck") {
#ifdef V31_PLAN
      string mvStrArg;
      is >> mvStrArg;
      int m = mvStrArg.empty() ? 0 : parseMove(mvStrArg);
      Undo uu; if (m) makeMove(m, uu);
      v31plan::ready = false; v31plan::armed = true;
      const int evp = evalPosUncached(us);
      v31plan::armed = false;
      ostringstream os;
      os.precision(7);
      os << "plancheck " << (v31plan::ready ? 1 : 0) << ' ' << v31plan::lastOut[0] << ' ' << v31plan::lastOut[1]
         << ' ' << v31plan::lastOut[2] << ' ' << v31plan::lastOut[3] << ' ' << evp << "\n";
      if (v31plan::ready) {
        os << "plangeo";
        for (int i = 0; i < 162; ++i) os << ' ' << v2engine::lastPlanGeoForDebug[i];
        os << "\n";
      }
      if (m) unmakeMove(m, uu);
      cout << os.str() << flush;
#else
      cout << "plancheck unavailable\n" << flush;
#endif
    } else if (cmd == "cyclecheck") {
#ifdef V31_CYCLE_RULE_SCORE
      cout << "cycleviol " << cycleRuleViolatorFromHistory() << "\n" << flush;
#else
      cout << "cycleviol disabled\n" << flush;
#endif
    } else if (cmd == "go") {
      v5ForcedRoot = 0;
#ifdef V31_LONG_TRACE
      v31WatchedReply = 0;
#endif
#ifdef V31_LONG_VERIFY
      bool verifyForcedRoot = false;
#endif
      int ms = 0, depth = 64;
      long long requestedMs = 0;
      bool hasMs = false, hasDepth = false, hasClock = false, infinite = false;
      long long wtime = -1, btime = -1, winc = 0, binc = 0;
      long long nlimit = 0;
      string t;
      while (is >> t) {
        /* 閸欏倹鏆熺紓鍝勩亼閿?go movetime" 閸氬酣娼板▽鈩冩殶鐎涙绱氶弮鑸电ウ娴兼俺绻橀崗銉ャ亼鐠愩儰缍呴敍瀹畇 娣囨繃瀵?0閿?
           閼汇儳娲块幒銉ョ秼閹?0 閺冨爼妾烘导姘垛偓鈧崠鏍ㄥ灇 24 鐏忓繑妞傞妴鍌濈箹闁插瞼绮扮€瑰鍙忔妯款吇閸婄鈧?*/
        if (t == "movetime") {
          if (!(is >> requestedMs) || requestedMs <= 0) requestedMs = 30;
          if (requestedMs > 86400000LL) requestedMs = 86400000LL;
          hasMs = true;
        } else if (t == "depth") {
          if (!(is >> depth)) depth = 8;
          hasDepth = true;
        }
        else if (t == "wtime") { is >> wtime; hasClock = true; }
        else if (t == "btime") { is >> btime; hasClock = true; }
        else if (t == "winc") is >> winc;
        else if (t == "binc") is >> binc;
        else if (t == "infinite") infinite = true;
#ifdef V31_LONG_VERIFY
        else if (t == "v31verify") verifyForcedRoot = true;
#endif
#ifdef V31_LONG_TRACE
        else if (t == "v31reply") {
          string move;
          if (is >> move) v31WatchedReply = parseMove(move);
        }
#endif
        else if (t == "v5root") {
          string move;
          if (is >> move) v5ForcedRoot = parseMove(move);
        }
        else if (t == "nodes") { if (!(is >> nlimit) || nlimit <= 0) nlimit = 100000; }
      }
      if (depth < 1) depth = 1;
      if (depth > MAXPLY - 8) depth = MAXPLY - 8;   // 濞ｈ精绻?MAXPLY 閻ㄥ嫯鍑禒锝嗙梾閺堝鍓版稊?
      if (!hasMs) {
        const long long left = (us == RED ? wtime : btime);
        const long long inc = (us == RED ? winc : binc);
        if (hasClock) {
          /* 閸撯晙缍戦弮鍫曟？閹?40 濮濄儱娼庨幗濠忕礉閸愬秴濮?0.8 閸婂秴顤冮柌蹇ョ幢娑撳秷绉存潻鍥у⒖娴?1/3閵?
             閺嬩胶鐓崜鈺€缍戦弮鍫曟？娑撳秷鍏樺楦款攽閹绘劙鐝崚?30ms閿涙稑鍘涢柦鍐插煑婢舵牠鍎存晶鐐哄櫤閿涘矂妲诲銏℃殻閺佺増瀛╅崙鎭掆偓?*/
          long long alloc = 1;
          if (left > 0) {
            const long long safeInc = max(0LL, min(inc, 86400000LL));
            alloc = max(30LL, left / 40 + safeInc * 4 / 5);
            alloc = min(alloc, max(1LL, left / 3));
            if (alloc < 1) alloc = 1;
          }
          ms = (int)min(alloc, 86400000LL);
        } else if (infinite) {
#ifdef V5_SHARED_SEARCH
          ms = 86400000;     // Runs until UCI `stop` sets shared g_stopSearch flag.
#else
          ms = 30000;
#endif        // 閹兼粎鍌ㄩ張鐔兼？鐠囪绗夐崚?stdin閿涘top 閺冪姵纭堕悽鐔告櫏閿涘瞼绮扮涵顑跨瑐闂?
        } else if (!hasDepth) {
          /* 缁涘濡悙鐟板經瀵板嫬绻€妞よ褰ч崣妤勫Ν閻愬湱瀹抽弶鐕傜窗娑擃亜鍩嗙仦鈧棃?4 娑撳洩濡悙纭咁洣鐠烘垼绻?1 缁夋帪绱?
             閼汇儱鍟€閸欑姳绔存稉?1 缁夋帡绮拋銈嗘闂勬劧绱濋張鍝勬珤鐠愮喕娴囨稉鈧崣妯肩波閺嬫粌姘ㄩ崣姗堢礄瀹歌尪淇潻鍥风礆閵?*/
          // Pure node searches omit time-limited mate probe regardless of unrelated plan/trace macros.
          ms = (nlimit > 0) ? 0 : 1000;
        }
      }
      if (hasMs) ms = (int)requestedMs;
      NODE_LIMIT = nlimit;
#ifdef V31_LONG_VERIFY
      v31LongProbe = verifyForcedRoot && v5ForcedRoot;
#endif
#ifdef V31_VERIFY_CYCLE_EXITS
      v31OpeningCycle = false;
#endif
#ifdef V31_VERIFY_CHECK_CYCLES
      v31CheckCycles = 0;
#endif
      int mv = searchRoot(depth, ms, cerr);
#ifdef V31_VERIFY_CHECK_CYCLES
      if (v31LongProbe) cerr << "info string v31verify forced checkcycles " << v31CheckCycles << '\n';
#endif
#ifdef V31_VERIFY_CYCLE_EXITS
      if (v31LongProbe) cerr << "info string v31verify forced cycleexit " << v31OpeningCycle << '\n';
#endif
#ifdef V31_LONG_VERIFY
      v31LongProbe = false;
#endif
      NODE_LIMIT = 0;
      cout << "bestmove " << (mv ? moveStr(mv) : "0000") << endl;
#ifdef V31_PROOF_LAB
    } else if (cmd == "v31proof") {
      string move, mode;
      int depth, nodes;
      if (!(is >> move >> mode >> depth >> nodes) ||
          (mode != "attack" && mode != "defend") || depth < 1 || depth > 32 ||
          nodes < 1 || nodes > 1000000) {
        cout << "v31proofdone invalid" << endl;
      } else {
        v31mate::probe(parseMove(move), mode == "defend", depth, nodes, cout);
      }
#endif
    } else if (cmd == "perft") {
      int d = 1;
      if (!(is >> d)) d = 1;
      if (d < 0) d = 0;
      auto t0 = chrono::steady_clock::now();
      long long v = perft(d);
      auto t1 = chrono::steady_clock::now();
      cerr << "perft " << d << " = " << v << " in "
           << chrono::duration_cast<chrono::milliseconds>(t1 - t0).count() << "ms" << endl;
      cout << v << endl;
    } else if (cmd == "eval") {
      cout << evalPos(us) << endl;
    } else if (cmd == "dyndump") {
      // Exact attack-map tactical features for dynamic threat-tree training.
      alignas(32) float geom[64];
      float t[24] = {};
      v5geometry::lineGeometry(B, us, geom, t);
      cout << "dyndump " << evalPos(us);
      for (int i = 0; i < 24; ++i) cout << ' ' << (int)std::lround(t[i]);
      cout << ' ' << fenOf() << endl;
#ifdef V9_PREDICT_TREE
    } else if (cmd == "predroot") {
      int pm[128], pn = genLegal(us, pm);
#ifdef V31_PREDICT_SHADOW
      const bool force = line == "predroot force";
#endif
      for (int i = 0; i < pn; ++i) {
        const auto r = v9pred::predictAfterMove(pm[i]);
        cout << "pred " << moveStr(pm[i])
             << " pen=" << r.penalty
             << " mate=" << int(r.mateThreat)
             << " stuck=" << int(r.opponentStuck)
             << " sac=" << int(r.sacrificeAllowed)
             << " loss=" << r.materialLoss
             << " chk=" << int(r.givesCheck)
             << " reply=" << (r.bestReply ? moveStr(r.bestReply) : "-");
#ifdef V31_PREDICT_SHADOW
        const auto shadow = v9pred::shadowAfterMove(pm[i], force);
        cout << " v9risk=" << int(r.mateThreat || r.materialLoss >= 140 || r.quietForkThreat ||
                                   (r.opponentCheck && r.opponentCheckReplies <= 2))
             << " trigger=" << int(shadow.evaluated)
             << " shadow=" << (shadow.reply ? moveStr(shadow.reply) : "-")
             << " shadowrisk=" << int(shadow.risk)
             << " severity=" << v31uni::severity
             << " dynamic=" << shadow.dynamicCp;
#endif
        cout << endl;
      }
      cout << "preddone " << pn << endl;
#endif
    } else if (cmd == "bookkey") {
      cout << "key " << KEY << " " << gameHistLen << endl;
#ifndef CATCHESS_SELFPLAY
    } else if (cmd == "evalspeed") {
      /* 鐠嬪啳鐦悽顭掔窗閹峰棗鍨庣拠鍕強瀵偓闁库偓閿涘牏澹掑浣瑰絹閸?vs 閸撳秴鎮滈敍澶涚礉閸愬啿鐣炬导妯哄閺傜懓鎮?*/
      int N = 200000;
      float f[45];
      auto t0 = chrono::steady_clock::now();
      for (int i = 0; i < N; i++) { geo::feats45(B, us, f); }
      auto t1 = chrono::steady_clock::now();
      float in[46];
      for (int i = 0; i < 45; i++) in[i] = f[i];
      in[45] = 0.f;
      float acc = 0;
#if defined(USE_MLP)
      for (int i = 0; i < N; i++) { acc += mlpval::score(in); }
#else
      (void)in;
#endif
      auto t2 = chrono::steady_clock::now();
      auto d1 = chrono::duration_cast<chrono::nanoseconds>(t1 - t0).count() / N;
      auto d2 = chrono::duration_cast<chrono::nanoseconds>(t2 - t1).count() / N;
      cout << "feats45 " << d1 << "ns  mlp " << d2 << "ns  plane ";
      auto t3 = chrono::steady_clock::now();
      volatile int s = 0;
      int acc2 = 0;
      for (int i = 0; i < N; i++) { acc2 += evalPosPlane(us); if (i == N - 1) s = acc2; }
      (void)s;
      auto t4 = chrono::steady_clock::now();
      cout << chrono::duration_cast<chrono::nanoseconds>(t4 - t3).count() / N << "ns  (acc " << (int)acc << " " << s << ")";
      /* evalPos 閹槒鈧妞傞敍姘槨鏉烆喗宕叉稉鈧稉顏嗘絻濞夋洖鍟€閹俱倝鏀㈤敍宀勪缉閸忓秶绱拠鎴濇珤閹跺﹦鍑介崙鑺ユ殶閹绘劕鍤顏嗗箚 */
      int lmv[128];
      int nl = genLegal(us, lmv);
      long long acc3 = 0;
      auto t5 = chrono::steady_clock::now();
      /* 閺冪姴鎮庡▔鏇犳絻濞夋洩绱欑悮顐㈢殺濮濅紮绱氶弮?nl=0閿涘 % nl 閺勵垶娅庨梿璁圭幢鐠囥儱鐪棃銏㈡纯閹恒儴鐑︽潻鍥吀閺?*/
      if (nl > 0) {
        for (int i = 0; i < N; i++) {
          int mv = lmv[i % nl];
          Undo u; makeMove(mv, u);
          acc3 += evalPos(us);
          unmakeMove(mv, u);
        }
      }
      auto t6 = chrono::steady_clock::now();
      cout << "  evalPos " << chrono::duration_cast<chrono::nanoseconds>(t6 - t5).count() / N
           << "ns (閸?make/unmake, acc " << (int)(acc3 & 7) << ")" << endl;
    } else if (cmd == "planeeval") {
      /* 鐠嬪啳鐦悽顭掔窗閸欘亣绶崙鍝勯挬闂堛垼鐦庢导甯礄LW+WF閿涘绱濇笟?Python 娓氀呭瀵颁礁顦查崚璇差嚠姒绘劖鐗庢?*/
      cout << evalPosPlane(us) << endl;
#ifdef V5_POLICY_DUMP
    } else if (cmd == "v5features") {
      string token;
      is >> token;
      const int move=parseMove(token);
      int legal[128], count=genLegal(us,legal);
      if (!move || find(legal,legal+count,move)==legal+count) {
        cout<<"v5features invalid"<<endl;
      } else {
        const auto features=v5RootFeatures(move);
        cout<<"v5features";
        for (float value:features) cout<<' '<<value;
        cout<<endl;
      }
#endif
    } else if (cmd == "featdump") {
      /* 鐠嬪啳鐦悽顭掔窗45 缂佹潙鍤戞担鏇犲瀵?+ 楠炴娊娼伴崚鍡礉娑撯偓鐞涘瞼鈹栭弽鐓庡瀻闂呮棑绱濇笟?Python 闁劗娣€靛綊缍?*/
      float f[45];
      geo::feats45(B, us, f);
      for (int i = 0; i < 45; i++) cout << f[i] << (i == 44 ? '\n' : ' ');
      cout << evalPosPlane(us) << endl;
#endif
    } else if (cmd == "fen" || cmd == "d") {
      cout << fenOf() << endl;
      for (int y = 0; y < 10; y++) {
        for (int x = 0; x < 9; x++) {
          int p = B[sqOf(x, y)];
          char c = p ? "?KABNRCP"[abs(p)] : '.';   // 婢堆冨晸=缁绢潿鈧礁鐨崘?姒涙埊绱欓崢鐔告降娑撱倛绔熼柈鑺ユЦ鐏忓繐鍟撻敍宀€婀呮稉宥呭毉妫版粏澹婇敍?
          if (p < 0) c = (char)tolower(c);
          cout << c;
        }
        cout << endl;
      }
    } else if (cmd == "quit") {
      return false;
    }
    return true;
}

#if !defined(V5_SHARED_SEARCH) && !defined(CATCHESS_V51_FLASH)
int main(int argc, char **argv) {
  (void)argc; (void)argv;
  initializeWorker();
  string line;
  while (getline(cin, line) && processCommand(line, cout, cerr)) {}
  return 0;
}
#endif
#endif
