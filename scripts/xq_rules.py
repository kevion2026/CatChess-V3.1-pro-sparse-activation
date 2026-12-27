"""Canonical Xiangqi UCI + anti-perpetual-check/chase rules on board.py coordinates.

Coordinate convention (identical to GeoLite board.py and CatChess C++ internal B[]):
- board index s = y * 9 + x, y=0 is BLACK home rank (FEN first row), y=9 is RED home rank.
- UCI move "a9" (black rook home square) -> x=0, y=0 -> s=0. Rank char r maps to y = 9 - r.
- side: RED = +1, BLACK = -1 (matches C++ us / mover).
- Piece codes: 1 KING, 2 ADVISOR, 3 ELEPHANT, 4 HORSE, 5 ROOK, 6 CANNON, 7 PAWN.

This module is the single source of truth for Python referee checks AND mirrors
antiRepAttacks / antiRepChase / antiRepViolator in cpp/v5_parallel_core.inc exactly.
"""
from xq_board import (
    RED, BLACK, KING, ADVISOR, ELEPHANT, HORSE, ROOK, CANNON, PAWN,
    ORTHO, HORSE_MOVES, sq, xy, in_board, in_palace, crossed_river,
    initial_board, gen_legal, apply_move, find_king, generals_facing, side_of,
)

PV = {0: 0, 1: 0, 2: 200, 3: 200, 4: 450, 5: 900, 6: 450, 7: 100}
START_FEN = "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w"


def uci_to_sq(ucichar: str) -> int:
    x = ord(ucichar[0]) - ord("a")
    y = 9 - int(ucichar[1])
    return sq(x, y)


def move_from_uci(mv: str) -> tuple[int, int] | None:
    """Strict format validation; returns (frm, to) or None if malformed."""
    if not isinstance(mv, str) or len(mv) != 4:
        return None
    if not ("a" <= mv[0] <= "i" and mv[1] in "0123456789" and "a" <= mv[2] <= "i" and mv[3] in "0123456789"):
        return None
    frm = uci_to_sq(mv[:2])
    to = uci_to_sq(mv[2:])
    if frm == to:
        return None
    return (frm, to)


def move_to_uci(m: tuple[int, int]) -> str:
    f, t = m
    xf, yf = xy(f)
    xt, yt = xy(t)
    return f"{chr(ord('a') + xf)}{9 - yf}{chr(ord('a') + xt)}{9 - yt}"


def attacks_square(b, frm: int, to: int) -> bool:
    """Exact pseudo-attack geometry of piece at frm onto square to (ignores pins, same as C++)."""
    if frm == to or frm < 0 or frm >= 90 or to < 0 or to >= 90:
        return False
    piece = b[frm]
    p = abs(piece)
    if not p:
        return False
    side = RED if piece > 0 else BLACK
    x1, y1 = xy(frm)
    x2, y2 = xy(to)
    dx, dy = x2 - x1, y2 - y1

    if p == ROOK:
        if dx and dy:
            return False
        sx = (dx > 0) - (dx < 0)
        sy = (dy > 0) - (dy < 0)
        x, y = x1 + sx, y1 + sy
        while (x, y) != (x2, y2):
            if not in_board(x, y) or b[sq(x, y)] != 0:
                return False
            x += sx
            y += sy
        return True

    if p == CANNON:
        if dx and dy:
            return False
        sx = (dx > 0) - (dx < 0)
        sy = (dy > 0) - (dy < 0)
        x, y, screens = x1 + sx, y1 + sy, 0
        while (x, y) != (x2, y2):
            if not in_board(x, y):
                return False
            if b[sq(x, y)]:
                screens += 1
            x += sx
            y += sy
        return screens == 1

    if p == HORSE:
        if not ((abs(dx) == 2 and abs(dy) == 1) or (abs(dx) == 1 and abs(dy) == 2)):
            return False
        lx = x1 + ((dx > 0) - (dx < 0) if abs(dx) == 2 else 0)
        ly = y1 + ((dy > 0) - (dy < 0) if abs(dy) == 2 else 0)
        return in_board(lx, ly) and b[sq(lx, ly)] == 0

    if p == ADVISOR:
        return abs(dx) == 1 and abs(dy) == 1 and in_palace(x2, y2, side)

    if p == ELEPHANT:
        if abs(dx) != 2 or abs(dy) != 2 or not in_board(x2, y2):
            return False
        if (side == RED and y2 < 5) or (side == BLACK and y2 > 4):
            return False
        return b[sq(x1 + dx // 2, y1 + dy // 2)] == 0

    if p == KING:
        return abs(dx) + abs(dy) == 1 and in_palace(x2, y2, side)

    if p == PAWN:
        if dx == 0 and dy == (-1 if side == RED else 1):
            return True
        return crossed_river(y1, side) and abs(dx) == 1 and dy == 0
    return False


def is_in_check(b, side: int) -> bool:
    k = find_king(b, side)
    if k < 0:
        return True
    if generals_facing(b):
        return True
    for s in range(90):
        q = b[s]
        if q and side_of(q) == -side and attacks_square(b, s, k):
            return True
    return False


def is_chase(b_after, to: int, mover_sign: int) -> bool:
    p = b_after[to]
    if not p:
        return False
    for e in range(90):
        q = b_after[e]
        if not q or side_of(q) == mover_sign:
            continue
        ty = abs(q)
        if ty in (KING, PAWN):
            continue
        if not attacks_square(b_after, to, e):
            continue
        defended = False
        for d in range(90):
            if d == e:
                continue
            dq = b_after[d]
            if dq and side_of(dq) == -mover_sign and attacks_square(b_after, d, e):
                defended = True
                break
        if not defended or PV[abs(p)] <= PV[ty]:
            return True
    return False


def move_flag(b_after, frm: int, to: int, mover_sign: int) -> int:
    """Flag of a move AFTER it has been applied to b_after (1=check, else 2=chase, else 0)."""
    if is_in_check(b_after, -mover_sign):
        return 1
    return 2 if is_chase(b_after, to, mover_sign) else 0


def cycle_violator(move_flags, move_sides):
    """Given flags and mover signs of a candidate cycle, return violator sign (+1/-1) or 0."""
    has = {RED: False, BLACK: False}
    all_check = {RED: True, BLACK: True}
    all_chase = {RED: True, BLACK: True}
    for fl, sd in zip(move_flags, move_sides):
        has[sd] = True
        if not (fl & 1):
            all_check[sd] = False
        if not (fl & 2):
            all_chase[sd] = False
    c1 = has[RED] and all_check[RED]
    c2 = has[BLACK] and all_check[BLACK]
    if c1 != c2:
        return RED if c1 else BLACK
    h1 = has[RED] and all_chase[RED]
    h2 = has[BLACK] and all_chase[BLACK]
    if h1 != h2:
        return RED if h1 else BLACK
    return 0


def candidate_violation(positions, move_flags, move_sides, cand_board, cand_side, cand_flag, cand_move_side):
    """Mirror C++ antiRepFilterRoot check for a candidate resulting position.

    positions: list of (board_tuple, side_to_move) AFTER moves 0..len(positions)-1? Use exact convention:
      positions[0] is initial state before any move, positions[k] is state after k moves.
    Returns (violator_sign, last_index); violator_sign == 0 means no violation.
    """
    key = (tuple(cand_board), cand_side)
    last = -1
    for j in range(len(positions) - 1, -1, -1):
        if positions[j] == key:
            last = j
            break
    if last < 0:
        return 0, -1
    fls = list(move_flags[last:]) + [cand_flag]
    sds = list(move_sides[last:]) + [cand_move_side]
    return cycle_violator(fls, sds), last
