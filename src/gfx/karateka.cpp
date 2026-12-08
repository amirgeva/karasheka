// The karateka, drawn from their skeletons. A fighter is built up a layer at
// a time (the headband's tails, the far arm, the far leg, the body, the near
// leg, the belt, the head, the near arm), each a few smooth outlines in body
// measurements: the gi hangs loose and wide at the sleeves and the trouser
// legs, forearms and calves taper, the head has a profile, the feet are bare
// and the hands closed. A layer is shaded by how near its edges a pixel lies,
// and outlined in ink against the room but only in a darker tone against the
// rest of the body, so the figure reads as one person. (The same way as the
// duellists of the sibling game Caribbean Trolls are drawn.)

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <vector>

#include "gfx/art.h"
#include "gfx/ramp.h"

namespace kara::art {
namespace {

struct Look {
    uint32_t gi, skin, hair, belt, band;
};

const Look kLookTable[kLooks] = {
    {0xF1EEE6, 0xE3A97F, 0x2A1D17, 0x1C1818, 0xD9302E},  // RED: a white gi, a black belt, a red headband
    {0x34458A, 0xC68A5E, 0x5B3419, 0x8A5A2B, 0xF2C230},  // GOLD: a blue gi, a brown belt, a gold headband
};

// What a pixel of a layer is made of.
enum Mat : uint8_t { kNone, kSkin, kGi, kLapel, kHair, kBelt, kBand, kMats };
using Tones = std::array<Ramp, kMats>;

Vec unit(Vec v) {
    const float l = length(v);
    return l > 1e-4f ? v * (1.f / l) : Vec{0.f, -1.f};
}

// Axes to place points in, in world pixels: x toward the front, y as the part has it.
struct Frame {
    Vec o, x, y;
    Vec operator()(float a, float b) const { return o + x * a + y * b; }
};

// How far a limb reaches to its front and its back, `t` of the way along it.
struct Station {
    float t, front, back;
};

// A closed curve through the points (Catmull-Rom).
std::vector<Vec> smooth(const std::vector<Vec>& p) {
    std::vector<Vec> out;
    const size_t n = p.size();
    out.reserve(n * 4);
    for (size_t i = 0; i < n; ++i) {
        const Vec a = p[(i + n - 1) % n], b = p[i], c = p[(i + 1) % n], d = p[(i + 2) % n];
        for (int k = 0; k < 4; ++k) {
            const float t = float(k) * 0.25f, t2 = t * t, t3 = t2 * t;
            out.push_back((b * 2.f + (c - a) * t + (a * 2.f - b * 5.f + c * 4.f - d) * t2 + (b * 3.f - a - c * 3.f + d) * t3) * 0.5f);
        }
    }
    return out;
}

// A figure in the making. Everything is given in world pixels and drawn
// `scale` times as fine; nothing is drawn below the ground.
class Figure {
public:
    Figure(const Skeleton& s, int scale, float facing, float ground, const Tones& tones)
        : k_(float(scale)), fs_(facing), tones_(tones) {
        Vec lo = s.head, hi = s.head;
        for (Vec v : {s.hip, s.shoulder, s.neck, s.elbow[0], s.elbow[1], s.hand[0], s.hand[1], s.knee[0], s.knee[1],
                      s.ankle[0], s.ankle[1], s.toe[0], s.toe[1]}) {
            lo = Vec{std::min(lo.x, v.x), std::min(lo.y, v.y)};
            hi = Vec{std::max(hi.x, v.x), std::max(hi.y, v.y)};
        }
        const float margin = 14.f;
        ox_ = int(std::floor((lo.x - margin) * k_));
        oy_ = int(std::floor((lo.y - margin) * k_));
        w_ = int(std::ceil((hi.x + margin) * k_)) - ox_;
        h_ = int(std::ceil((hi.y + margin) * k_)) - oy_;
        px_ = Image(w_, h_);
        mat_.assign(size_t(w_) * size_t(h_), kNone);
        ground_ = int(std::floor(ground * k_)) - oy_;
        resetDirty();
    }

    // ---- shapes, into the layer

    void shape(const std::vector<Vec>& pts, Mat m) {
        struct Cross {
            float x;
            int dir;
        };
        Cross xs[64];
        float y0 = 1e9f, y1 = -1e9f;
        for (const Vec& p : pts) {
            y0 = std::min(y0, p.y * k_ - float(oy_));
            y1 = std::max(y1, p.y * k_ - float(oy_));
        }
        const int ya = std::max(1, int(std::floor(y0))), yb = std::min({h_ - 2, int(std::ceil(y1)), ground_});
        for (int y = ya; y <= yb; ++y) {
            const float py = float(y) + 0.5f;
            int n = 0;
            for (size_t i = 0, j = pts.size() - 1; i < pts.size() && n < 64; j = i++) {
                const Vec a{pts[j].x * k_ - float(ox_), pts[j].y * k_ - float(oy_)};
                const Vec b{pts[i].x * k_ - float(ox_), pts[i].y * k_ - float(oy_)};
                if ((a.y > py) != (b.y > py)) xs[n++] = Cross{a.x + (py - a.y) / (b.y - a.y) * (b.x - a.x), b.y > a.y ? 1 : -1};
            }
            std::sort(xs, xs + n, [](const Cross& a, const Cross& b) { return a.x < b.x; });
            int wind = 0;
            for (int i = 0; i + 1 < n; ++i) {
                wind += xs[i].dir;
                if (wind != 0) span(int(std::lround(xs[i].x)), int(std::lround(xs[i + 1].x)), y, m);
            }
        }
    }
    void shape(const Frame& f, std::initializer_list<Vec> pts, Mat m, bool round = true) {
        std::vector<Vec> p;
        p.reserve(pts.size());
        for (const Vec& v : pts) p.push_back(f(v.x, v.y));
        shape(round ? smooth(p) : p, m);
    }
    void disc(Vec c, float r, Mat m) {
        std::vector<Vec> p;
        for (int i = 0; i < 14; ++i) p.push_back(c + Vec{std::cos(float(i) * 0.4488f), std::sin(float(i) * 0.4488f)} * r);
        shape(p, m);
    }
    // A limb from a to b, its front and back swelling as the stations say.
    void limb(Vec a, Vec b, std::initializer_list<Station> st, Mat m, bool round = true) {
        const Vec d = unit(b - a);
        const Vec front{d.y * fs_, -d.x * fs_};
        std::vector<Vec> p;
        for (const Station& s : st) p.push_back(lerp(a, b, s.t) + front * s.front);
        for (auto it = std::rbegin(st); it != std::rend(st); ++it) p.push_back(lerp(a, b, it->t) - front * it->back);
        shape(round ? smooth(p) : p, m);
    }

    // ---- the layer, shaded and outlined, onto the figure

    // `hi` and `lo`: how far in from the lit and the shadowed edge the tones reach.
    void flush(float hi, float lo, float dim = 1.f) {
        const auto solid = [&](int x, int y) {
            return x >= 0 && y >= 0 && x < w_ && y < h_ && mat_[size_t(y) * size_t(w_) + size_t(x)] != kNone;
        };
        const int hx = int(std::lround(kLight.x * hi * k_)), hy = int(std::lround(kLight.y * hi * k_));
        const int lx = int(std::lround(-kLight.x * lo * k_ * 1.6f)), ly = int(std::lround(-kLight.y * lo * k_ * 0.8f));
        const int x0 = std::max(0, dx0_ - 1), x1 = std::min(w_ - 1, dx1_ + 1);
        const int y0 = std::max(0, dy0_ - 1), y1 = std::min(h_ - 1, dy1_ + 1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const uint8_t m = mat_[size_t(y) * size_t(w_) + size_t(x)];
                if (m != kNone) {
                    const bool bright = !solid(x + hx, y + hy), dark = !solid(x + lx, y + ly);
                    const Ramp& r = tones_[m];
                    const uint32_t c = bright == dark ? r.base : (bright ? r.hi : r.lo);
                    px_.set(x, y, dim < 1.f ? shade(c, dim) : c);
                } else if (solid(x - 1, y) || solid(x + 1, y) || solid(x, y - 1) || solid(x, y + 1)) {
                    const uint32_t under = px_.get(x, y);
                    px_.set(x, y, alphaOf(under) && under != kInk ? mixc(under, kInk, 0.5f) : kInk);
                }
            }
        for (int y = y0; y <= y1; ++y) std::fill_n(mat_.begin() + long(y) * w_ + x0, x1 - x0 + 1, uint8_t(kNone));
        resetDirty();
    }

    // ---- details, straight onto what is there

    void dot(Vec p, uint32_t c) {
        const int x = int(std::floor(p.x * k_)) - ox_, y = int(std::floor(p.y * k_)) - oy_;
        if (alphaOf(px_.get(x, y))) px_.set(x, y, c);
    }
    void stroke(Vec a, Vec b, uint32_t c) {
        const int n = std::max(1, int(std::ceil(length(b - a) * k_)));
        for (int i = 0; i <= n; ++i) dot(lerp(a, b, float(i) / float(n)), c);
    }

    void draw(Image& img) const {
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x)
                if (const uint32_t c = px_.get(x, y); alphaOf(c)) img.set(x + ox_, y + oy_, c);
    }

private:
    void span(int xa, int xb, int y, Mat m) {
        xa = std::max(1, xa);
        xb = std::min(w_ - 1, xb);
        if (xb <= xa) return;
        std::fill_n(mat_.begin() + long(y) * w_ + xa, xb - xa, uint8_t(m));
        dx0_ = std::min(dx0_, xa);
        dx1_ = std::max(dx1_, xb - 1);
        dy0_ = std::min(dy0_, y);
        dy1_ = std::max(dy1_, y);
    }
    void resetDirty() {
        dx0_ = w_;
        dy0_ = h_;
        dx1_ = dy1_ = -1;
    }

    float k_, fs_;
    const Tones& tones_;
    int ox_ = 0, oy_ = 0, w_ = 0, h_ = 0, ground_ = 0;
    int dx0_ = 0, dy0_ = 0, dx1_ = -1, dy1_ = -1;
    Image px_;
    std::vector<uint8_t> mat_;
};

}  // namespace

uint32_t playerColor(int fighter) { return opaque(kLookTable[size_t(std::clamp(fighter, 0, kLooks - 1))].band); }

void drawFighter(Image& img, const Skeleton& s, int look, bool flash, float time, float ground, int scale) {
    const Look& lk = kLookTable[size_t(std::clamp(look, 0, kLooks - 1))];
    const bool white = look == 0;  // a white gi has little room to get lighter
    Tones tone;
    tone[kSkin] = rampOf(opaque(lk.skin), 1.14f, 0.78f);
    tone[kGi] = rampOf(opaque(lk.gi), white ? 1.06f : 1.32f, white ? 0.8f : 0.72f);
    tone[kLapel] = rampOf(shade(opaque(lk.gi), white ? 0.92f : 0.84f), white ? 1.08f : 1.3f, 0.76f);
    tone[kHair] = rampOf(opaque(lk.hair), 1.45f, 0.75f);
    tone[kBelt] = rampOf(opaque(lk.belt), 1.7f, 0.7f);
    tone[kBand] = rampOf(opaque(lk.band), 1.2f, 0.72f);
    if (flash) tone.fill(Ramp{kWhite, kWhite, opaque(0xD8D8E8)});
    const uint32_t ink = flash ? opaque(0x8888AA) : kInk;
    const float fs = float(s.facing);
    Figure fig(s, scale, fs, ground, tone);

    // The body's axes: up the spine and toward the front.
    const Vec spine = unit(s.shoulder - s.hip);
    const Vec front{-spine.y * fs, spine.x * fs};
    const Frame body{s.hip, front, spine};
    // The head's axes: up to the crown and toward the face.
    const Vec up = s.up;
    const Frame head{s.head - up * 0.3f, Vec{-up.y * fs, up.x * fs}, up};

    auto hand = [&](int i) {
        const Vec d = unit(s.hand[i] - s.elbow[i]);
        const Frame f{s.hand[i], Vec{d.y * fs, -d.x * fs}, d};
        // A closed fist: the back of the hand, the knuckles, the thumb across.
        fig.shape(f, {{-1.1f, -1.0f}, {-1.6f, 0.6f}, {-1.2f, 1.9f}, {0.6f, 2.0f}, {1.6f, 1.2f}, {1.4f, -0.4f}}, kSkin);
        return f;
    };
    auto arm = [&](int i, float dim) {
        const Vec a = s.shoulder - spine * 0.6f, e = s.elbow[i], h = s.hand[i];
        const Vec d = unit(h - e);
        const Frame f = hand(i);
        // The forearm, bare below the sleeve.
        fig.limb(e, h, {{0.3f, 1.7f, 1.6f}, {0.65f, 1.35f, 1.3f}, {1.f, 1.1f, 1.1f}}, kSkin);
        // The sleeve: loose over the upper arm, wide at its cuff halfway down the forearm.
        fig.limb(a, e, {{-0.12f, 1.6f, 1.6f}, {0.12f, 2.6f, 2.6f}, {0.55f, 2.6f, 2.4f}, {1.f, 2.2f, 2.1f}}, kGi);
        fig.disc(e, 2.1f, kGi);
        fig.limb(e, h, {{0.f, 2.1f, 2.f}, {0.3f, 2.5f, 2.4f}, {0.52f, 2.8f, 2.7f}}, kGi, false);
        fig.flush(0.8f, 1.1f, dim);
        const Vec n{d.y * fs, -d.x * fs}, c = lerp(e, h, 0.5f);
        fig.stroke(c - n * 2.7f, c + n * 2.7f, shade(tone[kGi].lo, dim * 0.95f));      // the cuff's edge
        fig.stroke(f(-0.7f, 1.1f), f(0.9f, 1.1f), shade(tone[kSkin].lo, dim * 0.9f));  // the fingers
    };
    auto leg = [&](int i, float dim, bool hips) {
        const Vec k = s.knee[i], a = s.ankle[i];
        const Vec fd = unit(s.toe[i] - a);
        const Frame f{a, fd, Vec{-fd.y * fs, fd.x * fs}};  // x toward the toes, y toward the sole
        // The bare foot, with its heel and toes, and the ankle above it.
        fig.shape(f, {{-1.3f, -1.4f}, {-1.6f, 0.4f}, {-1.2f, 1.7f}, {0.6f, 1.8f}, {3.6f, 1.8f}, {4.9f, 1.6f}, {5.2f, 0.9f},
                      {4.6f, 0.3f}, {2.8f, -0.3f}, {1.2f, -1.1f}, {0.8f, -1.8f}}, kSkin);
        fig.limb(k, a, {{0.6f, 1.6f, 1.8f}, {0.85f, 1.3f, 1.4f}, {1.05f, 1.3f, 1.3f}}, kSkin);
        if (hips) fig.shape(body, {{-3.4f, 3.2f}, {2.9f, 3.2f}, {3.2f, 0.6f}, {2.f, -2.4f}, {-2.4f, -2.6f}, {-3.9f, -0.2f}}, kGi);
        // The trouser leg: full at the hip, loose down to just above the ankle.
        fig.limb(s.hip, k, {{-0.04f, 2.8f, 3.f}, {0.2f, 3.4f, 3.5f}, {0.55f, 3.1f, 3.f}, {1.f, 2.6f, 2.5f}}, kGi);
        fig.disc(k, 2.6f, kGi);
        fig.limb(k, a, {{0.f, 2.6f, 2.6f}, {0.45f, 2.6f, 2.7f}, {0.8f, 2.8f, 2.9f}}, kGi, false);
        fig.flush(1.f, 1.3f, dim);
        const Vec d = unit(a - k), n{d.y * fs, -d.x * fs}, c = lerp(k, a, 0.79f);
        fig.stroke(c - n * 2.8f, c + n * 2.7f, shade(tone[kGi].lo, dim * 0.92f));      // the hem
        fig.stroke(f(3.7f, 1.1f), f(4.7f, 1.1f), shade(tone[kSkin].lo, dim * 0.9f));  // the toes
        fig.stroke(c - n * 0.2f, lerp(k, a, 0.35f) - n * 0.4f, shade(tone[kGi].lo, dim));  // the crease down the leg
    };

    // ---- behind everything: the headband's tails

    {
        const Vec knot = head(-4.4f, 1.9f);
        const float w1 = std::sin(time * 11.f), w2 = std::sin(time * 11.f + 1.3f);
        const Vec t1 = knot + Vec{-fs * 7.f, 1.4f + w1 * 1.4f}, t2 = knot + Vec{-fs * 5.4f, 4.2f + w2 * 1.3f};
        fig.shape({knot + Vec{0.f, -0.7f}, lerp(knot, t1, 0.5f) + Vec{0.f, -1.f - w1 * 0.4f}, t1 + Vec{0.f, -0.8f},
                   t1 + Vec{fs * 0.8f, 0.8f}, knot + Vec{0.f, 0.8f}}, kBand);
        fig.shape({knot + Vec{-fs * 0.6f, 0.f}, t2 + Vec{-fs * 0.9f, -0.3f}, t2 + Vec{fs * 0.8f, 0.4f}, knot + Vec{fs * 0.6f, 0.4f}},
                  kBand);
        fig.flush(0.5f, 0.8f, 0.9f);
    }

    arm(kBack, 0.8f);
    leg(kBack, 0.78f, false);

    // ---- the body: the jacket over a chest and a waist, its skirt below the belt

    fig.limb(s.shoulder - spine, head(-0.9f, -2.2f), {{0.f, 1.9f, 2.f}, {0.5f, 1.6f, 1.7f}, {1.f, 1.8f, 1.8f}}, kSkin);  // the neck
    fig.shape(body, {{3.0f, -2.6f}, {3.4f, 1.f}, {4.2f, 6.f}, {4.6f, 10.6f}, {3.8f, 14.2f}, {1.4f, 16.4f}, {-1.8f, 16.8f},
                     {-4.1f, 14.6f}, {-4.5f, 11.f}, {-3.9f, 6.f}, {-3.9f, 1.f}, {-4.f, -2.6f}}, kGi);
    fig.shape(body, {{0.8f, 16.3f}, {2.9f, 15.f}, {3.9f, 12.4f}, {3.f, 12.f}, {1.8f, 14.f}}, kSkin);  // the chest in the V
    // The lapel, from behind the neck across the chest down to the belt.
    fig.shape(body, {{-0.4f, 16.6f}, {0.9f, 16.8f}, {3.6f, 12.6f}, {4.4f, 6.2f}, {4.3f, 3.4f}, {3.2f, 3.4f}, {3.3f, 6.4f},
                     {2.8f, 12.f}, {0.6f, 15.4f}}, kLapel, false);
    fig.flush(1.2f, 1.9f);
    fig.stroke(body(-1.8f, 5.f), body(-2.6f, 8.4f), tone[kGi].lo);  // folds at the waist
    fig.stroke(body(0.6f, 4.8f), body(0.2f, 7.2f), tone[kGi].lo);

    leg(kFront, 1.f, true);

    // The jacket's skirt over the near thigh, lifting with it.
    {
        const Vec td = unit(s.knee[kFront] - s.hip), tn{td.y * fs, -td.x * fs};
        fig.shape({body(3.3f, 3.f), s.hip + td * 3.4f + tn * 3.3f, s.hip + td * 3.8f - tn * 3.7f, body(-4.f, 3.f)}, kGi);
        fig.flush(0.9f, 1.4f);
    }

    // The belt, knotted in front, its two ends hanging.
    {
        fig.shape(body, {{-4.1f, 2.f}, {3.7f, 2.f}, {3.9f, 4.1f}, {-4.1f, 4.1f}}, kBelt, false);
        const Vec knot = body(3.7f, 3.f);
        const float w = std::sin(time * 5.f) * 0.5f;
        fig.shape({knot + Vec{-0.7f, 0.f}, knot + Vec{fs * (0.6f + w) - 0.7f, 5.8f}, knot + Vec{fs * (0.6f + w) + 0.9f, 6.f},
                   knot + Vec{0.8f, 0.f}}, kBelt);
        fig.shape({knot + Vec{-0.6f, 0.f}, knot + Vec{fs * (1.9f + w * 0.7f) - 0.6f, 4.8f},
                   knot + Vec{fs * (1.9f + w * 0.7f) + 1.f, 5.f}, knot + Vec{0.8f, 0.f}}, kBelt);
        fig.disc(knot, 1.3f, kBelt);
        fig.flush(0.6f, 0.9f);
    }

    // ---- the head, in profile: hair, the headband round the brow

    fig.shape(head, {{0.f, 4.6f}, {2.f, 4.f}, {3.2f, 2.6f}, {3.5f, 1.3f}, {3.1f, 0.6f}, {4.7f, -0.9f}, {3.6f, -1.3f}, {3.8f, -2.f},
                     {3.3f, -2.5f}, {3.5f, -3.4f}, {2.7f, -4.2f}, {1.5f, -4.2f}, {-0.8f, -2.8f}, {-2.6f, -2.8f}, {-3.8f, -0.8f},
                     {-4.f, 1.6f}, {-2.6f, 3.9f}}, kSkin, false);
    fig.shape(head, {{3.2f, 2.6f}, {2.4f, 4.2f}, {0.4f, 5.f}, {-2.4f, 4.5f}, {-4.2f, 2.6f}, {-4.5f, 0.f}, {-4.f, -1.8f},
                     {-2.8f, -2.7f}, {-2.f, -1.f}, {-1.4f, 0.8f}, {0.6f, 2.f}, {2.4f, 2.2f}}, kHair);
    fig.shape(head, {{3.7f, 1.8f}, {3.5f, 2.9f}, {0.f, 3.1f}, {-4.3f, 2.5f}, {-4.5f, 1.4f}, {0.f, 2.f}}, kBand, false);
    fig.disc(head(-4.5f, 1.9f), 1.f, kBand);  // the knot
    fig.flush(1.f, 1.5f);
    // The ear, the brow, the eye, the mouth.
    fig.stroke(head(-0.6f, 0.7f), head(-0.6f, -0.7f), tone[kSkin].lo);
    fig.stroke(head(1.6f, 1.1f), head(3.1f, 1.1f), flash ? ink : tone[kHair].base);
    fig.dot(head(1.9f, 0.4f), flash ? kWhite : opaque(0xF6F0E6));
    fig.dot(head(2.5f, 0.4f), ink);
    fig.stroke(head(2.4f, -2.6f), head(3.2f, -2.6f), flash ? ink : shade(tone[kSkin].lo, 0.85f));

    arm(kFront, 1.f);

    fig.draw(img);
}

}  // namespace kara::art
