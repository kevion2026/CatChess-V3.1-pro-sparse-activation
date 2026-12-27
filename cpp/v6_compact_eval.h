#pragma once
#ifdef V31_PLAN
#include "v31plan_adjust.h"
#endif
#ifdef V31_PREDICT_SHADOW
#include "v31uni_search.h"
#endif
#include "v3_next3_features.h"
#include "v5_geometry.h"
#include <immintrin.h>
#include <memory>
#ifndef V6_COMPACT_WEIGHTS_HEADER
#define V6_COMPACT_WEIGHTS_HEADER "v6_compact_weights.h"
#endif
#include V6_COMPACT_WEIGHTS_HEADER
#ifndef V6_SPARSE_WEIGHTS_HEADER
#define V6_SPARSE_WEIGHTS_HEADER "sparse_tree_v3_weights.h"
#endif
#include V6_SPARSE_WEIGHTS_HEADER

#ifdef V5_EXTENDED_GEOMETRY
#include "v7_geometry_stats.h"
#endif
#ifdef V9_DYN_TREE
#include "dynamic_threat_tree.h"
#endif

namespace v6compact {
// --- Vectorised embedding accumulation -------------------------------------
// token() adds 96 int16 weight lanes per view (two views) for every piece moved,
// which is ~1400 scalar int16->int32 adds per search node. These helpers perform
// the identical arithmetic 16 lanes at a time. Sources may be unaligned (e.g.
// Palace rows have a 48-byte stride), so loads are unaligned; destinations are
// the 32-byte aligned accumulator blocks at offsets that stay 32-byte aligned.
static inline void addRow(int32_t* dst, const int16_t* src, int width, int sign) {
#ifdef __AVX2__
    int j = 0;
    for (; j + 16 <= width; j += 16) {
        const __m256i w = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + j));
        const __m256i lo = _mm256_cvtepi16_epi32(_mm256_castsi256_si128(w));
        const __m256i hi = _mm256_cvtepi16_epi32(_mm256_extracti128_si256(w, 1));
        __m256i d0 = _mm256_load_si256(reinterpret_cast<__m256i*>(dst + j));
        __m256i d1 = _mm256_load_si256(reinterpret_cast<__m256i*>(dst + j + 8));
        d0 = sign > 0 ? _mm256_add_epi32(d0, lo) : _mm256_sub_epi32(d0, lo);
        d1 = sign > 0 ? _mm256_add_epi32(d1, hi) : _mm256_sub_epi32(d1, hi);
        _mm256_store_si256(reinterpret_cast<__m256i*>(dst + j), d0);
        _mm256_store_si256(reinterpret_cast<__m256i*>(dst + j + 8), d1);
    }
    for (; j + 8 <= width; j += 8) {
        const __m256i v = _mm256_cvtepi16_epi32(
            _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + j)));
        __m256i d = _mm256_load_si256(reinterpret_cast<__m256i*>(dst + j));
        d = sign > 0 ? _mm256_add_epi32(d, v) : _mm256_sub_epi32(d, v);
        _mm256_store_si256(reinterpret_cast<__m256i*>(dst + j), d);
    }
    for (; j < width; ++j) dst[j] += sign * int(src[j]);
#else
    for (int j = 0; j < width; ++j) dst[j] += sign * int(src[j]);
#endif
}

// dst += sign * (a + b), the fused relation-row form.
static inline void addRowPair(int32_t* dst, const int16_t* a, const int16_t* b, int width, int sign) {
#ifdef __AVX2__
    int j = 0;
    for (; j + 16 <= width; j += 16) {
        const __m256i wa = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(a + j));
        const __m256i wb = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(b + j));
        const __m256i sum = _mm256_add_epi16(wa, wb);
        const __m256i lo = _mm256_cvtepi16_epi32(_mm256_castsi256_si128(sum));
        const __m256i hi = _mm256_cvtepi16_epi32(_mm256_extracti128_si256(sum, 1));
        __m256i d0 = _mm256_load_si256(reinterpret_cast<__m256i*>(dst + j));
        __m256i d1 = _mm256_load_si256(reinterpret_cast<__m256i*>(dst + j + 8));
        d0 = sign > 0 ? _mm256_add_epi32(d0, lo) : _mm256_sub_epi32(d0, lo);
        d1 = sign > 0 ? _mm256_add_epi32(d1, hi) : _mm256_sub_epi32(d1, hi);
        _mm256_store_si256(reinterpret_cast<__m256i*>(dst + j), d0);
        _mm256_store_si256(reinterpret_cast<__m256i*>(dst + j + 8), d1);
    }
    for (; j + 8 <= width; j += 8) {
        const __m256i va = _mm256_cvtepi16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(a + j)));
        const __m256i vb = _mm256_cvtepi16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(b + j)));
        __m256i d = _mm256_load_si256(reinterpret_cast<__m256i*>(dst + j));
        const __m256i v = _mm256_add_epi32(va, vb);
        d = sign > 0 ? _mm256_add_epi32(d, v) : _mm256_sub_epi32(d, v);
        _mm256_store_si256(reinterpret_cast<__m256i*>(dst + j), d);
    }
    for (; j < width; ++j) dst[j] += sign * (int(a[j]) + int(b[j]));
#else
    for (int j = 0; j < width; ++j) dst[j] += sign * (int(a[j]) + int(b[j]));
#endif
}

// Widths are compile-time tunables so a larger representation network can be built
// from the same geometry chain. Defaults reproduce the shipped compact network.
#ifndef V6_SHARED_WIDTH
#define V6_SHARED_WIDTH 32
#endif
#ifndef V6_PALACE_WIDTH
#define V6_PALACE_WIDTH 16
#endif
#ifndef V6_RELATION_WIDTH
#define V6_RELATION_WIDTH 16
#endif
#ifndef V6_MAIN_WIDTH
#define V6_MAIN_WIDTH 32
#endif
#ifndef V6_GEO_HIDDEN
#define V6_GEO_HIDDEN 16
#endif
constexpr int SharedWidth = V6_SHARED_WIDTH, PalaceWidth = V6_PALACE_WIDTH,
              RelationWidth = V6_RELATION_WIDTH;
constexpr int AccWidth = SharedWidth + PalaceWidth + RelationWidth;
// Geometry input width. 160 is the shipped V6 representation (96 moment lanes + 64 line
// lanes). 208 adds 48 extended lanes (24 per view) from v5geometry::extendedGeometry, so
// the network can see control density and composition, not just per-type counts.
#ifndef V6_GEO_WIDTH
#define V6_GEO_WIDTH 160
#endif
constexpr int GeoWidth = V6_GEO_WIDTH, ProductWidth = 16;
constexpr int BaseGeoWidth = 160;
constexpr int ExtendedGeoWidth = GeoWidth - BaseGeoWidth;   // 0 or 48
static_assert(GeoWidth == 160 || GeoWidth == 208,
              "geometry input must be the shipped 160 lanes or 160+48 extended");
constexpr int HeadWidth = 2 * AccWidth + ProductWidth + GeoWidth;
constexpr int MainWidth = V6_MAIN_WIDTH, GeoHidden = V6_GEO_HIDDEN, HiddenWidth = MainWidth + GeoHidden;
constexpr int GeoOffset = 2 * AccWidth + ProductWidth;
// The AVX2 paths load 16 lanes at a time and pack two int16 weights per int32.
static_assert(HeadWidth % 16 == 0, "HeadWidth must stay 16-lane aligned");
static_assert(MainWidth % 8 == 0 && GeoHidden % 8 == 0, "hidden blocks must be AVX2 sized");
static_assert(SharedWidth >= ProductWidth && RelationWidth >= ProductWidth,
              "product terms read 16 lanes out of the shared and relation blocks");
constexpr float BoardScale = 2048.f, InputScale = 512.f, DenseScale = 4096.f;

inline uint64_t pieceKey(int piece, int square) {
    uint64_t key = uint64_t((piece + 7) * 90 + square + 1) + 0x9e3779b97f4a7c15ULL;
    key = (key ^ (key >> 30)) * 0xbf58476d1ce4e5b9ULL;
    key = (key ^ (key >> 27)) * 0x94d049bb133111ebULL;
    return key ^ (key >> 31);
}

struct CompiledRelations {
    alignas(32) int16_t rows[2][9][1260][RelationWidth];
    CompiledRelations() {
        for (int owner = 0; owner < 2; ++owner) for (int bucket = 0; bucket < 9; ++bucket)
            for (int id = 0; id < 1260; ++id) {
                const int king = (owner == 0 ? 7 : 0) * 9 + (bucket / 3) * 9 + 3 + bucket % 3;
                const int base = (id / 90 * 2 + owner) * 36, square = id % 90;
                for (int j = 0; j < RelationWidth; ++j) {
                    const int value = int(v6compactweights::Relation[base + square % 9 - king % 9 + 8][j])
                        + v6compactweights::Relation[base + 17 + square / 9 - king / 9 + 9][j];
                    if (value < -32767 || value > 32767) std::abort();
                    rows[owner][bucket][id][j] = value;
                }
            }
    }
};
inline const auto compiledRelations = std::make_unique<CompiledRelations>();

struct Accumulator {
    alignas(32) int32_t board[2][AccWidth]{};
    alignas(32) int32_t geo[2][96]{};
    int8_t squares[96]{};
    int kings[8]{};
    uint64_t geometryKey = 0;

    void token(int piece, int square, int sign) {
        for (int view = 0; view < 2; ++view) {
            const int side = view == 0 ? 1 : -1;
            int ids[v3next3::TokensPerPiece];
            v3next3::tokens(piece, square, side, kings, ids);
            addRow(&board[view][0], v6compactweights::Shared[ids[0]], SharedWidth, sign);
            addRow(&board[view][SharedWidth], v6compactweights::Palace[ids[1] - 1260], PalaceWidth, sign);
            int own = kings[view], enemy = kings[view ^ 1];
            if (own < 0) own = view == 0 ? 85 : 4;
            if (enemy < 0) enemy = view == 0 ? 4 : 85;
            if (side < 0) { own = 89 - own; enemy = 89 - enemy; }
            if (own / 9 >= 7 && own % 9 >= 3 && own % 9 <= 5 &&
                enemy / 9 <= 2 && enemy % 9 >= 3 && enemy % 9 <= 5) {
                const auto* first = compiledRelations->rows[0][(own / 9 - 7) * 3 + own % 9 - 3][ids[0]];
                const auto* second = compiledRelations->rows[1][enemy / 9 * 3 + enemy % 9 - 3][ids[0]];
                addRowPair(&board[view][SharedWidth + PalaceWidth], first, second, RelationWidth, sign);
            } else {
                for (int k = 2; k < v3next3::TokensPerPiece; ++k)
                    addRow(&board[view][SharedWidth + PalaceWidth],
                           v6compactweights::Relation[ids[k] - v3next3::AbsoluteInputs], RelationWidth, sign);
            }
            v3next3::addGeo(geo[view], ids[0], sign);
        }
    }
    void rebuild() {
        geometryKey = 0;
        std::fill_n(kings, 8, 0); kings[0] = kings[1] = -1;
        for (int s = 0; s < 90; ++s) if (std::abs(squares[s]) == 1) kings[squares[s] > 0 ? 0 : 1] = s;
        for (int view = 0; view < 2; ++view) {
            std::copy_n(v6compactweights::Bias, AccWidth, board[view]);
            std::fill_n(geo[view], 96, 0);
        }
        for (int s = 0; s < 90; ++s) if (squares[s]) {
            token(squares[s], s, 1); geometryKey ^= pieceKey(squares[s], s);
        }
    }
    void reset(const int8_t* source) {
        std::copy_n(source, 90, squares); std::fill(squares + 90, squares + 96, 0); rebuild();
    }
    template<bool Undo> void move(int from, int to, int piece, int victim) {
        if (std::abs(piece) == 1 || std::abs(victim) == 1) {
            squares[from] = Undo ? piece : 0; squares[to] = Undo ? victim : piece; rebuild(); return;
        }
        geometryKey ^= pieceKey(piece, from) ^ pieceKey(piece, to);
        if (victim) geometryKey ^= pieceKey(victim, to);
        token(piece, Undo ? to : from, -1);
        if (victim) token(victim, to, Undo ? 1 : -1);
        token(piece, Undo ? from : to, 1);
        squares[from] = Undo ? piece : 0; squares[to] = Undo ? victim : piece;
    }
};

#ifdef V6_GEOMETRY_CACHE
// Cache both views of exact line geometry. Verify every square on a hash hit.
// It is derived data and contains no learned parameters or search scores.
#ifdef V6_BENCH_COUNT
inline uint64_t geoHit = 0, geoMiss = 0;
#endif
struct GeometryEntry {
    uint64_t key;
    int8_t squares[90];
    float line[64];
    bool valid;
};
// Capacity is a tunable: a 4096-entry direct-mapped table only hits ~9% during a
// real search because the live position set is far larger, so the exact line
// geometry is recomputed almost every evaluation.
#ifndef V6_GEOMETRY_CACHE_BITS
#define V6_GEOMETRY_CACHE_BITS 12
#endif
constexpr int GeometryCacheSize = 1 << V6_GEOMETRY_CACHE_BITS;
constexpr uint64_t GeometryCacheMask = GeometryCacheSize - 1;
inline const auto geometryCache = std::make_unique<GeometryEntry[]>(GeometryCacheSize);
#endif

#ifdef V6_TRACE_GEOM
// Diagnostic hook (never shipped): lets a benchmark record the real geometry access
// sequence of a search, so a cache architecture can be simulated before it is built.
void v6GeometryTraceHook(const int8_t* squares, uint64_t geometryKey);
#endif

#ifdef V6_SINGLE_VIEW_GEOMETRY
// Thread-local when the search runs one worker per thread (V5_SHARED_SEARCH), because
// the memo is a scratch buffer keyed to the position the calling thread is evaluating.
// Sharing it across workers would be a data race and could serve another position's
// geometry. The immutable tables (compiledRelations, denseBanks) stay shared.
#ifdef CATCHESS_WORKER_STATE
#define V6_MEMO_STATE CATCHESS_WORKER_STATE
#else
#define V6_MEMO_STATE
#endif
// Last computed geometry, so the opposite view is a swap instead of a recomputation.
//
// inputVector is called once per side with the same accumulator, and v5geometry
// computes each piece's attacks once and then labels them by the evaluated side. The
// second call therefore repeats identical work with the labels exchanged - measured at
// 778 ns per view, so 1,365 ns for both. The swap below reproduces the second view
// bit-for-bit over 65,536 lanes of 1,024 real positions, and the memo is tagged with
// the accumulator's geometry key plus a full-board compare, so it can never serve
// another position's geometry.
struct GeometryMemo {
    uint64_t key = 0;
    int8_t squares[90]{};
    float plus[64]{};
    bool valid = false;
};
static V6_MEMO_STATE GeometryMemo geometryMemo;

#endif

inline void lineGeometry(const Accumulator& acc, int side, float* output, float* tactical = nullptr) {
#ifdef V6_TRACE_GEOM
    v6GeometryTraceHook(acc.squares, acc.geometryKey);
#endif
#if defined(V6_SINGLE_VIEW_GEOMETRY) || defined(V6_GEOMETRY_CACHE)
    // Both switches resolve to the same primitive: compute view +1 and derive the other
    // by swapping blocks. V6_GEOMETRY_CACHE additionally keeps a hash-indexed table so
    // that a position seen earlier in the search is not recomputed at all.
#ifdef V6_GEOMETRY_CACHE
    auto& entry = geometryCache[acc.geometryKey & GeometryCacheMask];
    if (!entry.valid || entry.key != acc.geometryKey || std::memcmp(entry.squares, acc.squares, 90)) {
#ifdef V6_BENCH_COUNT
        ++geoMiss;
#endif
        v5geometry::lineGeometry(acc.squares, 1, entry.line);
        entry.key = acc.geometryKey;
        std::memcpy(entry.squares, acc.squares, 90);
        entry.valid = true;
    }
#ifdef V6_BENCH_COUNT
    else ++geoHit;
#endif
    const float* plus = entry.line;
#else
    auto& memo = geometryMemo;
    if (!memo.valid || memo.key != acc.geometryKey || std::memcmp(memo.squares, acc.squares, 90)) {
        v5geometry::lineGeometry(acc.squares, 1, memo.plus);
        memo.key = acc.geometryKey;
        std::memcpy(memo.squares, acc.squares, 90);
        memo.valid = true;
    }
    const float* plus = memo.plus;
#endif
    if (side == 1) std::copy_n(plus, 64, output);
    else {
        std::copy_n(plus + 28, 28, output);
        std::copy_n(plus, 28, output + 28);
        std::copy_n(plus + 60, 4, output + 56);
        std::copy_n(plus + 56, 4, output + 60);
    }
#else
    v5geometry::lineGeometry(acc.squares, side, output, tactical);
#endif
}

inline int dynamicTacticalAdjustment(const float* t) {
    // Small dynamic correction on top of the static sparse/geometry evaluation.
    // Loose enemy material is worth more to the side to move (we may capture it);
    // our own loose pieces are a smaller warning because we can usually save them.
    // Weights are in percent of piece value (centipawns / 100).
#ifndef V7_DYN_ENEMY_PCT
#define V7_DYN_ENEMY_PCT 6
#endif
#ifndef V7_DYN_OWN_PCT
#define V7_DYN_OWN_PCT 14
#endif
#ifndef V7_DYN_ENEMY_BIG_PCT
#define V7_DYN_ENEMY_BIG_PCT 4
#endif
#ifndef V7_DYN_OWN_BIG_PCT
#define V7_DYN_OWN_BIG_PCT 10
#endif
#ifndef V7_DYN_KING_CP_X10
#define V7_DYN_KING_CP_X10 25
#endif
#ifndef V7_DYN_PRESSURE_PCT
#define V7_DYN_PRESSURE_PCT 1
#endif
    if (!t) return 0;
    float adj = 0.f;
    // Safety-first calibration: losing our own loose big piece is weighted more
    // than the speculative gain from an enemy loose piece, and enemy pressure
    // on our king is penalised harder than our pressure on theirs.
    adj += t[1] * (V7_DYN_ENEMY_PCT / 100.f) - t[0] * (V7_DYN_OWN_PCT / 100.f);
    adj += t[7] * (V7_DYN_ENEMY_BIG_PCT / 100.f) - t[6] * (V7_DYN_OWN_BIG_PCT / 100.f);
    adj += (t[5] - t[4]) * (V7_DYN_KING_CP_X10 / 10.f);
    adj += t[17] * 15.f - t[16] * 35.f; // enemy/own king currently attacked
    const float netPressure = (t[3] * 0.5f - t[2]) * (V7_DYN_PRESSURE_PCT / 100.f);
    adj += std::clamp(netPressure, -30.f, 25.f);
    return int(std::lround(std::clamp(adj, -180.f, 120.f)));
}

inline void inputVector(const Accumulator& acc, int side, float* input, float* tactical = nullptr) {
    const int view = side == 1 ? 0 : 1;
    // 2 x 96 lanes: divide by BoardScale then clamp to +-3. Both are elementwise,
    // so 8 lanes at a time gives bit-identical results (div_ps, then min/max in the
    // same order std::clamp applies).
#ifdef __AVX2__
    {
        const __m256 scale = _mm256_set1_ps(BoardScale);
        const __m256 hi = _mm256_set1_ps(3.f), lo = _mm256_set1_ps(-3.f);
        for (int v = 0; v < 2; ++v) {
            const int32_t* src = acc.board[view ^ v];
            float* dst = input + v * AccWidth;
            for (int j = 0; j < AccWidth; j += 8) {
                __m256i raw = _mm256_load_si256(reinterpret_cast<const __m256i*>(src + j));
                __m256 x = _mm256_div_ps(_mm256_cvtepi32_ps(raw), scale);
                x = _mm256_min_ps(x, hi);
                x = _mm256_max_ps(x, lo);
                _mm256_store_ps(dst + j, x);
            }
        }
    }
#else
    for (int v = 0; v < 2; ++v) for (int j = 0; j < AccWidth; ++j)
        input[v * AccWidth + j] = std::clamp(acc.board[view ^ v][j] / BoardScale, -3.f, 3.f);
#endif
    for (int j = 0; j < ProductWidth; ++j)
        input[2 * AccWidth + j] = input[j] * input[AccWidth + SharedWidth + PalaceWidth + j] / 3.f;
    #ifndef V6_BENCH_NO_GEOM
    v3next3::geometry(acc.geo[view], input + GeoOffset);
#if defined(V7_DYNAMIC_EVAL) || defined(V9_DYN_TREE)
    lineGeometry(acc, side, input + GeoOffset + 96, tactical);
#elif defined(V31_PREDICT_SHADOW)
    lineGeometry(acc, side, input + GeoOffset + 96, v31uni::armed ? tactical : nullptr);
#else
    lineGeometry(acc, side, input + GeoOffset + 96);
#endif
#endif
#ifdef V5_EXTENDED_GEOMETRY
    // Extended lanes, normalised with the exact statistics the exporter used. The header
    // is generated from the same measurement file, so training and search cannot drift
    // apart - storing one scale in the data and applying another at runtime silently fed
    // the network inputs ~150x larger than it trained on for low-variance lanes.
    if (ExtendedGeoWidth > 0) {
        v5geometry::extendedGeometry(acc.squares, side, input + GeoOffset + BaseGeoWidth);
        for (int j = 0; j < ExtendedGeoWidth; ++j)
            input[GeoOffset + BaseGeoWidth + j] =
                std::clamp((input[GeoOffset + BaseGeoWidth + j] - v7geometry::Mean[j])
                           * v7geometry::InvDev[j], -6.f, 6.f);
    }
#endif
    // 160 geometry lanes: subtract the training mean, scale by the inverse deviation,
    // clamp to +-6. Also elementwise and independent, so vectorise in place.
#ifdef __AVX2__
#ifndef V6_BENCH_NO_GEOM
    {
        const __m256 hi = _mm256_set1_ps(6.f), lo = _mm256_set1_ps(-6.f);
        float* dst = input + GeoOffset;
        for (int j = 0; j < BaseGeoWidth; j += 8) {
            const __m256 mean = _mm256_load_ps(v6compactweights::Mean + j);
            const __m256 invdev = _mm256_load_ps(v6compactweights::InvDev + j);
            __m256 x = _mm256_sub_ps(_mm256_load_ps(dst + j), mean);
            x = _mm256_mul_ps(x, invdev);
            x = _mm256_min_ps(x, hi);
            x = _mm256_max_ps(x, lo);
            _mm256_store_ps(dst + j, x);
        }
    }
#endif
#else
    for (int j = 0; j < BaseGeoWidth; ++j)
        input[GeoOffset + j] = std::clamp((input[GeoOffset + j] - v6compactweights::Mean[j])
                                         * v6compactweights::InvDev[j], -6.f, 6.f);
#endif
}

struct DenseBanks {
    alignas(32) int16_t main[HeadWidth / 2][MainWidth * 2];
    alignas(32) int16_t geometry[GeoWidth / 2][GeoHidden * 2];
    DenseBanks() {
        for (int j = 0; j < MainWidth; ++j) {
            int64_t bound = 0;
            for (int i = 0; i < HeadWidth; ++i) {
                const int value = std::lround(v6compactweights::Dense[j][i] * DenseScale);
                if (std::abs(value) > 32767) std::abort();
                main[i / 2][j * 2 + i % 2] = value;
                // inputVector clamps lanes [0, GeoOffset) (board embeddings + products) to +-3 and
                // only the geometry lanes [GeoOffset, HeadWidth) to +-6, so a uniform +-6 worst case
                // over-estimates 272 of the lanes by 2x.  V6.3 (headWidth 432) tripped it on row 29
                // by 0.14% while the true worst case sits at 57.7% of INT32_MAX.
                const int laneMax = (i < GeoOffset) ? int(InputScale * 3) : int(InputScale * 6);
                bound += int64_t(std::abs(value)) * laneMax;
            }
            if (bound > INT32_MAX) std::abort();
        }
        for (int j = 0; j < GeoHidden; ++j) {
            int64_t bound = 0;
            for (int i = 0; i < GeoWidth; ++i) {
                const int value = std::lround(v6compactweights::GeoDense[j][i] * DenseScale);
                if (std::abs(value) > 32767) std::abort();
                geometry[i / 2][j * 2 + i % 2] = value;
                bound += int64_t(std::abs(value)) * int(InputScale * 6);
            }
            if (bound > INT32_MAX) std::abort();
        }
    }
};
inline const DenseBanks denseBanks;

inline int scoreReference(const Accumulator& acc, int side) {
    float input[HeadWidth]; inputVector(acc, side, input);
    const int view = side == 1 ? 0 : 1;
    const float phase = v3next3::phase(acc.geo[view]) + .5f;
    float value = v3next3::prior(acc.geo[view]) + (1.f - phase) * v6compactweights::OpenBias
                  + phase * v6compactweights::EndBias;
    for (int j = 0; j < HiddenWidth; ++j) {
        int64_t accumulator = 0;
        if (j < MainWidth) {
            for (int i = 0; i < HeadWidth; ++i) {
                const int q = int(std::nearbyint(input[i] * InputScale));
                accumulator += int64_t(q) * denseBanks.main[i / 2][j * 2 + i % 2];
            }
        } else {
            for (int i = 0; i < GeoWidth; ++i) {
                const int q = int(std::nearbyint(input[GeoOffset + i] * InputScale));
                accumulator += int64_t(q) * denseBanks.geometry[i / 2][(j - MainWidth) * 2 + i % 2];
            }
        }
        const float sum = v6compactweights::Hidden[j] + accumulator / (InputScale * DenseScale);
        const float h = std::clamp(sum, 0.f, 8.f);
        value += h * h / 4.f * ((1.f - phase) * v6compactweights::Open[j] + phase * v6compactweights::End[j]);
    }
    return std::lround(std::clamp(value * 400.f, -12000.f, 12000.f));
}

inline void activations(const Accumulator& acc, int side, float* hidden) {
    alignas(32) float input[HeadWidth]; inputVector(acc, side, input);
    alignas(32) int16_t quantized[HeadWidth];
    for (int i = 0; i < HeadWidth; i += 16) {
        const __m256 scale = _mm256_set1_ps(InputScale);
        const __m256i lo = _mm256_cvtps_epi32(_mm256_mul_ps(_mm256_load_ps(input + i), scale));
        const __m256i hi = _mm256_cvtps_epi32(_mm256_mul_ps(_mm256_load_ps(input + i + 8), scale));
        _mm256_store_si256(reinterpret_cast<__m256i*>(quantized + i),
            _mm256_permute4x64_epi64(_mm256_packs_epi32(lo, hi), 0xd8));
    }
    __m256i main[MainWidth / 8], geometry[GeoHidden / 8];
    for (auto& x : main) x = _mm256_setzero_si256();
    for (auto& x : geometry) x = _mm256_setzero_si256();
    for (int p = 0; p < HeadWidth / 2; ++p) {
        const uint32_t packed = uint16_t(quantized[2 * p]) | (uint32_t(uint16_t(quantized[2 * p + 1])) << 16);
        if (!packed) continue;
        const __m256i x = _mm256_set1_epi32(packed);
        for (int j = 0; j < MainWidth / 8; ++j)
            main[j] = _mm256_add_epi32(main[j], _mm256_madd_epi16(x,
                _mm256_load_si256(reinterpret_cast<const __m256i*>(denseBanks.main[p] + j * 16))));
    }
    for (int p = 0; p < GeoWidth / 2; ++p) {
        const int i = GeoOffset + 2 * p;
        const uint32_t packed = uint16_t(quantized[i]) | (uint32_t(uint16_t(quantized[i + 1])) << 16);
        if (!packed) continue;
        const __m256i x = _mm256_set1_epi32(packed);
        for (int j = 0; j < GeoHidden / 8; ++j)
            geometry[j] = _mm256_add_epi32(geometry[j], _mm256_madd_epi16(x,
                _mm256_load_si256(reinterpret_cast<const __m256i*>(denseBanks.geometry[p] + j * 16))));
    }
    alignas(32) int32_t sums[HiddenWidth];
    for (int j = 0; j < MainWidth / 8; ++j)
        _mm256_store_si256(reinterpret_cast<__m256i*>(sums + j * 8), main[j]);
    for (int j = 0; j < GeoHidden / 8; ++j)
        _mm256_store_si256(reinterpret_cast<__m256i*>(sums + MainWidth + j * 8), geometry[j]);
    for (int j = 0; j < HiddenWidth; ++j) {
        const float h = std::clamp(v6compactweights::Hidden[j] + sums[j] / (InputScale * DenseScale), 0.f, 8.f);
        hidden[j] = h * h / 4.f;
    }
}

inline int sparseExpertFor(const int8_t* squares, int side) {
    int pieces = 0, major = 0, pawns = 0, mat = 0;
    static constexpr int matValue[8] = {0, 0, 2, 2, 4, 9, 4, 1}; // K A E H R C P
    for (int s = 0; s < 90; ++s) {
        const int p = squares[s];
        if (!p) continue;
        ++pieces;
        const int a = p < 0 ? -p : p;
        mat += p > 0 ? matValue[a] : -matValue[a];
        if (a >= 4 && a <= 6) ++major;
        else if (a == 7) ++pawns;
    }
    static constexpr int pieceThresholds[7] = {10, 15, 20, 24, 27, 29, 30};
    int bucket = 7;
    for (int i = 0; i < 7; ++i) if (pieces <= pieceThresholds[i]) { bucket = i; break; }
    static constexpr int majorThresholds[8] = {2, 4, 6, 8, 10, 11, 99, 99};
    static constexpr int pawnThresholds[8] = {99, 99, 99, 99, 99, 99, 9, 10};
    int sub = 0;
    if constexpr (v6sparseweights::SparseExperts == 32 || v6sparseweights::SparseExperts == 64
                  || v6sparseweights::SparseExperts == 128) {
        // V3-flash/V3-pro: 3-level sparse planning tree, 8 piece buckets x 4 material leaves.
        static constexpr int subThresholds[6][3] = {
            {1, 2, 3}, {3, 4, 5}, {5, 6, 7}, {7, 8, 9}, {8, 10, 11}, {10, 11, 12}};
        if (bucket <= 5) {
            const int* t = subThresholds[bucket];
            sub = (major >= t[0]) + (major >= t[1]) + (major >= t[2]);
        } else if (bucket == 6) {
            // pawns<=8:0, pawns==9:1, pawns==10 && major<=10:2, pawns==10 && major>=11:3
            sub = pawns <= 8 ? 0 : (pawns == 9 ? 1 : (major <= 10 ? 2 : 3));
        } else {
            // Joint distribution: major<=11 ->0; major12 & pawns9 ->1;
            // major12 & pawns10 & pieces31 ->2; pieces32 ->3.
            sub = major <= 11 ? 0 : (pawns <= 9 ? 1 : (pieces <= 31 ? 2 : 3));
        }
        int leaf = bucket * 4 + sub;
        if constexpr (v6sparseweights::SparseExperts == 64 || v6sparseweights::SparseExperts == 128)
            leaf = leaf * 2 + (side < 0 ? 1 : 0);
        if constexpr (v6sparseweights::SparseExperts == 128) {
            // V3-pro: split by balanced/lopsided side-relative material state.
            const int rel = side > 0 ? mat : -mat;
            leaf = leaf * 2 + (rel >= 3 || rel <= -3 ? 1 : 0);
        }
        return leaf;
    } else {
        if (bucket <= 5) {
            if (major >= majorThresholds[bucket]) sub = 1;
        } else {
            if (pawns >= pawnThresholds[bucket]) sub = 1;
        }
        return bucket * 2 + sub;
    }
}

constexpr int SparseMainW = v6sparseweights::SparseMainW;
constexpr int SparseGeoW = v6sparseweights::SparseGeoW;
constexpr int SparseHiddenW = v6sparseweights::SparseHidden;
#ifdef __AVX512BW__
constexpr int SparseVec = 16;
#else
constexpr int SparseVec = 8;
#endif
constexpr int PaddedSparseMainW = ((SparseMainW + SparseVec - 1) / SparseVec) * SparseVec;
constexpr int PaddedSparseGeoW = ((SparseGeoW + SparseVec - 1) / SparseVec) * SparseVec;
constexpr int PaddedSparseHiddenW = PaddedSparseMainW + PaddedSparseGeoW;

// SIMD-ready packed copy of the sparse experts. Each 16-int16 (AVX2: 8 units) or
// 32-int16 (AVX-512BW: 16 units) row segment holds hidden units x 2 input lanes,
// exactly the layout expected by madd_epi16. Padding hidden lanes are zero.
struct SparsePackedExpert {
    alignas(64) int16_t main[HeadWidth / 2][PaddedSparseMainW * 2]{};
    alignas(64) int16_t geo[GeoWidth / 2][PaddedSparseGeoW * 2]{};
    float hidden[SparseHiddenW]{};
    float open[SparseHiddenW]{};
    float end[SparseHiddenW]{};
    float openBias = 0.f, endBias = 0.f;
};

struct SparsePackedBanks {
    SparsePackedExpert expert[v6sparseweights::SparseExperts];
    SparsePackedBanks() {
        for (int e = 0; e < v6sparseweights::SparseExperts; ++e) {
            auto& dst = expert[e];
            for (int j = 0; j < SparseMainW; ++j)
                for (int i = 0; i < HeadWidth; ++i)
                    dst.main[i / 2][j * 2 + i % 2] = v6sparseweights::ExpertMain[e][i * SparseMainW + j];
            for (int j = 0; j < SparseGeoW; ++j)
                for (int i = 0; i < GeoWidth; ++i)
                    dst.geo[i / 2][j * 2 + i % 2] = v6sparseweights::ExpertGeo[e][i * SparseGeoW + j];
            for (int j = 0; j < SparseHiddenW; ++j) {
                dst.hidden[j] = v6sparseweights::ExpertHidden[e][j];
                dst.open[j] = v6sparseweights::ExpertOpen[e][j];
                dst.end[j] = v6sparseweights::ExpertEnd[e][j];
            }
            dst.openBias = v6sparseweights::ExpertOpenBias[e];
            dst.endBias = v6sparseweights::ExpertEndBias[e];
        }
    }
};
inline const SparsePackedBanks sparsePacked;

#ifdef V6_SPARSE_HAS_MLP
inline float applySparseMlp(const float* h2, int expert) {
    constexpr int M = v6sparseweights::SparseMlp;
    float out = v6sparseweights::ExpertMlp2B[expert];
    for (int k = 0; k < M; ++k) {
        float s = v6sparseweights::ExpertMlp1B[expert][k];
        const float* row = &v6sparseweights::ExpertMlp1[expert][k * SparseHiddenW];
        for (int j = 0; j < SparseHiddenW; ++j) s += row[j] * h2[j];
        const float mid = std::clamp(s, 0.f, 8.f);
        out += v6sparseweights::ExpertMlp2W[expert][k] * (mid * mid / 4.f);
    }
    return out;
}
#endif

#if defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
inline bool collectSearchHidden(const float* tactical) {
    static_assert(SparseHiddenW == 460, "V3.1 search heads require the V3-pro hidden width");
    bool enabled = false;
#ifdef V31_PLAN
    enabled = v31plan::armed;
#endif
#ifdef V31_PREDICT_SHADOW
    if (v31uni::armed)
        enabled |= v31uni::tacticalTrigger(tactical) || v31uni::forceProbe;
#else
    (void)tactical;
#endif
    return enabled;
}

// IMPORTANT (verified against prepare_v7_geometry.cpp:62-64 and train_v31_plan_v3_pairwise.py:110-113):
// The plan/unified heads were trained on the ALREADY-v6-standardized geometry (rows["geometry"]
// = clamp((raw-Mean)*InvDev, +-6)), and their MU_G/SD_G are statistics OF that standardized vector
// (median MU~0.015, SD~0.98; constant padding lanes are -0.152709 with SD floor 2e-6).
// Therefore `geometry` passed here MUST be the standardized inputVector lanes (input + GeoOffset),
// NOT unstandardized raw geometry (passing raw 0 on padding lanes into (x-MU)/SD injects +76354 impulses!).
inline thread_local float lastPlanGeoForDebug[162] = {0};

inline void finishSearchHeads(const float* hh, const float* geometry, float prior, float phase) {
#ifdef V31_PLAN
    if (v31plan::armed) {
        float graw[162];
        std::copy_n(geometry, 160, graw);
        graw[160] = prior;
        graw[161] = phase;
        std::copy_n(graw, 162, lastPlanGeoForDebug);
        v31plan::eval(hh, graw, v31plan::lastOut);
        v31plan::ready = true;
    }
#endif
#ifdef V31_PREDICT_SHADOW
    if (v31uni::armed) v31uni::predict(hh, geometry, prior, phase);
#endif
}
#endif

inline int scoreScalarSparse(const Accumulator& acc, int side, const int16_t* quantized,
                             const float* input, int expert, const float* tactical) {
    int64_t sums[SparseHiddenW] = {};
    const int16_t* main = v6sparseweights::ExpertMain[expert];
    for (int p = 0; p < HeadWidth; ++p) {
        const int q = quantized[p];
        if (!q) continue;
        const int16_t* row = main + p * SparseMainW;
        for (int j = 0; j < SparseMainW; ++j) sums[j] += int64_t(q) * row[j];
    }
    const int16_t* geo = v6sparseweights::ExpertGeo[expert];
    for (int p = 0; p < GeoWidth; ++p) {
        const int q = quantized[GeoOffset + p];
        if (!q) continue;
        const int16_t* row = geo + p * SparseGeoW;
        for (int j = 0; j < SparseGeoW; ++j) sums[SparseMainW + j] += int64_t(q) * row[j];
    }
    const int view = side == 1 ? 0 : 1;
    const float phase = v3next3::phase(acc.geo[view]) + .5f;
    float value = v3next3::prior(acc.geo[view])
                  + (1.f - phase) * v6sparseweights::ExpertOpenBias[expert]
                  + phase * v6sparseweights::ExpertEndBias[expert];
#if defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
    const bool collect = collectSearchHidden(tactical);
#endif
#if defined(V6_SPARSE_HAS_MLP) || defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
    float h2[SparseHiddenW];
#endif
    for (int j = 0; j < SparseHiddenW; ++j) {
        const float sum = v6sparseweights::ExpertHidden[expert][j] + sums[j] / (InputScale * DenseScale);
        const float h = std::clamp(sum, 0.f, 8.f);
        const float hh = h * h / 4.f;
#ifdef V6_SPARSE_HAS_MLP
        h2[j] = hh;
#elif defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
        if (collect) h2[j] = hh;
#endif
        value += hh * ((1.f - phase) * v6sparseweights::ExpertOpen[expert][j]
                       + phase * v6sparseweights::ExpertEnd[expert][j]);
    }
#ifdef V6_SPARSE_HAS_MLP
    value += applySparseMlp(h2, expert);
#endif
#ifdef V6_LONG_JUMP
    {
        float g = v6sparseweights::ExpertJumpGateB[expert];
        float s = v6sparseweights::ExpertJumpSkipB[expert];
        for (int p = 0; p < HeadWidth; ++p) {
            g += v6sparseweights::ExpertJumpGateW[expert][p] * input[p];
            s += v6sparseweights::ExpertJumpSkipW[expert][p] * input[p];
        }
        const float gate = 1.f / (1.f + std::exp(-g));
        value += gate * s;
    }
#endif
#if defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
    if (collect) finishSearchHeads(h2, input + GeoOffset, v3next3::prior(acc.geo[view]), phase);
#endif
    return std::lround(std::clamp(value * 400.f, -12000.f, 12000.f));
}

#ifdef V6_LONG_JUMP
inline float longJumpValue(int expert, const float* input) {
    const float* gw = v6sparseweights::ExpertJumpGateW[expert];
    const float* sw = v6sparseweights::ExpertJumpSkipW[expert];
    float g = v6sparseweights::ExpertJumpGateB[expert];
    float s = v6sparseweights::ExpertJumpSkipB[expert];
#ifdef __AVX2__
    __m256 ga = _mm256_setzero_ps(), sa = _mm256_setzero_ps();
    for (int p = 0; p < HeadWidth; p += 8) {
        const __m256 x = _mm256_loadu_ps(input + p);
        ga = _mm256_fmadd_ps(_mm256_loadu_ps(gw + p), x, ga);
        sa = _mm256_fmadd_ps(_mm256_loadu_ps(sw + p), x, sa);
    }
    alignas(32) float gv[8], sv[8];
    _mm256_store_ps(gv, ga);
    _mm256_store_ps(sv, sa);
    for (int j = 0; j < 8; ++j) { g += gv[j]; s += sv[j]; }
#else
    for (int p = 0; p < HeadWidth; ++p) {
        g += gw[p] * input[p];
        s += sw[p] * input[p];
    }
#endif
    const float gate = 1.f / (1.f + std::exp(-g));
    return gate * s;
}
#endif

#if defined(__GNUC__)
__attribute__((noinline,noclone))
#endif
inline int score(const Accumulator& acc, int side) {
#ifdef V6_BENCH_NOEVAL
    (void)side;
    return int(acc.board[0][0] & 1023);
#else
    alignas(64) float input[HeadWidth];
    alignas(32) float tactical[24]{};
    inputVector(acc, side, input, tactical);
#ifdef V9_DYN_TREE
    const int dynamicCp = v9dyntree::adjust(tactical);
#elif defined(V7_DYNAMIC_EVAL)
    const int dynamicCp = dynamicTacticalAdjustment(tactical);
#else
    const int dynamicCp = 0;
#endif
#ifdef V6_BENCH_INPUT_ONLY
    return int(input[0] * 100.f);
#endif
    alignas(64) int16_t quantized[HeadWidth];
    const int expert = sparseExpertFor(acc.squares, side);
#if defined(__AVX512BW__) && defined(__AVX512F__)
    for (int i = 0; i < HeadWidth; i += 16) {
        const __m512 scale = _mm512_set1_ps(InputScale);
        const __m512i v = _mm512_cvtps_epi32(_mm512_mul_ps(_mm512_load_ps(input + i), scale));
        _mm256_store_si256(reinterpret_cast<__m256i*>(quantized + i), _mm512_cvtsepi32_epi16(v));
    }
    const auto& pk = sparsePacked.expert[expert];
    __m512i mainAcc[PaddedSparseMainW / 16];
    __m512i geoAcc[PaddedSparseGeoW / 16];
    for (auto& x : mainAcc) x = _mm512_setzero_si512();
    for (auto& x : geoAcc) x = _mm512_setzero_si512();
    for (int p = 0; p < HeadWidth / 2; ++p) {
        const uint32_t packed = uint16_t(quantized[2 * p]) |
                                (uint32_t(uint16_t(quantized[2 * p + 1])) << 16);
        if (!packed) continue;
        const __m512i x = _mm512_set1_epi32(int(packed));
        for (int j = 0; j < PaddedSparseMainW / 16; ++j) {
#ifdef __AVX512VNNI__
            mainAcc[j] = _mm512_dpwssd_epi32(mainAcc[j], x,
                _mm512_load_si512(reinterpret_cast<const void*>(pk.main[p] + j * 32)));
#else
            mainAcc[j] = _mm512_add_epi32(mainAcc[j], _mm512_madd_epi16(x,
                _mm512_load_si512(reinterpret_cast<const void*>(pk.main[p] + j * 32))));
#endif
        }
    }
    for (int p = 0; p < GeoWidth / 2; ++p) {
        const int i = GeoOffset + 2 * p;
        const uint32_t packed = uint16_t(quantized[i]) |
                                (uint32_t(uint16_t(quantized[i + 1])) << 16);
        if (!packed) continue;
        const __m512i x = _mm512_set1_epi32(int(packed));
        for (int j = 0; j < PaddedSparseGeoW / 16; ++j) {
#ifdef __AVX512VNNI__
            geoAcc[j] = _mm512_dpwssd_epi32(geoAcc[j], x,
                _mm512_load_si512(reinterpret_cast<const void*>(pk.geo[p] + j * 32)));
#else
            geoAcc[j] = _mm512_add_epi32(geoAcc[j], _mm512_madd_epi16(x,
                _mm512_load_si512(reinterpret_cast<const void*>(pk.geo[p] + j * 32))));
#endif
        }
    }
    alignas(64) int32_t sums[PaddedSparseHiddenW];
    for (int j = 0; j < PaddedSparseMainW / 16; ++j)
        _mm512_store_si512(reinterpret_cast<void*>(sums + j * 16), mainAcc[j]);
    for (int j = 0; j < PaddedSparseGeoW / 16; ++j)
        _mm512_store_si512(reinterpret_cast<void*>(sums + PaddedSparseMainW + j * 16), geoAcc[j]);
    const int view = side == 1 ? 0 : 1;
    const float phase = v3next3::phase(acc.geo[view]) + .5f;
    float value = v3next3::prior(acc.geo[view])
                  + (1.f - phase) * pk.openBias + phase * pk.endBias;
#if defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
    const bool collect = collectSearchHidden(tactical);
#endif
#if defined(V6_SPARSE_HAS_MLP) || defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
    float h2[SparseHiddenW];
#endif
    for (int j = 0; j < SparseHiddenW; ++j) {
        const int32_t s = j < SparseMainW ? sums[j] : sums[PaddedSparseMainW + (j - SparseMainW)];
        const float sum = pk.hidden[j] + s / (InputScale * DenseScale);
        const float h = std::clamp(sum, 0.f, 8.f);
        const float hh = h * h / 4.f;
#ifdef V6_SPARSE_HAS_MLP
        h2[j] = hh;
#elif defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
        if (collect) h2[j] = hh;
#endif
        value += hh * ((1.f - phase) * pk.open[j] + phase * pk.end[j]);
    }
#ifdef V6_SPARSE_HAS_MLP
    value += applySparseMlp(h2, expert);
#endif
#if defined(V6_LONG_JUMP) && !defined(V6_BENCH_NO_JUMP)
    value += longJumpValue(expert, input);
#endif
#if defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
    if (collect) finishSearchHeads(h2, input + GeoOffset, v3next3::prior(acc.geo[view]), phase);
#endif
    return std::lround(std::clamp(value * 400.f, -12000.f, 12000.f)) + dynamicCp;
#elif defined(__AVX2__)
    for (int i = 0; i < HeadWidth; i += 16) {
        const __m256 scale = _mm256_set1_ps(InputScale);
        const __m256i lo = _mm256_cvtps_epi32(_mm256_mul_ps(_mm256_load_ps(input + i), scale));
        const __m256i hi = _mm256_cvtps_epi32(_mm256_mul_ps(_mm256_load_ps(input + i + 8), scale));
        _mm256_store_si256(reinterpret_cast<__m256i*>(quantized + i),
            _mm256_permute4x64_epi64(_mm256_packs_epi32(lo, hi), 0xd8));
    }
    const auto& pk = sparsePacked.expert[expert];
    __m256i mainAcc[PaddedSparseMainW / 8];
    __m256i geoAcc[PaddedSparseGeoW / 8];
    for (auto& x : mainAcc) x = _mm256_setzero_si256();
    for (auto& x : geoAcc) x = _mm256_setzero_si256();
    for (int p = 0; p < HeadWidth / 2; ++p) {
        const uint32_t packed = uint16_t(quantized[2 * p]) |
                                (uint32_t(uint16_t(quantized[2 * p + 1])) << 16);
        if (!packed) continue;
        const __m256i x = _mm256_set1_epi32(packed);
        for (int j = 0; j < PaddedSparseMainW / 8; ++j) {
            mainAcc[j] = _mm256_add_epi32(mainAcc[j], _mm256_madd_epi16(x,
                _mm256_load_si256(reinterpret_cast<const __m256i*>(pk.main[p] + j * 16))));
        }
    }
    for (int p = 0; p < GeoWidth / 2; ++p) {
        const int i = GeoOffset + 2 * p;
        const uint32_t packed = uint16_t(quantized[i]) |
                                (uint32_t(uint16_t(quantized[i + 1])) << 16);
        if (!packed) continue;
        const __m256i x = _mm256_set1_epi32(packed);
        for (int j = 0; j < PaddedSparseGeoW / 8; ++j) {
            geoAcc[j] = _mm256_add_epi32(geoAcc[j], _mm256_madd_epi16(x,
                _mm256_load_si256(reinterpret_cast<const __m256i*>(pk.geo[p] + j * 16))));
        }
    }
    alignas(32) int32_t sums[PaddedSparseHiddenW];
    for (int j = 0; j < PaddedSparseMainW / 8; ++j)
        _mm256_store_si256(reinterpret_cast<__m256i*>(sums + j * 8), mainAcc[j]);
    for (int j = 0; j < PaddedSparseGeoW / 8; ++j)
        _mm256_store_si256(reinterpret_cast<__m256i*>(sums + PaddedSparseMainW + j * 8), geoAcc[j]);
    const int view = side == 1 ? 0 : 1;
    const float phase = v3next3::phase(acc.geo[view]) + .5f;
    float value = v3next3::prior(acc.geo[view])
                  + (1.f - phase) * pk.openBias + phase * pk.endBias;
#if defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
    const bool collect = collectSearchHidden(tactical);
#endif
#if defined(V6_SPARSE_HAS_MLP) || defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
    float h2[SparseHiddenW];
#endif
    for (int j = 0; j < SparseHiddenW; ++j) {
        const int32_t s = j < SparseMainW ? sums[j] : sums[PaddedSparseMainW + (j - SparseMainW)];
        const float sum = pk.hidden[j] + s / (InputScale * DenseScale);
        const float h = std::clamp(sum, 0.f, 8.f);
        const float hh = h * h / 4.f;
#ifdef V6_SPARSE_HAS_MLP
        h2[j] = hh;
#elif defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
        if (collect) h2[j] = hh;
#endif
        value += hh * ((1.f - phase) * pk.open[j] + phase * pk.end[j]);
    }
#ifdef V6_SPARSE_HAS_MLP
    value += applySparseMlp(h2, expert);
#endif
#ifdef V6_LONG_JUMP
    value += longJumpValue(expert, input);
#endif
#if defined(V31_PLAN) || defined(V31_PREDICT_SHADOW)
    if (collect) finishSearchHeads(h2, input + GeoOffset, v3next3::prior(acc.geo[view]), phase);
#endif
    return std::lround(std::clamp(value * 400.f, -12000.f, 12000.f)) + dynamicCp;
#else
    for (int i = 0; i < HeadWidth; ++i)
        quantized[i] = int16_t(std::nearbyint(input[i] * InputScale));
    return scoreScalarSparse(acc, side, quantized, input, expert, tactical) + dynamicCp;
#endif
#endif
}
}
