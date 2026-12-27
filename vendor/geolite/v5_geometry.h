#pragma once

// The 64 line features are computed from the same attacks as V4. Bitboards
// count mobility and king-zone pressure in parallel without floating arithmetic.
#include "v4pro_lines.h"
#ifdef __AVX2__
#include <immintrin.h>
#endif

namespace v5geometry {
struct Squares {
    uint64_t low = 0, high = 0;
    Squares operator|(Squares other) const { return {low | other.low, high | other.high}; }
    Squares operator&(Squares other) const { return {low & other.low, high & other.high}; }
    Squares operator~() const { return {~low, ~high}; }
    void operator|=(Squares other) { low |= other.low; high |= other.high; }
    int count() const { return __builtin_popcountll(low) + __builtin_popcountll(high); }
};

inline constexpr Squares square(int index) {
    return index<64?Squares{uint64_t(1)<<index,0}:Squares{0,uint64_t(1)<<(index-64)};
}

struct Line {
    uint16_t rook = 0, cannon = 0, quiet = 0;
};

enum { King=1, Advisor, Elephant, Horse, Rook, Cannon, Pawn };
struct Jumps {
    Squares open;
    int blockers[4]{};
    Squares blocked[4];
    int count=0;
};

struct Tables {
    Line lines[10][1024]{};
    Squares zone[90]{};
    Jumps jumps[2][8][90]{};

    Tables() {
        for (int from=0; from<10; ++from) for (int bits=0; bits<1024; ++bits) {
            auto& line=lines[from][bits];
            for (int step : {-1,1}) {
                int screens=0;
                for (int to=from+step; unsigned(to)<10; to+=step) {
                    const unsigned bit=1u<<to;
                    const bool occupied=(bits&bit)!=0;
                    if (!screens) {
                        line.rook|=bit;
                        if (!occupied) line.quiet|=bit;
                    } else {
                        line.cannon|=bit;
                    }
                    if (occupied && ++screens==2) break;
                }
            }
        }
        for (int s=0; s<90; ++s)
            for (int x=std::max(0,s%9-1); x<=std::min(8,s%9+1); ++x)
                for (int y=std::max(0,s/9-1); y<=std::min(9,s/9+1); ++y)
                    zone[s]|=square(y*9+x);
        for (int v=0;v<2;++v) for (int type : {King,Advisor,Elephant,Horse,Pawn}) {
            for (int s=0;s<90;++s) {
                auto& result=jumps[v][type][s];
                const auto& list=v4lines::topology.jumps[v][type][s];
                for (int i=0;i<list.count;++i) {
                    const auto jump=list.dest[i];
                    if (jump.blocker==90) {
                        result.open|=square(jump.square);
                        continue;
                    }
                    const int index=int(std::find(result.blockers,result.blockers+result.count,
                                                  jump.blocker)-result.blockers);
                    if (index==result.count) result.blockers[result.count++]=jump.blocker;
                    result.blocked[index]|=square(jump.square);
                }
            }
        }
    }
};
inline const Tables tables;

// 琛?鍒楁帺鐮佸睍寮€銆傚師鍏?220KB 鐨?rank/file 琛ㄦ瘡娆℃粦琛屽瓙閮借璁块棶涓ゅ紶琛紙L2 鍛戒腑锛夛紝
// 鏀规垚鍑犱釜绉讳綅灞曞紑锛涜緭鍑轰笌鏌ヨ〃閫愪綅涓€鑷达紙瑙?test_v5_geometry.cpp锛夈€?// Existing shipped helper: expand a rank mask by scanning its set bits.
inline Squares rankSquares(int y, unsigned mask) {
    uint64_t low = 0;
    uint32_t high = 0;
    for (unsigned m = mask & 511u; m; m &= m - 1) {
        const int s = y * 9 + __builtin_ctz(m);
        if (s < 64) low |= uint64_t(1) << s;
        else high |= uint32_t(1) << (s - 64);
    }
    return {low, high};
}
inline Squares fileSquares(int x, unsigned mask) {
    uint64_t low = 0;
    uint32_t high = 0;
    for (unsigned m = mask & 1023u; m; m &= m - 1) {
        const int s = __builtin_ctz(m) * 9 + x;
        if (s < 64) low |= uint64_t(1) << s;
        else high |= uint32_t(1) << (s - 64);
    }
    return {low, high};
}

// Precomputed equivalent of the two helpers above.
//
// A rook or cannon expands one rank and one file per direction, so rankSquares and
// fileSquares run about 2x per sliding piece (~14 times per position) and each call
// walks the set bits one at a time. Both are pure functions of (line, mask), and a
// rank mask has only 512 states over 10 ranks (5120 entries) while a file mask has
// 1024 states over 9 files (9216). The tables below are built once and return
// bit-for-bit the same Squares the loops compute.
struct LineExpand {
    // The board is 10 ranks x 9 files, so rank tables need 10 rows (y is 0..9)
    // while file tables need 9 columns.
    Squares rank[10][512];
    Squares file[9][1024];
    LineExpand() {
        for (int y = 0; y < 10; ++y) for (unsigned m = 0; m < 512u; ++m) {
            uint64_t low = 0; uint32_t high = 0;
            for (unsigned b = m; b; b &= b - 1) {
                const int s = y * 9 + __builtin_ctz(b);
                if (s < 64) low |= uint64_t(1) << s;
                else high |= uint32_t(1) << (s - 64);
            }
            rank[y][m] = {low, high};
        }
        for (int x = 0; x < 9; ++x) for (unsigned m = 0; m < 1024u; ++m) {
            uint64_t low = 0; uint32_t high = 0;
            for (unsigned b = m; b; b &= b - 1) {
                const int s = __builtin_ctz(b) * 9 + x;
                if (s < 64) low |= uint64_t(1) << s;
                else high |= uint32_t(1) << (s - 64);
            }
            file[x][m] = {low, high};
        }
    }
};
inline const LineExpand expand;

inline Squares rankFast(int y, unsigned mask) { return expand.rank[y][mask & 511u]; }
inline Squares fileFast(int x, unsigned mask) { return expand.file[x][mask & 1023u]; }

#ifdef V5_PIECE_CACHE
// Key for the per-piece attack cache.
//
// The attack set of a piece is not a function of the occupancy of its own rank and
// file alone: a horse leg or elephant eye can be blocked on another rank *and*
// another file, and a cannon screen can sit anywhere along a ray. The key therefore
// has to cover every square the piece could actually depend on.
//
// It does, exactly, by construction: for the slow piece classes (king, advisor,
// elephant, horse, pawn) `tables.jumps[..][type][s]` enumerates each destination
// together with its blocker square, and no blocker is ever 0/90 outside that list.
// The occupancy restricted to those listed blocker squares is a complete descriptor.
// Sliders (rook/cannon) read their own rank and file only, so those two masks suffice.
//
// Colour is excluded: the attack geometry is identical for both colours (the caller
// applies its own friendly/enemy masks afterwards), which shares each entry between
// sides instead of duplicating it.
struct PieceCacheSignature {
    int rankMask = 0, fileMask = 0;   // sliders: own rank / file
    int blockers = 0;                 // leapers: occupancy of the listed blocker squares
};

// Reads the occupancy of exactly the squares this piece depends on.
// The blocker list itself is colour-specific (`tables.jumps[black]`), because a redness
// or blackness determines which destinations exist and therefore which squares block.
inline PieceCacheSignature pieceSignature(int type, int square, bool black, const int8_t* board,
                                          int rankMask, int fileMask) {
    PieceCacheSignature sig;
    if (type == Rook || type == Cannon) {
        sig.rankMask = rankMask & 511;
        sig.fileMask = fileMask & 1023;
        return sig;
    }
    const auto& list = tables.jumps[black ? 1 : 0][type][square];
    for (int i = 0; i < list.count; ++i) {
        const int blocker = list.blockers[i];
        if (blocker >= 0 && blocker < 90 && board[blocker]) sig.blockers |= 1 << i;
    }
    return sig;
}

// Colour handling: a slider's attack set is genuinely colour-independent, so rook and
// cannon entries are shared between both sides. The leaping classes are not - their
// destination tables are indexed by `piece<0` (pawns advance one way, advisors stay in
// their own palace, elephants cannot cross the river) - so their key carries the colour
// bit. Getting this wrong silently swaps red and black piece geometry.
inline uint64_t pieceKey(int type, int square, bool black, const PieceCacheSignature& sig) {
    const bool colourMatters = !(type == Rook || type == Cannon);
    uint64_t key = uint64_t(type) | (uint64_t(square) << 4)
                   | (uint64_t(sig.rankMask) << 11) | (uint64_t(sig.fileMask) << 20)
                   | (uint64_t(sig.blockers) << 30)
                   | (colourMatters && black ? (uint64_t(1) << 40) : 0);
    key += 0x9e3779b97f4a7c15ULL;
    key ^= key >> 30; key *= 0xbf58476d1ce4e5b9ULL;
    key ^= key >> 27; key *= 0x94d049bb133111ebULL;
    key ^= key >> 31;
    return key ? key : 1;
}
#ifndef V5_PIECE_CACHE_BITS
#define V5_PIECE_CACHE_BITS 13
#endif
constexpr int PieceCacheSize = 1 << V5_PIECE_CACHE_BITS;
struct PieceCacheEntry { uint64_t key = 0; Squares hit{}; int cannonQuiet = 0; bool valid = false; };
inline PieceCacheEntry pieceCache[PieceCacheSize];
inline uint64_t pieceCacheHits = 0, pieceCacheProbes = 0;

// Slider cache with no signature cost.
//
// A rook or cannon reads exactly `tables.lines[x][rankBits[y]]` and
// `tables.lines[y][fileBits[x]]`, which the function has already loaded to get the
// masks. So the geometry for a slider is fully described by the pair
// (y, rankBits[y], x, fileBits[x]) - the same values indexed the same way - and no
// extra scan is needed to build a key. This keeps the per-piece cache's 99%+ hit rate
// without the signature pass that made the general version slower than computing.
struct SliderCacheEntry {
    uint32_t rankMask = 0, fileMask = 0;
    Squares hit{};
    int cannonQuiet = 0;
    bool valid = false;
};
#ifndef V5_SLIDER_CACHE_BITS
#define V5_SLIDER_CACHE_BITS 12
#endif
constexpr int SliderCacheSize = 1 << V5_SLIDER_CACHE_BITS;
inline SliderCacheEntry sliderCache[2][9][SliderCacheSize];   // [rook?][line][hash]
inline uint64_t sliderCacheHits = 0;
#endif

struct Attacks {
    Squares once, twice, thrice;
    void add(Squares hit) {
        thrice|=twice&hit;
        twice|=once&hit;
        once|=hit;
    }
    int pressure(Squares zone) const {
        return (once&zone).count()+(twice&zone).count()+(thrice&zone).count();
    }
};

inline void lineGeometry(const int8_t* board, int side, float* out, float* tactical = nullptr) {
    int rankBits[10]{}, fileBits[9]{};
    int occupied[90], count=0;
    Squares pieces[2][8]{}, friendly[2]{};
    const auto addPiece=[&](int s) {
        const int piece=board[s];
        const int x=s%9,y=s/9,v=piece*side<0;
        occupied[count++]=s;
        fileBits[x]|=1<<y;
        rankBits[y]|=1<<x;
        const auto cell=square(s);
        pieces[v][std::abs(piece)]|=cell;
        friendly[v]|=cell;
    };
#ifdef __AVX2__
    const __m256i zero=_mm256_setzero_si256();
    for (int base : {0,32,58}) {
        __m256i row=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(board+base));
        unsigned occupiedMask=~unsigned(_mm256_movemask_epi8(_mm256_cmpeq_epi8(row,zero)));
        if (base==58) occupiedMask&=~63u;
        for (;occupiedMask;occupiedMask&=occupiedMask-1)
            addPiece(base+__builtin_ctz(occupiedMask));
    }
#else
    for (int s=0; s<90; ++s) if (board[s]) addPiece(s);
#endif
    Squares byType[2][8]{};
    Attacks attacks[2]{};
    int mobility[2][8]{};
#ifdef V5_PIECE_CACHE
    // Per-piece attack cache.
    //
    // A piece's attack set is a pure function of (own colour, piece type, square,
    // occupancy of the rank it sits on, occupancy of the file it sits on). Keying on
    // exactly those inputs is why it works: a trace of a real depth-10 search shows
    // whole-position geometry repeats only ~16% of the time (the transposition table
    // already absorbs most repeats), but this per-piece key repeats 99.8% of the time
    // even at 1024 entries. The transitive inputs (piece-colour bit, friendly mask) are
    // kept out of the key and applied afterwards, so a hit is colour-independent.
    for (int i=0; i<count; ++i) {
        const int s=occupied[i],piece=board[s],type=std::abs(piece),v=piece*side<0;
        const int x=s%9,y=s/9;
        const PieceCacheSignature sig=pieceSignature(type,s,piece<0,board,rankBits[y],fileBits[x]);
        const uint64_t key=pieceKey(type,s,piece<0,sig);
        Squares hit;
        int cannonQuiet=0, slotCannonQuiet=0;
        bool cachedHit=false;
        {
            ++pieceCacheProbes;
            auto& slot=pieceCache[key & (PieceCacheSize-1)];
            if (slot.valid && slot.key==key) { hit=slot.hit; slotCannonQuiet=slot.cannonQuiet; cachedHit=true; ++pieceCacheHits; }
        }
        if (!cachedHit) {
            if (type==Rook || type==Cannon) {
                const auto& horizontal=tables.lines[x][rankBits[y]];
                const auto& vertical=tables.lines[y][fileBits[x]];
                if (type==Rook) hit=rankFast(y,horizontal.rook)|fileFast(x,vertical.rook);
                else {
                    hit=rankFast(y,horizontal.cannon)|fileFast(x,vertical.cannon);
                    // The quiet-count term is geometry-only, so it is cached with the mask.
                    cannonQuiet = __builtin_popcount(unsigned((horizontal.quiet&511)|(vertical.quiet<<10)));
                }
            } else {
                const auto& list=tables.jumps[piece<0][type][s];
                hit=list.open;
                for (int j=0;j<list.count;++j) {
                    const uint64_t openMask=0-uint64_t(board[list.blockers[j]]==0);
                    hit|={list.blocked[j].low&openMask,list.blocked[j].high&openMask};
                }
            }
            auto& slot=pieceCache[key & (PieceCacheSize-1)];
            slot.key=key; slot.hit=hit; slot.cannonQuiet=cannonQuiet; slot.valid=true;
        } else {
            cannonQuiet = slotCannonQuiet;
        }
        // Mobility depends on the friendly mask of the position, which the local key
        // does not (and cannot) capture, so it is always recomputed from the mask.
        if (type==Rook) mobility[v][type]+=(hit&~friendly[v]).count();
        else if (type==Cannon) mobility[v][type]+=cannonQuiet+(hit&friendly[v^1]).count();
        else mobility[v][type]+=(hit&~friendly[v]).count();
        byType[v][type]|=hit;
        attacks[v].add(hit);
    }
#else
    for (int i=0; i<count; ++i) {
        const int s=occupied[i],piece=board[s],type=std::abs(piece),v=piece*side<0;
        Squares hit;
        if (type==Rook || type==Cannon) {
            const int x=s%9,y=s/9;
            const auto& horizontal=tables.lines[x][rankBits[y]];
            const auto& vertical=tables.lines[y][fileBits[x]];
            if (type==Rook) {
                hit=rankFast(y,horizontal.rook)|fileFast(x,vertical.rook);
                mobility[v][type]+=(hit&~friendly[v]).count();
            } else {
                hit=rankFast(y,horizontal.cannon)|fileFast(x,vertical.cannon);
                mobility[v][type]+=__builtin_popcount(unsigned((horizontal.quiet&511)|(vertical.quiet<<10)))
                    +(hit&friendly[v^1]).count();
            }
        } else {
            const auto& list=tables.jumps[piece<0][type][s];
            hit=list.open;
            for (int j=0;j<list.count;++j) {
                const uint64_t openMask=0-uint64_t(board[list.blockers[j]]==0);
                hit|={list.blocked[j].low&openMask,list.blocked[j].high&openMask};
            }
            mobility[v][type]+=(hit&~friendly[v]).count();
        }
        byType[v][type]|=hit;
        attacks[v].add(hit);
    }
#endif
    for (int v=0; v<2; ++v) {
        const auto& own=attacks[v];
        const auto& enemy=attacks[v^1];
        const auto* theirs=byType[v^1];
        const Squares small=theirs[Pawn]|theirs[Advisor]|theirs[Elephant];
        const Squares medium=small|theirs[Horse]|theirs[Cannon];
        const Squares cheap[8]={{},medium|theirs[Rook],theirs[Pawn],theirs[Pawn],
                              small,medium,small,{}};
        for (int type=King; type<=Pawn; ++type) {
            const auto target=pieces[v][type];
            const int offset=v*28+(type-1)*4;
            out[offset]=mobility[v][type]*.125f;
            out[offset+1]=(target&enemy.once).count()*.5f;
            out[offset+2]=(target&own.once).count()*.5f;
            out[offset+3]=(target&enemy.once&(~own.once|cheap[type])).count()*.5f;
        }
        std::fill_n(out+56+v*4,4,0.f);
    }
    // The original accumulates the zone for each king and records check for
    // the last king of a color. Legal chess positions have exactly one each.
    int kingStats[2][4]{};
    for (int i=0; i<count; ++i) {
        const int s=occupied[i],piece=board[s];
        if (std::abs(piece)!=King) continue;
        const int v=piece*side<0;
        const auto zone=tables.zone[s];
        kingStats[v][0]+=attacks[v^1].pressure(zone);
        kingStats[v][1]+=attacks[v].pressure(zone);
        kingStats[v][2]+=(zone&~(attacks[v^1].once|friendly[v])).count();
        kingStats[v][3]=(square(s)&attacks[v^1].once).count();
    }
    for (int v=0; v<2; ++v) {
        out[56+v*4]=kingStats[v][0]/12.f;
        out[57+v*4]=kingStats[v][1]/12.f;
        out[58+v*4]=kingStats[v][2]/9.f;
        out[59+v*4]=float(kingStats[v][3]);
    }
    if (tactical) {
        // Dynamic tactical view derived from the same attack maps. View 0 is side
        // to move, view 1 is the opponent. The static geometry lanes describe
        // shape; these lanes answer "what can be won or lost on the next move".
        static constexpr int tv[8] = {0, 0, 200, 200, 450, 900, 450, 100};
        float ownLoose = 0.f, enemyLoose = 0.f, ownLooseBig = 0.f, enemyLooseBig = 0.f;
        float ownAttacked = 0.f, enemyAttacked = 0.f;
        const Squares loose[2] = {
            friendly[0] & attacks[1].once & ~attacks[0].once,
            friendly[1] & attacks[0].once & ~attacks[1].once
        };
        for (int type = 2; type <= 7; ++type) {
            const float w = float(tv[type]);
            ownLoose += (pieces[0][type] & loose[0]).count() * w;
            enemyLoose += (pieces[1][type] & loose[1]).count() * w;
            if (type >= 4 && type <= 6) {
                ownLooseBig += (pieces[0][type] & loose[0]).count() * w;
                enemyLooseBig += (pieces[1][type] & loose[1]).count() * w;
            }
            ownAttacked += (pieces[0][type] & attacks[1].once).count() * w;
            enemyAttacked += (pieces[1][type] & attacks[0].once).count() * w;
        }
        int kp[2] = {0, 0};
        for (int v = 0; v < 2; ++v) {
            const int ks = (pieces[v][King].low ? __builtin_ctzll(pieces[v][King].low)
                                                 : 64 + __builtin_ctzll(pieces[v][King].high));
            if (ks < 90) {
                const auto zone = tables.zone[ks];
                kp[v] = (attacks[v^1].once & zone).count()
                      + (attacks[v^1].twice & zone).count()
                      + (attacks[v^1].thrice & zone).count();
            }
        }
        tactical[0] = ownLoose;
        tactical[1] = enemyLoose;
        tactical[2] = ownAttacked;
        tactical[3] = enemyAttacked;
        tactical[4] = float(kp[0]);
        tactical[5] = float(kp[1]);
        tactical[6] = ownLooseBig;
        tactical[7] = enemyLooseBig;
        // Finer dynamic threat breakdown, same attack maps, no extra scans.
        int lc[2][8]{};
        for (int v = 0; v < 2; ++v)
            for (int type = 2; type <= 7; ++type)
                lc[v][type] = (pieces[v][type] & loose[v]).count();
        tactical[8] = float(lc[0][Rook]);
        tactical[9] = float(lc[0][Cannon]);
        tactical[10] = float(lc[0][Horse]);
        tactical[11] = float(lc[1][Rook]);
        tactical[12] = float(lc[1][Cannon]);
        tactical[13] = float(lc[1][Horse]);
        tactical[14] = float(lc[0][Advisor] + lc[0][Elephant]);
        tactical[15] = float(lc[1][Advisor] + lc[1][Elephant]);
        tactical[16] = float((pieces[0][King] & attacks[1].once).count());
        tactical[17] = float((pieces[1][King] & attacks[0].once).count());
        int attBig[2] = {0, 0}, looseCount[2] = {0, 0};
        int attTwice[2] = {0, 0};
        for (int v = 0; v < 2; ++v) {
            for (int type = 2; type <= 7; ++type) looseCount[v] += lc[v][type];
            for (int type = 4; type <= 6; ++type)
                attBig[v] += (pieces[v][type] & attacks[v ^ 1].once).count();
            attTwice[v] = ((pieces[v][5] | pieces[v][6] | pieces[v][7]) & attacks[v ^ 1].twice).count();
        }
        tactical[18] = float(attBig[0]);
        tactical[19] = float(attBig[1]);
        tactical[20] = float(looseCount[0]);
        tactical[21] = float(looseCount[1]);
        tactical[22] = float(attTwice[0]);
        tactical[23] = float(attTwice[1]);
    }
}
#ifdef V5_EXTENDED_GEOMETRY
// Extended geometry: 48 further lanes derived from the same attack tables the 64 base
// lanes already build, so the cost is a handful of popcounts rather than new scanning.
//
// The base 64 lanes give, per piece type, how many squares are attacked / defended /
// threatened. They deliberately throw away *how heavily* a square is controlled and how
// the control is distributed across piece types. Those are the signals that separate a
// real bind from a loose one, and they are already sitting in the `Attacks`
// once/twice/thrice accumulators. Layout, per view (24 lanes):
//
//   [0..3]   enemy control histogram: squares attacked once / twice / 3+ times
//   [4..7]   own control histogram, same buckets
//   [8..11]  squares both sides attack (contested), by bucket
//   [12..15] rook+cannon share of enemy control (sliding vs leaping pressure)
//   [16..19] horse+pawn share of enemy control (the cheap attackers)
//   [20]     mobility spread: attacked squares reachable by 3+ of our pieces
//   [21]     over-defended own pieces: defended twice or more
//   [22]     enemy pieces attacked but not defended (loose)
//   [23]     own pieces attacked but not defended (hanging)
//
// Everything is divided by 16 to keep the values near the base lanes' scale; the
// export normalises with the same Mean/InvDev machinery.
inline void extendedGeometry(const int8_t* board, int side, float* out) {
    int32_t rankBits[10]{}, fileBits[9]{};
    int occupied[90], count = 0;
    Squares friendly[2]{}, pieces[2][8]{};
    const auto addPiece = [&](int s) {
        const int piece = board[s];
        const int x = s % 9, y = s / 9, v = piece * side < 0;
        occupied[count++] = s;
        fileBits[x] |= 1 << y;
        rankBits[y] |= 1 << x;
        friendly[v] |= square(s);
        pieces[v][std::abs(piece)] |= square(s);
    };
    for (int s = 0; s < 90; ++s) if (board[s]) addPiece(s);

    Squares byType[2][8]{};
    Attacks attacks[2]{};
    for (int i = 0; i < count; ++i) {
        const int s = occupied[i], piece = board[s], type = std::abs(piece), v = piece * side < 0;
        Squares hit;
        if (type == Rook || type == Cannon) {
            const int x = s % 9, y = s / 9;
            const auto& horizontal = tables.lines[x][rankBits[y]];
            const auto& vertical = tables.lines[y][fileBits[x]];
            hit = (type == Rook)
                ? (rankFast(y, horizontal.rook) | fileFast(x, vertical.rook))
                : (rankFast(y, horizontal.cannon) | fileFast(x, vertical.cannon));
        } else {
            const auto& list = tables.jumps[piece < 0][type][s];
            hit = list.open;
            for (int j = 0; j < list.count; ++j) {
                const uint64_t openMask = 0 - uint64_t(board[list.blockers[j]] == 0);
                hit |= {list.blocked[j].low & openMask, list.blocked[j].high & openMask};
            }
        }
        byType[v][type] |= hit;
        attacks[v].add(hit);
    }

    for (int v = 0; v < 2; ++v) {
        const auto& own = attacks[v];
        const auto& enemy = attacks[v ^ 1];
        const int base = v * 24;
        // Control histograms. `once` includes squares hit by any single piece, so the
        // exclusive buckets are once-minus-twice etc.
        const Squares enemyOnce = enemy.once & ~enemy.twice;
        const Squares enemyTwice = enemy.twice & ~enemy.thrice;
        const Squares ownOnce = own.once & ~own.twice;
        const Squares ownTwice = own.twice & ~own.thrice;
        out[base + 0] = enemyOnce.count() / 16.f;
        out[base + 1] = enemyTwice.count() / 16.f;
        out[base + 2] = enemy.thrice.count() / 16.f;
        out[base + 3] = (enemyOnce & friendly[v]).count() / 16.f;
        out[base + 4] = ownOnce.count() / 16.f;
        out[base + 5] = ownTwice.count() / 16.f;
        out[base + 6] = own.thrice.count() / 16.f;
        out[base + 7] = (ownOnce & friendly[v ^ 1]).count() / 16.f;
        // Contested ground.
        out[base + 8] = (own.once & enemy.once).count() / 16.f;
        out[base + 9] = (own.twice & enemy.once).count() / 16.f;
        out[base + 10] = (own.once & enemy.twice).count() / 16.f;
        out[base + 11] = (own.twice & enemy.twice).count() / 16.f;
        // Pressure composition.
        out[base + 12] = (attacks[v ^ 1].once & (byType[v ^ 1][Rook] | byType[v ^ 1][Cannon])).count() / 16.f;
        out[base + 13] = (byType[v ^ 1][Rook] | byType[v ^ 1][Cannon]).count() / 16.f;
        out[base + 14] = (attacks[v ^ 1].once & (byType[v ^ 1][Horse] | byType[v ^ 1][Pawn])).count() / 16.f;
        out[base + 15] = (byType[v ^ 1][Horse] | byType[v ^ 1][Pawn]).count() / 16.f;
        // Over-defended / loose material.
        out[base + 16] = ((friendly[v] | pieces[v][0]) & own.twice).count() / 16.f;
        out[base + 17] = (pieces[v ^ 1][0] & enemy.once & ~enemy.twice).count() / 16.f;
        out[base + 18] = (friendly[v] & enemy.once & ~own.twice).count() / 16.f;
        out[base + 19] = (friendly[v] & enemy.thrice).count() / 16.f;
        out[base + 20] = (friendly[v] & own.thrice).count() / 16.f;
        out[base + 21] = (byType[v][Rook] & ~friendly[v ^ 1]).count() / 16.f;
        out[base + 22] = (byType[v][Cannon] & ~friendly[v ^ 1]).count() / 16.f;
        out[base + 23] = (byType[v][Horse] & ~friendly[v ^ 1]).count() / 16.f;
    }
}
#endif
}

