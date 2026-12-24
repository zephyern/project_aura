// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartTags.h"

namespace ChartTags {

namespace {

constexpr size_t kCandidates = 9;

Rect clampInto(Rect r, const Rect &area) {
    if (r.x > area.x + area.w - r.w) r.x = area.x + area.w - r.w;
    if (r.x < area.x) r.x = area.x;
    if (r.y > area.y + area.h - r.h) r.y = area.y + area.h - r.h;
    if (r.y < area.y) r.y = area.y;
    return r;
}

bool fitsIn(int32_t w, int32_t h, const Rect &area) {
    return w > 0 && h > 0 && area.w > 0 && area.h > 0 && w <= area.w && h <= area.h;
}

// The spots next to the point, in the order each kind prefers them. MAX
// keeps above its point and MIN below for as long as any such spot is free;
// NOW (the line's right end) goes up-left or down-left of its point, off
// the line coming into it.
size_t candidates(const Tag &tag, Rect (&out)[kCandidates]) {
    const Point a = tag.anchor;
    const int32_t w = tag.w;
    const int32_t h = tag.h;
    const int32_t up = a.y - kGapPx - h;
    const int32_t down = a.y + kGapPx;
    const int32_t centred = a.x - w / 2;
    const int32_t to_left = a.x + kDotPx / 2 - w; // right edge at the dot's right edge
    const int32_t to_right = a.x - kDotPx / 2;    // left edge at the dot's left edge
    const int32_t beside_left = a.x - kGapPx - w;
    const int32_t beside_right = a.x + kGapPx;
    const int32_t middle = a.y - h / 2;
    const Rect above{centred, up, w, h}, above_l{to_left, up, w, h}, above_r{to_right, up, w, h};
    const Rect below{centred, down, w, h}, below_l{to_left, down, w, h}, below_r{to_right, down, w, h};
    const Rect left{beside_left, middle, w, h}, right{beside_right, middle, w, h};
    const Rect up_left{beside_left, up, w, h}, down_left{beside_left, down, w, h};
    switch (tag.kind) {
        case Kind::Max: {
            const Rect order[] = {above, above_l, above_r, up_left, below, below_l, below_r, left, right};
            for (size_t i = 0; i < kCandidates; ++i) out[i] = order[i];
            return kCandidates;
        }
        case Kind::Min: {
            const Rect order[] = {below, below_l, below_r, down_left, above, above_l, above_r, left, right};
            for (size_t i = 0; i < kCandidates; ++i) out[i] = order[i];
            return kCandidates;
        }
        case Kind::Now: {
            const Rect order[] = {up_left, down_left, above_l, below_l, left, above, below};
            constexpr size_t n = sizeof(order) / sizeof(order[0]);
            for (size_t i = 0; i < n; ++i) out[i] = order[i];
            return n;
        }
    }
    return 0;
}

struct Scene {
    const Rect *avoid; // other tags, kSpacingPx apart
    size_t avoid_count;
    const Tag *dots; // every tagged point's dot
    size_t dot_count;
    const Rect *blocked; // kept clear, touching allowed
    size_t blocked_count;
    const Polyline *lines;
    size_t line_count;
};

bool isFree(const Rect &r, const Scene &s) {
    for (size_t i = 0; i < s.avoid_count; ++i) {
        if (overlaps(r, s.avoid[i], kSpacingPx)) return false;
    }
    for (size_t i = 0; i < s.dot_count; ++i) {
        if (overlaps(r, dotRect(s.dots[i].anchor), 0)) return false;
    }
    for (size_t i = 0; i < s.blocked_count; ++i) {
        if (overlaps(r, s.blocked[i], 0)) return false;
    }
    for (size_t i = 0; i < s.line_count; ++i) {
        if (crossesLine(r, s.lines[i])) return false;
    }
    return true;
}

int64_t distanceSq(const Rect &a, const Rect &b) {
    const int64_t dx = static_cast<int64_t>(a.x) - b.x;
    const int64_t dy = static_cast<int64_t>(a.y) - b.y;
    return dx * dx + dy * dy;
}

// The free spot of want's size nearest want, scanning the whole area.
bool nearestFree(const Rect &want, const Rect &area, const Scene &scene, Rect &found) {
    int64_t best = -1;
    for (int32_t y = area.y; y <= area.y + area.h - want.h; y += kScanStepPx) {
        for (int32_t x = area.x; x <= area.x + area.w - want.w; x += kScanStepPx) {
            const Rect r{x, y, want.w, want.h};
            const int64_t d = distanceSq(r, want);
            if ((best < 0 || d < best) && isFree(r, scene)) {
                best = d;
                found = r;
            }
        }
    }
    return best >= 0;
}

bool linesUsable(const Polyline *lines, size_t line_count) {
    if (line_count > 0 && !lines) return false;
    for (size_t l = 0; l < line_count; ++l) {
        if (lines[l].count > 0 && !lines[l].points) return false;
        for (size_t i = 1; i < lines[l].count; ++i) {
            if (lines[l].points[i].x < lines[l].points[i - 1].x) return false;
        }
    }
    return true;
}

bool inside(const Point &p, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    return p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1;
}

int orientation(const Point &a, const Point &b, const Point &c) {
    const int64_t v = (static_cast<int64_t>(b.x) - a.x) * (static_cast<int64_t>(c.y) - a.y) -
                      (static_cast<int64_t>(b.y) - a.y) * (static_cast<int64_t>(c.x) - a.x);
    return (v > 0) - (v < 0);
}

bool onSegment(const Point &a, const Point &b, const Point &p) {
    return p.x >= (a.x < b.x ? a.x : b.x) && p.x <= (a.x > b.x ? a.x : b.x) && p.y >= (a.y < b.y ? a.y : b.y) &&
           p.y <= (a.y > b.y ? a.y : b.y);
}

bool segmentsMeet(const Point &p1, const Point &p2, const Point &q1, const Point &q2) {
    const int o1 = orientation(p1, p2, q1);
    const int o2 = orientation(p1, p2, q2);
    const int o3 = orientation(q1, q2, p1);
    const int o4 = orientation(q1, q2, p2);
    if (o1 != o2 && o3 != o4) return true;
    return (o1 == 0 && onSegment(p1, p2, q1)) || (o2 == 0 && onSegment(p1, p2, q2)) ||
           (o3 == 0 && onSegment(q1, q2, p1)) || (o4 == 0 && onSegment(q1, q2, p2));
}

// Segment p-q against the closed box [x0, x1] x [y0, y1].
bool segmentMeetsBox(const Point &p, const Point &q, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    if (inside(p, x0, y0, x1, y1) || inside(q, x0, y0, x1, y1)) return true;
    if ((p.x < x0 && q.x < x0) || (p.x > x1 && q.x > x1) || (p.y < y0 && q.y < y0) || (p.y > y1 && q.y > y1)) {
        return false;
    }
    const Point tl{x0, y0}, tr{x1, y0}, bl{x0, y1}, br{x1, y1};
    return segmentsMeet(p, q, tl, tr) || segmentsMeet(p, q, tr, br) || segmentsMeet(p, q, br, bl) ||
           segmentsMeet(p, q, bl, tl);
}

} // namespace

bool extremes(const int32_t *ys, size_t n, int32_t none, Extremes &out) {
    if (!ys) return false;
    bool any = false;
    Extremes e;
    for (size_t i = 0; i < n; ++i) {
        if (ys[i] == none) continue;
        if (!any || ys[i] > ys[e.max_index]) e.max_index = i;
        if (!any || ys[i] < ys[e.min_index]) e.min_index = i;
        e.last_index = i;
        any = true;
    }
    if (any) out = e;
    return any;
}

Rect dotRect(Point anchor) {
    return Rect{anchor.x - kDotPx / 2, anchor.y - kDotPx / 2, kDotPx, kDotPx};
}

bool overlaps(const Rect &a, const Rect &b, int32_t spacing) {
    return a.x < b.x + b.w + spacing && b.x < a.x + a.w + spacing && a.y < b.y + b.h + spacing &&
           b.y < a.y + a.h + spacing;
}

bool crossesLine(const Rect &r, const Polyline &line) {
    if (!line.points || line.count == 0) return false;
    const int32_t x0 = r.x - kLineClearPx;
    const int32_t y0 = r.y - kLineClearPx;
    const int32_t x1 = r.x + r.w - 1 + kLineClearPx;
    const int32_t y1 = r.y + r.h - 1 + kLineClearPx;
    // First point at or right of the box's left edge (x never decreases);
    // start one before it for the segment coming into the box.
    size_t lo = 0;
    size_t hi = line.count;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (line.points[mid].x < x0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    for (size_t i = lo > 0 ? lo - 1 : 0; i < line.count; ++i) {
        const Point &p = line.points[i];
        if (p.x > x1) break; // this point and everything after are right of the box
        if (p.y == kNoPoint) continue;
        const bool next_drawn = i + 1 < line.count && line.points[i + 1].y != kNoPoint;
        if (next_drawn ? segmentMeetsBox(p, line.points[i + 1], x0, y0, x1, y1) : inside(p, x0, y0, x1, y1)) {
            return true;
        }
    }
    return false;
}

PlaceResult place(const Tag *tags, size_t n, const Rect &area, const Rect *blocked, size_t blocked_count,
                  const Polyline *lines, size_t line_count, Point *out) {
    if (!tags || !out || n > kMaxTags || (blocked_count > 0 && !blocked) || !linesUsable(lines, line_count)) {
        return PlaceResult::BadInput;
    }
    for (size_t t = 0; t < n; ++t) {
        if (!fitsIn(tags[t].w, tags[t].h, area)) return PlaceResult::BadInput;
    }
    Rect placed[kMaxTags];
    for (size_t t = 0; t < n; ++t) {
        const Tag &tag = tags[t];
        const Scene scene{placed, t, tags, n, blocked, blocked_count, lines, line_count};
        Rect spots[kCandidates];
        const size_t spot_count = candidates(tag, spots);
        bool found = false;
        for (size_t s = 0; s < spot_count && !found; ++s) {
            const Rect spot = clampInto(spots[s], area);
            if (isFree(spot, scene)) {
                placed[t] = spot;
                found = true;
            }
        }
        // Every spot next to the point is taken: the free spot nearest the
        // preferred one.
        if (!found && !nearestFree(clampInto(spots[0], area), area, scene, placed[t])) {
            return PlaceResult::NoRoom;
        }
        out[t] = Point{placed[t].x, placed[t].y};
    }
    return PlaceResult::Placed;
}

PlaceResult findSpot(const Rect &want, const Rect &area, const Rect *avoid, size_t avoid_count, const Polyline *lines,
                     size_t line_count, Point &out) {
    if ((avoid_count > 0 && !avoid) || !linesUsable(lines, line_count) || !fitsIn(want.w, want.h, area)) {
        return PlaceResult::BadInput;
    }
    const Scene scene{avoid, avoid_count, nullptr, 0, nullptr, 0, lines, line_count};
    const Rect first = clampInto(want, area);
    Rect found = first;
    if (!isFree(first, scene) && !nearestFree(first, area, scene, found)) return PlaceResult::NoRoom;
    out = Point{found.x, found.y};
    return PlaceResult::Placed;
}

} // namespace ChartTags
