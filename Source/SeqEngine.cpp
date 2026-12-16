// SeqEngine.cpp - see SeqEngine.h
#include "SeqEngine.h"
#include <algorithm>
#include <cmath>

namespace seqpig {

const std::array<LaneInfo, NL> LANES = {{
    {"On",    0,   1,   1, 0,  0.86f, 0.86f, 0.86f},
    {"Pitch", 0,  12,   0, 60, 0.98f, 0.55f, 0.20f},
    {"Oct",  -3,   3,   0, 20, 0.95f, 0.80f, 0.25f},
    {"Vel",   1, 127, 100, 35, 0.40f, 0.80f, 0.45f},
    {"Prob",  0, 100, 100, 0,  0.65f, 0.50f, 0.95f},
    {"Gate",  5, 200,  50, 0,  0.35f, 0.70f, 0.95f},
    {"CC",    0, 127,  64, 0,  0.95f, 0.45f, 0.65f},
    {"CC2",   0, 127,  64, 0,  0.30f, 0.85f, 0.80f},
    {"CC3",   0, 127,  64, 0,  0.75f, 0.90f, 0.35f},
    {"CC4",   0, 127,  64, 0,  0.98f, 0.62f, 0.35f},
}};

// Note weights read from Pigments' scale editor (Regen picks notes with these
// probabilities; Snap uses every note with a weight above 0).
const std::vector<ScaleInfo> SCALES = {
#include "../scales.inc"
};

const std::vector<int> RATE_TICKS = {1920, 960, 480, 240, 120, 60, 640, 320, 160, 80, 40, 1440, 720, 360, 180};
const std::vector<const char*> RATE_NAMES = {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/2T", "1/4T", "1/8T",
                                             "1/16T", "1/32T", "1/2D", "1/4D", "1/8D", "1/16D"};
const std::vector<int> REGEN_TICKS = {0, 120, 240, 480, 960, 1920, 3840, 7680, 15360};
const std::vector<const char*> REGEN_NAMES = {"Off", "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars"};
const std::vector<const char*> ARP_NAMES = {"As Played", "Up", "Down", "Up&Down Inc", "Up&Down Exc", "Random",
    "Down&Up Inc", "Down&Up Exc", "Converge", "Diverge", "Con&Diverge", "Pinky Up", "Pinky UpDown",
    "Thumb Up", "Thumb UpDown", "Random Walk", "Random Once"};
const std::vector<const char*> DIR_NAMES = {"Fwd", "Bwd", "Bounce", "Rand"};
const std::vector<const char*> PLAY_NAMES = {"Legato", "Mono", "Legato all"};   // 0 overlaps only where the Gate says, 2 every note

static int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
static long long mod(long long a, long long n) { return ((a % n) + n) % n; }

// =================================================================== Pattern
Pattern::Pattern() : rng(std::random_device{}()) {
    initLanes();
    regenAll(); // like Pigments, start from a random pattern
}

// ------------------------------------------------------------------ CC curve (MSEG)
float Mseg::value(double x) const {
    if (n <= 0) return 64;
    if (n == 1) return p[0].y;
    x = std::clamp(x, 0.0, 1.0);
    int i = 0;
    while (i < n - 2 && x > p[i + 1].x) ++i;
    const auto& a = p[i]; const auto& b = p[i + 1];
    const double w = b.x - a.x;
    double t = w > 1e-9 ? std::clamp((x - a.x) / w, 0.0, 1.0) : 1.0;
    const double c = std::clamp((double)a.c, -1.0, 1.0);
    const double f = c >= 0 ? std::pow(t, 1 + 4 * c) : 1 - std::pow(1 - t, 1 - 4 * c);
    return (float)(a.y + (b.y - a.y) * f);
}
void Mseg::setDefault() { n = 3; p[0] = {0, 0, 0}; p[1] = {0.5f, 127, 0}; p[2] = {1, 0, 0}; }
int Mseg::insert(float x, float y) {
    if (n >= MSEG_MAX || n < 2) return -1;
    x = std::clamp(x, 0.0f, 1.0f);
    int k = 1;
    while (k < n - 1 && p[k].x <= x) ++k;
    for (int j = n; j > k; --j) p[j] = p[j - 1];
    p[k] = {x, std::clamp(y, 0.0f, 127.0f), p[k - 1].c};
    ++n;
    return k;
}
void Mseg::remove(int i) {
    if (i <= 0 || i >= n - 1) return;
    for (int j = i; j < n - 1; ++j) p[j] = p[j + 1];
    --n;
}
void Mseg::rotate(double shift) {
    if (n < 2) return;
    double s = std::fmod(shift, 1.0); if (s < 0) s += 1;
    if (s < 1e-9 || s > 1 - 1e-9) return;
    const float edge = value(1 - s);                 // what lands on the new start / end
    std::vector<MsegPoint> q;
    q.push_back({(float)s, p[n - 1].y, p[n - 1].c});    // the old end, just left of the jump at s
    for (int i = 0; i < n - 1; ++i) {                    // every other point moves right, wrapping
        double x = p[i].x + s; if (x > 1) x -= 1;
        q.push_back({(float)x, p[i].y, p[i].c});
    }
    std::stable_sort(q.begin(), q.end(), [](const MsegPoint& a, const MsegPoint& b) { return a.x < b.x; });
    std::vector<MsegPoint> r;
    r.push_back({0, edge, 0});
    for (auto& pt : q) if (pt.x > 1e-6 && pt.x < 1 - 1e-6) r.push_back(pt);
    r.push_back({1, edge, 0});
    n = (int)std::min<size_t>(r.size(), MSEG_MAX);
    if ((int)r.size() > MSEG_MAX) { r[MSEG_MAX - 1] = r.back(); }
    for (int i = 0; i < n; ++i) p[i] = r[i];
}
void Mseg::invert() { for (int i = 0; i < n; ++i) p[i].y = 127 - p[i].y; }   // the bend follows time, so it stays
void Mseg::reverse() {
    std::array<MsegPoint, MSEG_MAX> q{};
    for (int i = 0; i < n; ++i) {
        q[i] = p[n - 1 - i]; q[i].x = 1 - q[i].x;
        q[i].c = i < n - 1 ? -p[n - 2 - i].c : 0;   // a segment's bend flips when it runs backwards
    }
    p = q;
}

const std::vector<const char*> SHAPE_NAMES = {"Triangle", "Ramp up", "Ramp down", "Square", "Pulse 25%", "Sine", "Exp rise",
    "Exp fall", "S-curve", "Bounce", "4 Steps", "Triangle x2", "Saw x2", "Flat", "Random"};

void Pattern::setShape(int c, int shape) {
    if (c < 0 || c >= NCC) return;
    pushHist();
    Mseg& m = mseg[c];
    auto set = [&m](std::initializer_list<MsegPoint> pts) { m.n = 0; for (auto& q : pts) if (m.n < MSEG_MAX) m.p[m.n++] = q; };
    switch (shape) {
        case 0: set({{0, 0, 0}, {0.5f, 127, 0}, {1, 0, 0}}); break;
        case 1: set({{0, 0, 0}, {1, 127, 0}}); break;
        case 2: set({{0, 127, 0}, {1, 0, 0}}); break;
        case 3: set({{0, 127, 0}, {0.5f, 127, 0}, {0.5f, 0, 0}, {1, 0, 0}}); break;
        case 4: set({{0, 127, 0}, {0.25f, 127, 0}, {0.25f, 0, 0}, {1, 0, 0}}); break;
        case 5: set({{0, 64, -0.18f}, {0.25f, 127, 0.18f}, {0.5f, 64, -0.18f}, {0.75f, 0, 0.18f}, {1, 64, 0}}); break;
        case 6: set({{0, 0, 0.6f}, {1, 127, 0}}); break;
        case 7: set({{0, 127, -0.6f}, {1, 0, 0}}); break;
        case 8: set({{0, 0, 0.5f}, {0.5f, 64, -0.5f}, {1, 127, 0}}); break;
        case 9: set({{0, 127, 0.5f}, {0.25f, 0, -0.5f}, {0.5f, 90, 0.5f}, {0.75f, 0, -0.5f}, {0.875f, 45, 0.5f}, {1, 0, 0}}); break;
        case 10: set({{0, 0, 0}, {0.25f, 0, 0}, {0.25f, 42, 0}, {0.5f, 42, 0}, {0.5f, 85, 0}, {0.75f, 85, 0}, {0.75f, 127, 0}, {1, 127, 0}}); break;
        case 11: set({{0, 0, 0}, {0.25f, 127, 0}, {0.5f, 0, 0}, {0.75f, 127, 0}, {1, 0, 0}}); break;
        case 12: set({{0, 0, 0}, {0.5f, 127, 0}, {0.5f, 0, 0}, {1, 127, 0}}); break;
        case 13: set({{0, 64, 0}, {1, 64, 0}}); break;
        default: {                                       // Random: 9 smooth points
            m.n = 9;
            for (int i = 0; i < 9; ++i) m.p[i] = {i / 8.0f, (float)std::lround(rand01() * 127), (float)(rand01() * 0.6 - 0.3)};
        }
    }
    msegGen[c] = m;
}

void Pattern::flipCurve(int c, bool rev) {
    if (c < 0 || c >= NCC) return;
    pushHist();
    if (rev) mseg[c].reverse(); else mseg[c].invert();
    msegGen[c] = mseg[c];
}

bool Pattern::addCCTrack() {
    if (ccTracks >= NCC) return false;
    resetLane(L_CC + ccTracks);
    amt[L_CC + ccTracks] = LANES[L_CC + ccTracks].amt; div[L_CC + ccTracks] = 1; llen[L_CC + ccTracks] = 16;
    ++ccTracks;
    return true;
}

bool Pattern::removeCCTrack(int c) {
    if (ccTracks <= 1 || c < 0 || c >= ccTracks) return false;
    for (int k = c; k < NCC - 1; ++k) {
        const int a = L_CC + k, b = a + 1;
        base[a] = base[b]; gen[a] = gen[b]; amt[a] = amt[b]; div[a] = div[b]; llen[a] = llen[b];
        mseg[k] = mseg[k + 1]; msegGen[k] = msegGen[k + 1]; P.ccnum[k] = P.ccnum[k + 1];
    }
    --ccTracks;
    return true;
}

void Pattern::setCurve(int c, const Mseg& m) {
    if (c < 0 || c >= NCC || m.n < 2) return;
    pushHist();
    mseg[c] = m; msegGen[c] = m;
}

// ------------------------------------------------------------------ LFO and rhythm shapes
const std::vector<const char*> LFO_NAMES = {"Sine", "Triangle", "Saw up", "Saw down", "Square", "S&H (random steps)", "Smooth random"};
bool lfoIsRandom(int kind) { return kind >= 5; }
int lfoRate(int kind, int r) { r = std::clamp(r, 0, LFO_RATES - 1); return lfoIsRandom(kind) ? 4 << r : 1 << r; }

namespace {
struct Builder {
    Mseg m;
    Builder() { m.n = 0; }
    void add(double x, double y, double c = 0) { if (m.n < MSEG_MAX) m.p[m.n++] = {(float)x, (float)std::clamp(y, 0.0, 127.0), (float)c}; }
};
// a step function: level[i] holds from start[i] to the next start (x in 0..1, start[0] = 0)
Mseg steps(const std::vector<std::pair<double, double>>& lv) {
    Builder b;
    double cur = lv[0].second;
    b.add(0, cur);
    for (size_t i = 1; i < lv.size(); ++i) {
        if (lv[i].second == cur) continue;
        b.add(lv[i].first, cur); b.add(lv[i].first, lv[i].second); cur = lv[i].second;
    }
    b.add(1, cur);
    return b.m;
}
// gates on 16 slots: (slot, width in slots, level)
Mseg gates(const std::vector<std::array<double, 3>>& g) {
    std::vector<std::pair<double, double>> lv;
    if (g.empty() || g[0][0] > 0) lv.push_back({0, 0});
    for (auto& p : g) {
        if (!lv.empty() && lv.back().first == p[0] / 16) lv.back().second = p[2]; else lv.push_back({p[0] / 16, p[2]});
        if (p[0] + p[1] < 16) lv.push_back({(p[0] + p[1]) / 16, 0});
    }
    return steps(lv);
}
}

Mseg lfoShape(int kind, int r, const std::function<double()>& rand01) {
    const int n = lfoRate(kind, r);
    Builder b;
    switch (kind) {
        case 0:   // sine: four bent quarters per cycle
            for (int k = 0; k < n; ++k) {
                const double s = (double)k / n, q = 0.25 / n;
                b.add(s, 64, -0.18); b.add(s + q, 127, 0.18); b.add(s + 2 * q, 64, -0.18); b.add(s + 3 * q, 0, 0.18);   // within ~1 of a true sine
            }
            b.add(1, 64);
            return b.m;
        case 1:
            for (int k = 0; k < n; ++k) { b.add((double)k / n, 0); b.add((k + 0.5) / n, 127); }
            b.add(1, 0);
            return b.m;
        case 2: case 3: {   // ramps, dropping straight back between cycles
            const double lo = kind == 2 ? 0 : 127, hi = 127 - lo;
            b.add(0, lo);
            for (int k = 1; k <= n; ++k) { b.add((double)k / n, hi); if (k < n) b.add((double)k / n, lo); }
            return b.m;
        }
        case 4: {
            std::vector<std::pair<double, double>> lv;
            for (int k = 0; k < n; ++k) { lv.push_back({(double)k / n, 127}); lv.push_back({(k + 0.5) / n, 0}); }
            return steps(lv);
        }
        case 5: {
            std::vector<std::pair<double, double>> lv;
            for (int k = 0; k < n; ++k) lv.push_back({(double)k / n, std::round(rand01() * 127)});
            return steps(lv);
        }
        default:
            for (int k = 0; k < n; ++k) b.add((double)k / n, std::round(rand01() * 127), rand01() * 0.4 - 0.2);
            b.add(1, b.m.p[0].y);   // ends where it starts, so it loops smoothly
            return b.m;
    }
}

const std::vector<const char*> RHYTHM_NAMES = {"Gate 1/4", "Gate 1/8", "Gate 1/16", "Off-beat (house)", "Dotted 1/8", "Tresillo 3-3-2",
    "Clave 3-2", "Trance gate", "Sidechain pump 1/4", "Sidechain pump 1/8", "Pluck 1/4", "Pluck 1/8", "Accents 1/16", "Stutter", "Build-up"};

Mseg rhythmShape(int kind) {
    std::vector<std::array<double, 3>> g;
    auto every = [&g](double step, double width) { for (double s = 0; s < 16; s += step) g.push_back({s, width, 127}); };
    auto at = [&g](std::initializer_list<double> slots, double width) { for (double s : slots) g.push_back({s, width, 127}); };
    Builder b;
    switch (kind) {
        case 0: every(4, 2); break;
        case 1: every(2, 1); break;
        case 2: every(1, 0.5); break;
        case 3: at({2, 6, 10, 14}, 2); break;
        case 4: at({0, 3, 6, 9, 12}, 1.5); break;
        case 5: at({0, 3, 6, 8, 11, 14}, 1); break;
        case 6: at({0, 3, 6, 10, 12}, 1); break;
        case 7: at({0, 2, 3, 5, 7, 8, 10, 11, 13, 14}, 0.75); break;
        case 8: case 9: {   // drops on the beat, then swells back up
            const int beats = kind == 8 ? 4 : 8;
            b.add(0, 0, -0.6);
            for (int k = 1; k <= beats; ++k) { b.add((double)k / beats, 127); if (k < beats) b.add((double)k / beats, 0, -0.6); }
            return b.m;
        }
        case 10: case 11: {   // jumps up on the beat, decays away
            const int beats = kind == 10 ? 4 : 8;
            b.add(0, 127, 0.6);
            for (int k = 1; k <= beats; ++k) { b.add((double)k / beats, 0); if (k < beats) b.add((double)k / beats, 127, 0.6); }
            return b.m;
        }
        case 12: {
            std::vector<std::pair<double, double>> lv;
            for (int s = 0; s < 16; ++s) lv.push_back({s / 16.0, s % 4 == 0 ? 127.0 : s % 2 == 0 ? 72.0 : 32.0});
            return steps(lv);
        }
        case 13: at({0, 1, 2, 3}, 0.5); at({4, 6}, 1); g.push_back({8, 4, 127}); at({12, 13, 14, 15}, 0.5); break;
        default: for (int s = 0; s < 16; ++s) g.push_back({(double)s, 0.5, std::round(127.0 * (s + 1) / 16)}); break;
    }
    return gates(g);
}

// ------------------------------------------------------------------ step presets (right-click a track's steps)
namespace {
using A16 = std::array<int, 16>;
A16 fn(const std::function<int(int)>& f) { A16 a{}; for (int i = 0; i < 16; ++i) a[(size_t)i] = f(i); return a; }
A16 rep4(int a, int b, int c, int d) { return fn([=](int i) { const int q[4] = {a, b, c, d}; return q[i % 4]; }); }
A16 hits(std::initializer_list<int> at, int on, int off) { A16 a; a.fill(off); for (int i : at) a[(size_t)i] = on; return a; }
A16 ramp(int from, int to) { return fn([=](int i) { return (int)std::lround(from + (to - from) * i / 15.0); }); }
A16 all(int v) { A16 a; a.fill(v); return a; }
}

const std::vector<StepPreset>& stepPresets(int lane) {
    static const std::vector<StepPreset> none;
    static const std::vector<StepPreset> on = {
        {"All on", all(1)},
        {"All off", all(0)},
        {"Four on the floor", rep4(1, 0, 0, 0)},
        {"8ths", rep4(1, 0, 1, 0)},
        {"Off-beats (house)", rep4(0, 0, 1, 0)},
        {"Every other 16th, off", rep4(0, 1, 0, 1)},
        {"Gallop", rep4(1, 0, 1, 1)},
        {"Reverse gallop", rep4(1, 1, 0, 1)},
        {"Backbeat (2 & 4)", hits({4, 12}, 1, 0)},
        {"Half-time", hits({0, 8}, 1, 0)},
        {"Tresillo 3-3-2", hits({0, 3, 6, 8, 11, 14}, 1, 0)},
        {"Son clave 3-2", hits({0, 3, 6, 10, 12}, 1, 0)},
        {"Rumba clave 3-2", hits({0, 3, 7, 10, 12}, 1, 0)},
        {"Bossa nova", hits({0, 3, 6, 10, 13}, 1, 0)},
        {"Dembow", hits({0, 3, 4, 6, 8, 11, 12, 14}, 1, 0)},
        {"Dotted 8ths", hits({0, 3, 6, 9, 12, 15}, 1, 0)},
        {"Acid 303", {{1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1}}},
        {"Techno roll", {{1, 0, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0}}},
        {"Syncopated funk", {{1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1}}},
        {"UK garage (2-step)", hits({0, 6, 10, 11}, 1, 0)},
        {"Sparse", hits({0, 7, 10}, 1, 0)},
        {"Fill at the end", fn([](int i) { return i < 12 ? (i % 4 == 0 ? 1 : 0) : 1; })},
    };
    static const std::vector<StepPreset> pitch = {
        {"Root", all(0)},
        {"Octave bounce", rep4(0, 12, 0, 12)},
        {"Root - fifth", {{0, 0, 7, 0, 0, 0, 7, 0, 0, 0, 7, 0, 0, 7, 0, 7}}},
        {"Root - fifth - octave", rep4(0, 7, 12, 7)},
        {"Major arp", rep4(0, 4, 7, 12)},
        {"Minor arp", rep4(0, 3, 7, 12)},
        {"Minor arp up/down", {{0, 3, 7, 12, 7, 3, 0, 3, 0, 3, 7, 12, 10, 7, 3, 0}}},
        {"Minor pentatonic run", {{0, 3, 5, 7, 10, 12, 10, 7, 5, 3, 0, 3, 5, 7, 10, 12}}},
        {"Walking bass", {{0, 3, 5, 7, 10, 7, 5, 3, 0, 5, 7, 10, 12, 10, 7, 5}}},
        {"Acid line 1", {{0, 0, 12, 0, 3, 0, 12, 5, 0, 0, 7, 0, 12, 3, 10, 0}}},
        {"Acid line 2", {{0, 12, 0, 0, 7, 0, 10, 12, 0, 0, 3, 0, 5, 7, 12, 0}}},
        {"Dub (root, 7th, octave)", {{0, 0, 10, 12, 0, 0, 7, 10, 0, 0, 10, 12, 0, 5, 7, 10}}},
        {"Phrygian riff", {{0, 1, 0, 0, 3, 1, 0, 7, 0, 1, 0, 0, 5, 3, 1, 0}}},
        {"Semitone trill", rep4(0, 1, 0, 1)},
        {"Chromatic climb", {{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 7, 5, 3}}},
    };
    static const std::vector<StepPreset> oct = {
        {"All 0", all(0)},
        {"Up on the beats", rep4(1, 0, 0, 0)},
        {"Down on the beats", rep4(-1, 0, 0, 0)},
        {"Up on the off-beats (1/8)", rep4(0, 0, 1, 0)},
        {"Down on the off-beats (1/8)", rep4(0, 0, -1, 0)},
        {"Up every other step", rep4(0, 1, 0, 1)},
        {"Gallop (every 3rd up)", fn([](int i) { return i % 3 == 2 ? 1 : 0; })},
        {"Tresillo jumps 3-3-2", hits({0, 3, 6, 8, 11, 14}, 1, 0)},
        {"Acid jumps", {{0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 1, 0}}},
        {"Octave hops", {{0, 1, 0, -1, 0, 0, 1, 0, -1, 0, 1, 0, 0, -1, 0, 1}}},
        {"Climb per beat", fn([](int i) { return i / 4 - 1; })},
        {"Drop on the last beat", fn([](int i) { return i >= 12 ? -1 : 0; })},
        {"Up on the backbeat (2 & 4)", hits({4, 12}, 1, 0)},
    };
    static const std::vector<StepPreset> vel = {
        {"Flat 100", all(100)},
        {"Accent the beats", rep4(120, 80, 80, 80)},
        {"Accent the off-beats", rep4(75, 75, 120, 75)},
        {"Backbeat (2 & 4)", fn([](int i) { return i == 4 || i == 12 ? 127 : i % 2 == 0 ? 95 : 70; })},
        {"Tambourine 16ths", fn([](int i) { return i == 4 || i == 12 ? 127 : i % 4 == 0 ? 96 : i % 2 == 0 ? 84 : 52; })},
        {"Tambourine (Motown, 8ths + ghosts)", fn([](int i) { return i == 4 || i == 12 ? 127 : i % 2 == 0 ? 90 : (i % 4 == 1 ? 46 : 38); })},
        {"Shaker 16ths", rep4(80, 55, 110, 55)},
        {"Hi-hat 16ths", rep4(110, 60, 85, 60)},
        {"Ghost notes", rep4(110, 40, 40, 70)},
        {"Tresillo accents 3-3-2", hits({0, 3, 6, 8, 11, 14}, 127, 70)},
        {"Swell per beat", rep4(60, 80, 100, 127)},
        {"Crescendo", ramp(40, 127)},
        {"Decrescendo", ramp(127, 40)},
        {"Humanize (100 +/- 8)", {{100, 92, 104, 95, 101, 90, 106, 97, 99, 93, 105, 94, 102, 91, 107, 96}}},
    };
    static const std::vector<StepPreset> prob = {
        {"All 100%", all(100)},
        {"Sure beats, loose rest (60%)", rep4(100, 60, 60, 60)},
        {"Off-beats 50%", rep4(100, 50, 100, 50)},
        {"Sparse (beats sure, rest 30%)", rep4(100, 30, 30, 30)},
        {"Ghost layer", rep4(100, 40, 80, 40)},
        {"Humanize (90%)", rep4(100, 90, 90, 90)},
        {"Fill at the end", fn([](int i) { return i < 12 ? 100 : 50; })},
        {"Fade out", ramp(100, 20)},
        {"Fade in", ramp(20, 100)},
        {"Random-ish", {{100, 40, 70, 30, 90, 50, 60, 20, 100, 30, 80, 40, 90, 60, 50, 25}}},
    };
    static const std::vector<StepPreset> gate = {
        {"50% (default)", all(50)},
        {"Staccato 25%", all(25)},
        {"Very short 10%", all(10)},
        {"Legato 100%", all(100)},
        {"Slide all (115%)", all(115)},
        {"Long 150%", all(150)},
        {"Short - long", rep4(30, 90, 30, 90)},
        {"Long on the beats", rep4(90, 30, 30, 30)},
        {"Long on the off-beats", rep4(30, 30, 90, 30)},
        {"Gallop", fn([](int i) { return i % 3 == 0 ? 80 : 25; })},
        {"Slide every 4th step", rep4(50, 50, 50, 115)},
        {"Acid slides", hits({3, 7, 10, 14}, 115, 50)},
        {"Swell (short to long)", ramp(15, 100)},
        {"Decay (long to short)", ramp(100, 15)},
    };
    switch (lane) {
        case L_ON: return on;
        case L_PITCH: return pitch;
        case L_OCT: return oct;
        case L_VEL: return vel;
        case L_PROB: return prob;
        case L_GATE: return gate;
        default: return none;
    }
}

void Pattern::applyStepPreset(int lane, int index) {
    const auto& list = stepPresets(lane);
    if (index < 0 || index >= (int)list.size()) return;
    pushHist();
    for (int i = 0; i < NSTEPS; ++i)
        setStep(lane, i, std::clamp(list[(size_t)index].v[(size_t)(i % 16)], LANES[lane].min, LANES[lane].max));
}

Pattern::StepValues Pattern::getStepValues(int i) const {
    StepValues v{};
    for (int l = 0; l < 6; ++l) v[(size_t)l] = eff(l, std::clamp(i, 0, NSTEPS - 1));
    return v;
}

void Pattern::setStepValues(int i, const StepValues& v) {
    if (i < 0 || i >= NSTEPS) return;
    pushHist();
    for (int l = 0; l < 6; ++l) setStep(l, i, std::clamp(v[(size_t)l], LANES[l].min, LANES[l].max));
}

void Pattern::insertStep(int i) {
    if (i < 0 || i >= NSTEPS) return;
    pushHist();
    for (auto* arr : {&base, &gen})
        for (int l = 0; l < 6; ++l) {
            for (int j = NSTEPS - 1; j > i; --j) (*arr)[l][j] = (*arr)[l][j - 1];
            (*arr)[l][i] = defaultStep(l, i);
        }
}

void Pattern::deleteStep(int i) {
    if (i < 0 || i >= NSTEPS) return;
    pushHist();
    for (auto* arr : {&base, &gen})
        for (int l = 0; l < 6; ++l) {
            for (int j = i; j < NSTEPS - 1; ++j) (*arr)[l][j] = (*arr)[l][j + 1];
            (*arr)[l][NSTEPS - 1] = defaultStep(l, NSTEPS - 1);
        }
}

void Pattern::clearStep(int i) {
    if (i < 0 || i >= NSTEPS) return;
    pushHist();
    for (int l = 0; l < 6; ++l) setStep(l, i, defaultStep(l, i));
}

void Pattern::copyFirstHalf() {
    pushHist();
    for (auto* arr : {&base, &gen})
        for (int l = 0; l < 6; ++l)
            for (int i = 0; i < NSTEPS / 2; ++i) (*arr)[l][i + NSTEPS / 2] = (*arr)[l][i];
}

void Pattern::clearPastLength() {
    pushHist();
    for (int l = 0; l < 6; ++l)
        for (int i = laneLen(l); i < NSTEPS; ++i) setStep(l, i, l == L_ON ? 0 : defaultStep(l, i));
}

void Pattern::transposePitch(int semis) {
    pushHist();
    for (auto* arr : {&base, &gen})   // the drawn and the regenerated steps both move
        for (int i = 0; i < NSTEPS; ++i) {
            const int total = (*arr)[L_PITCH][i] + 12 * (*arr)[L_OCT][i] + semis;
            const int o = std::clamp((int)std::floor(total / 12.0), LANES[L_OCT].min, LANES[L_OCT].max);
            (*arr)[L_OCT][i] = o;
            (*arr)[L_PITCH][i] = std::clamp(total - 12 * o, LANES[L_PITCH].min, LANES[L_PITCH].max);
        }
}

bool Mseg::operator==(const Mseg& o) const {
    if (n != o.n) return false;
    for (int i = 0; i < n; ++i) if (p[i].x != o.p[i].x || p[i].y != o.p[i].y || p[i].c != o.p[i].c) return false;
    return true;
}

// Default value of a step. The CC track starts as a triangle over 16 steps (0 up to 127 at step 9, back down),
// repeated on steps 17-32; every other track starts flat at its default.
int defaultStep(int l, int i) {
    if (!isCC(l)) return LANES[l].def;
    const int k = i % 16;
    return (int)std::lround(127.0 * (k <= 8 ? k : 16 - k) / 8.0);
}

void Pattern::initLanes() {
    for (int l = 0; l < NL; ++l) {
        for (int i = 0; i < NSTEPS; ++i) base[l][i] = gen[l][i] = defaultStep(l, i);
        if (isCC(l)) { mseg[l - L_CC].setDefault(); msegGen[l - L_CC] = mseg[l - L_CC]; }
        amt[l] = LANES[l].amt; div[l] = 1; llen[l] = 16;
    }
    ccTracks = 1;
    lock.fill(0);
    for (auto& row : cellLock) row.fill(0);
    hasGen = false;
}

void Pattern::setStep(int l, int i, int v) { base[l][i] = v; gen[l][i] = v; }

void Pattern::clearPattern() {
    pushHist();                 // so Undo can bring the pattern back
    auto a = amt; auto d = div; auto ln = llen; const int cc = ccTracks;
    initLanes();
    amt = a; div = d; llen = ln; ccTracks = cc;   // Clear keeps the CC tracks you added
}

void Pattern::resetLane(int l) {
    for (int i = 0; i < NSTEPS; ++i) setStep(l, i, defaultStep(l, i));
    if (isCC(l)) { mseg[l - L_CC].setDefault(); msegGen[l - L_CC] = mseg[l - L_CC]; }
}

void Pattern::rotateLane(int l, int d) {
    int n = laneLen(l);
    if (isCC(l)) { mseg[l - L_CC].rotate((double)d / std::max(1, n)); msegGen[l - L_CC].rotate((double)d / std::max(1, n)); }
    auto b = base[l], g = gen[l];
    for (int i = 0; i < n; ++i) {
        int src = (int)mod(i - d, n);
        base[l][i] = b[src]; gen[l][i] = g[src];
    }
}

int Pattern::pickDegree() {
    const auto& w = SCALES[clampi(P.scale, 0, (int)SCALES.size() - 1)].w;
    double tot = 0; for (double x : w) tot += x;
    double r = rand01() * tot;
    for (int i = 0; i < 12; ++i) { r -= w[i]; if (r < 0) return i; }
    return 0;
}

int Pattern::snapToScale(int p) const {
    const auto& w = SCALES[clampi(P.scale, 0, (int)SCALES.size() - 1)].w;
    int oct = (int)std::floor(p / 12.0), s = p - oct * 12, best = s, bd = 99;
    for (int d = -6; d <= 6; ++d) {
        int c = s + d, m = (int)mod(c, 12);
        if (w[m] > 0 && std::abs(d) < bd) { bd = std::abs(d); best = c; }
        else if (w[m] > 0 && std::abs(d) == bd && c < best) best = c;
    }
    return oct * 12 + best;
}

void Pattern::regenLane(int l) {
    if (!hasGen) gen = base;
    if (isCC(l)) {                                   // a CC curve: move each point's height towards a random value
        const int k = l - L_CC;
        msegGen[k] = mseg[k];
        const double a = amt[l] / 100.0;
        if (a > 0) for (int i = 0; i < msegGen[k].n; ++i)
            msegGen[k].p[i].y = (float)std::clamp(mseg[k].p[i].y + a * (rand01() * 127 - mseg[k].p[i].y), 0.0, 127.0);
    }
    double a = amt[l] / 100.0;
    int lo = LANES[l].min, hi = LANES[l].max;
    for (int i = 0; i < NSTEPS; ++i) {
        if (lock[i] || (l < 6 && cellLock[l][i])) { gen[l][i] = base[l][i]; continue; }
        int b = base[l][i], v = b;
        if (a > 0) {
            switch (l) {
                case L_ON: v = (rand01() < a) ? (rand01() < 0.7 ? 1 : 0) : b; break;
                case L_PITCH:
                    if (rand01() < a) { v = pickDegree(); if (v == 0 && rand01() < 0.25) v = 12; }
                    break;
                case L_OCT:
                    if (rand01() < a) {
                        double r = rand01();
                        v = r < 0.6 ? 0 : (r < 0.8 ? 1 : (r < 0.95 ? -1 : (rand01() < 0.5 ? 2 : -2)));
                    }
                    break;
                default:
                    v = (int)std::lround(b + a * (lo + rand01() * (hi - lo) - b));
            }
        }
        gen[l][i] = clampi(v, lo, hi);
    }
    hasGen = true;
}

void Pattern::regenAll() { for (int l = 0; l < NL; ++l) if (amt[l] > 0 || !hasGen) regenLane(l); }

void Pattern::pushHist() { hist.push_back({base, gen, hasGen, mseg, msegGen}); if (hist.size() > 32) hist.erase(hist.begin()); fut.clear(); }
void Pattern::regen() { pushHist(); regenAll(); }
void Pattern::regenLaneWithHistory(int l) { pushHist(); regenLane(l); }
bool Pattern::undo() {
    if (hist.empty()) return false;
    fut.push_back({base, gen, hasGen, mseg, msegGen});
    auto s = hist.back(); hist.pop_back();
    base = s.b; gen = s.g; hasGen = s.h; mseg = s.m; msegGen = s.mg; return true;
}
bool Pattern::redo() {
    if (fut.empty()) return false;
    hist.push_back({base, gen, hasGen, mseg, msegGen});
    auto s = fut.back(); fut.pop_back();
    base = s.b; gen = s.g; hasGen = s.h; mseg = s.m; msegGen = s.mg; return true;
}

int Pattern::laneLen(int l) const { return std::min(llen[l], P.len); } // polymetry always on; Len caps every lane

int Pattern::laneIndex(Ctx& c, int l, long long tt) {
    int n = laneLen(l);
    long long k = (long long)std::floor((double)tt / div[l]);
    if (n <= 1) return 0;
    switch (P.dir) {
        case 1: return n - 1 - (int)mod(k, n);
        case 2: { long long per = 2LL * n - 2, p = mod(k, per); return (int)(p < n ? p : per - p); }
        case 3:
            if (c.lastK[l] != k) { c.lastK[l] = k; c.ridx[l] = (int)(rand01() * n); }
            return c.ridx[l];
        default: return (int)mod(k, n);
    }
}

std::vector<int> Pattern::arpNotes(const std::vector<int>& held) {
    std::vector<int> src = held, up = held, dn, o;
    if (src.empty()) return {};
    std::sort(up.begin(), up.end());
    dn.assign(up.rbegin(), up.rend());
    int n = (int)up.size();
    auto inner = [](const std::vector<int>& a) { return a.size() < 3 ? std::vector<int>{} : std::vector<int>(a.begin() + 1, a.end() - 1); };
    auto cat = [](std::vector<int> a, const std::vector<int>& b) { a.insert(a.end(), b.begin(), b.end()); return a; };
    auto converge = [](const std::vector<int>& s) {
        std::vector<int> r; int lo = 0, hi = (int)s.size() - 1;
        while (lo <= hi) { r.push_back(s[lo]); if (hi != lo) r.push_back(s[hi]); ++lo; --hi; }
        return r;
    };
    switch (P.arppat) {
        case 0: return src;
        case 1: return up;
        case 2: return dn;
        case 3: return cat(up, dn);
        case 4: return cat(up, inner(dn));
        case 6: return cat(dn, up);
        case 7: return cat(dn, inner(up));
        case 8: return converge(up);
        case 9: { auto r = converge(up); std::reverse(r.begin(), r.end()); return r; }
        case 10: { auto r = converge(up); auto rr = r; std::reverse(rr.begin(), rr.end()); return cat(r, inner(rr)); }
        case 11: case 12: {
            if (n < 2) return up;
            std::vector<int> lows(up.begin(), up.end() - 1), seq = lows;
            if (P.arppat == 12) { auto rv = lows; std::reverse(rv.begin(), rv.end()); seq = cat(lows, inner(rv)); }
            for (int x : seq) { o.push_back(x); o.push_back(up[n - 1]); }
            return o;
        }
        case 13: case 14: {
            if (n < 2) return up;
            std::vector<int> highs(up.begin() + 1, up.end()), seq = highs;
            if (P.arppat == 14) { auto rv = highs; std::reverse(rv.begin(), rv.end()); seq = cat(highs, inner(rv)); }
            for (int x : seq) { o.push_back(up[0]); o.push_back(x); }
            return o;
        }
        case 16: {
            // shuffled once per chord: deterministic shuffle keyed on the chord
            std::vector<int> r = up;
            unsigned key = 2166136261u; for (int x : up) key = (key ^ (unsigned)x) * 16777619u;
            std::mt19937 g(key); std::shuffle(r.begin(), r.end(), g);
            return r;
        }
        default: return up; // 5 Random and 15 Random Walk pick from the sorted notes
    }
}

StepEvent Pattern::computeEvent(Ctx& c, const std::vector<int>& held) {
    StepEvent e;
    long long t = c.t, tt = P.resetsteps > 0 ? t % P.resetsteps : t;
    std::array<int, NL> idx{};
    for (int l = 0; l < NL; ++l) idx[l] = laneIndex(c, l, tt);
    c.pos = idx;
    e.play = eff(L_ON, idx[L_ON]) > 0 && rand01() * 100 < eff(L_PROB, idx[L_PROB]);
    e.rel = 12 * eff(L_OCT, idx[L_OCT]);
    if (P.mode == 0) {
        int p = eff(L_PITCH, idx[L_PITCH]) + P.transpose;
        if (P.snap) p = snapToScale(p);
        e.rel += p;
    } else {
        auto notes = arpNotes(held);
        if (notes.empty()) e.play = false;
        else if (e.play) {
            int n = (int)notes.size();
            if (P.arppat == 5) e.base = notes[(int)(rand01() * n)];
            else if (P.arppat == 15) {
                c.walk = clampi(c.walk + (rand01() < 0.5 ? -1 : 1), 0, n - 1);
                if (n > 1 && c.walk == c.walkPrev) c.walk = c.walk == 0 ? 1 : c.walk - 1;
                c.walkPrev = c.walk;
                e.base = notes[c.walk];
            } else e.base = notes[c.arpIdx % n];
            c.arpIdx++;
        }
    }
    e.svel = eff(L_VEL, idx[L_VEL]);
    e.legato = (P.playmode == 2);
    e.swing = (t % 2 == 1) ? (2 * P.swing / 100 - 1) : 0;
    e.gate = std::max(0.01, eff(L_GATE, idx[L_GATE]) / 100.0);
    return e;
}

int Pattern::autoRegenEvery() const {
    int rt = REGEN_TICKS[clampi(P.autoregen, 0, (int)REGEN_TICKS.size() - 1)];
    return rt ? std::max(1, (int)std::lround((double)rt / RATE_TICKS[P.rate])) : 0;
}

std::vector<double> Pattern::getState() const {
    std::vector<double> a{6, hasGen ? 1.0 : 0.0};
    for (int l = 0; l < NL; ++l) for (int v : base[l]) a.push_back(v);
    for (int l = 0; l < NL; ++l) for (int v : gen[l]) a.push_back(v);
    for (int v : amt) a.push_back(v);
    for (int v : div) a.push_back(v);
    for (int v : llen) a.push_back(v);
    for (int v : lock) a.push_back(v);
    a.push_back(P.autoregen);
    a.push_back(ccTracks);
    for (int k = 0; k < NCC; ++k)
        for (const Mseg* m : {&mseg[k], &msegGen[k]}) {
            a.push_back(m->n);
            for (int i = 0; i < m->n; ++i) { a.push_back(m->p[i].x); a.push_back(m->p[i].y); a.push_back(m->p[i].c); }
        }
    for (const auto& row : cellLock) for (int v : row) a.push_back(v);   // single-step locks (at the end, so older states still load)
    return a;
}

bool Pattern::setState(const std::vector<double>& a) {
    const size_t need = 2 + 2 * NL * NSTEPS + 3 * NL + NSTEPS;
    if (a.size() < need || a[0] != 6) return false;
    size_t k = 2;
    hasGen = a[1] > 0;
    for (int l = 0; l < NL; ++l) for (int i = 0; i < NSTEPS; ++i) base[l][i] = (int)a[k++];
    for (int l = 0; l < NL; ++l) for (int i = 0; i < NSTEPS; ++i) gen[l][i] = (int)a[k++];
    for (int l = 0; l < NL; ++l) amt[l] = (int)a[k++];
    for (int l = 0; l < NL; ++l) div[l] = std::max(1, (int)a[k++]);
    for (int l = 0; l < NL; ++l) llen[l] = clampi((int)a[k++], 1, NSTEPS);
    for (int i = 0; i < NSTEPS; ++i) lock[i] = (int)a[k++];
    if (k < a.size()) P.autoregen = clampi((int)a[k++], 0, (int)REGEN_TICKS.size() - 1);
    for (int c = 0; c < NCC; ++c) { mseg[c].setDefault(); msegGen[c] = mseg[c]; }
    ccTracks = k < a.size() ? clampi((int)a[k++], 1, NCC) : 1;
    for (int c = 0; c < NCC; ++c)
        for (Mseg* m : {&mseg[c], &msegGen[c]}) {
            if (k >= a.size()) break;
            const int cnt = clampi((int)a[k++], 0, MSEG_MAX);
            if (cnt < 2 || k + 3 * (size_t)cnt > a.size()) break;
            m->n = cnt;
            for (int i = 0; i < cnt; ++i) { m->p[i].x = (float)a[k]; m->p[i].y = (float)a[k + 1]; m->p[i].c = (float)a[k + 2]; k += 3; }
        }
    for (auto& row : cellLock) row.fill(0);
    if (k + 6 * (size_t)NSTEPS <= a.size())
        for (auto& row : cellLock) for (auto& v : row) v = a[k++] != 0 ? 1 : 0;
    hist.clear(); fut.clear();
    return true;
}

// =================================================================== Scheduler
void Scheduler::reset() {
    running = false; wasPlaying = false; held.clear(); pend.clear();
    sounding.fill(0); offId.fill(0); monoNote = -1; lastPlayedT = -1; absStart = 0;
    shownPos.fill(-1);
}

double Scheduler::stepSamples(const HostInfo& h) const {
    double bpm = h.bpm > 0 ? h.bpm : 120;
    return RATE_TICKS[pat.P.rate] / 480.0 * 60.0 / bpm * sr;
}

void Scheduler::schedule(double at, int note, int vel) {
    if (vel > 0) {
        // the same pitch is still scheduled to sound: end it right here first
        if (offId[note]) { cancelOff(note); pend.push_back({at, note, 0, nextId++}); }
    }
    pend.push_back({at, note, vel, nextId++});
}
void Scheduler::scheduleOff(double at, int note) {
    cancelOff(note);
    offId[note] = nextId;
    pend.push_back({at, note, 0, nextId++});
}
void Scheduler::cancelOff(int note) {
    if (!offId[note]) return;
    long long id = offId[note];
    pend.erase(std::remove_if(pend.begin(), pend.end(), [id](const Pend& p) { return p.id == id; }), pend.end());
    offId[note] = 0;
}

void Scheduler::playStep(long long t, double atAbs, const HostInfo& h) {
    double ss = stepSamples(h);
    int n = pat.autoRegenEvery();
    if (n > 0 && t > 0 && t % n == 0) { pat.regen(); patternChanged = true; }
    ctx.t = t;
    StepEvent e = pat.computeEvent(ctx, held);
    shownPos = ctx.pos;
    lastPlayedT = t;
    ++playedSteps;
    for (int c = 0; c < pat.ccTracks && c < NCC; ++c) {   // CC curves: 8 values per step, notes or not, when the value changes
        const int num = pat.P.ccnum[c], l = L_CC + c;
        if (num < 0) continue;
        const int len = std::max(1, pat.laneLen(l)), dv = std::max(1, pat.div[l]);
        const double span = (double)len * dv, pos = (double)ctx.pos[l] * dv + (double)(t % dv);
        const Mseg& m = pat.hasGen ? pat.msegGen[c] : pat.mseg[c];
        for (int j = 0; j < CC_PER_STEP; ++j) {
            const int v = std::clamp((int)std::lround(m.value((pos + (double)j / CC_PER_STEP) / span)), 0, 127);
            if (v != lastCCValue[c] || num != lastCCNum[c]) {
                pend.push_back({atAbs + ss * j / CC_PER_STEP, num, v, nextId++, true});
                lastCCValue[c] = v; lastCCNum[c] = num;
            }
        }
    }
    if (!e.play) return;
    int note = std::clamp((e.base < 0 ? root : e.base) + e.rel, 0, 127);
    double p = pat.P.velpct / 100.0;
    int vel = std::clamp((int)std::lround(inVel * (1 - p) + e.svel * p), 1, 127);
    double on = atAbs + e.swing * ss, len = std::max(sr * 0.001, e.gate * ss);
    if (e.legato) {   // Legato: every note lasts until just after the next step starts (overlap = glide)
        double nextSwing = ((t + 1) % 2 == 1) ? (2 * pat.P.swing / 100 - 1) * ss : 0;
        len = std::max(len, ss + nextSwing - e.swing * ss + sr * 0.002);
    }
    if (pat.P.playmode == 0) {                       // Poly: overlapping notes allowed
        // A long gate that reaches into a step with the same pitch ties the notes (like a 303 slide
        // to the same note): the note keeps sounding instead of being cut and played again.
        bool tie = false;
        if (offId[note])
            for (const auto& p : pend)
                if (p.id == offId[note] && p.at > on + sr * 0.001) { tie = true; break; }   // a real overlap, not just touching
        // Notes that only touch must not overlap: a release due within 1 ms after this note starts
        // (timing rounding) is moved to the same moment, and releases go before starts.
        for (auto& p : pend)
            if (!p.cc && p.vel == 0 && p.note != note && p.at > on && p.at <= on + sr * 0.001) p.at = on;
        if (! tie) schedule(on, note, vel);
        scheduleOff(on + len, note);
        return;
    }
    // Mono / Legato: one sounding note
    int M = monoNote;
    if (M < 0) { schedule(on, note, vel); }
    else if (e.legato && M != note) { schedule(on, note, vel); scheduleOff(on + sr * 0.001, M); }   // overlap = slide
    else if (e.legato && M == note) { /* tie: keep the note, just extend it */ }
    else { scheduleOff(on, M); schedule(on, note, vel); }
    scheduleOff(on + len, note);
    monoNote = note;
}

void Scheduler::startRun(double atAbs, const HostInfo& h) {
    running = true;
    ctx = Ctx();
    lastCCValue.fill(-1);
    if (h.playing && h.ppqValid) {
        double spp = sr * 60.0 / (h.bpm > 0 ? h.bpm : 120);
        double ppqAt = h.ppq + (atAbs - absStart) / spp, stepPpq = RATE_TICKS[pat.P.rate] / 480.0;
        if (h.looping && h.loopEnd > h.loopStart && ppqAt >= h.loopEnd) ppqAt = h.loopStart + (ppqAt - h.loopEnd);
        long long t0 = std::llround(ppqAt / stepPpq);    // follow Live's song position
        playStep(std::max(0LL, t0), atAbs, h);
    } else {
        playStep(0, atAbs, h);
        freeT = 1; nextFreeAbs = atAbs + stepSamples(h);
    }
}

void Scheduler::stopRun(double atAbs) {
    running = false;
    // drop notes that haven't started yet, end everything else now
    pend.erase(std::remove_if(pend.begin(), pend.end(), [atAbs](const Pend& p) { return p.vel > 0 && p.at >= atAbs; }), pend.end());
    for (auto& p : pend) if (p.vel == 0 && p.at > atAbs) p.at = atAbs;
    monoNote = -1;
    shownPos.fill(-1);
}

void Scheduler::flushUntil(double endAbs, std::vector<MidiOut>& out) {
    std::stable_sort(pend.begin(), pend.end(), [](const Pend& a, const Pend& b) {
        if (a.at != b.at) return a.at < b.at;
        if ((a.vel == 0) != (b.vel == 0)) return a.vel == 0;   // offs before ons at the same time
        return a.id < b.id;
    });
    size_t i = 0;
    for (; i < pend.size() && pend[i].at < endAbs; ++i) {
        const auto& p = pend[i];
        int s = std::max(0, (int)std::floor(p.at - (double)absStart));
        if (p.cc) { out.push_back({s, p.note, p.vel, true}); continue; }
        if (p.vel > 0) sounding[p.note]++;
        else {
            if (sounding[p.note] > 0) sounding[p.note]--;
            if (offId[p.note] == p.id) offId[p.note] = 0;
            if (monoNote == p.note && sounding[p.note] == 0 && !offId[p.note]) monoNote = -1;
        }
        out.push_back({s, p.note, p.vel});
    }
    pend.erase(pend.begin(), pend.begin() + (long)i);
}

void Scheduler::process(int numSamples, const HostInfo& host, const std::vector<MidiIn>& in, std::vector<MidiOut>& out) {
    const double absEnd = (double)absStart + numSamples;
    const bool synced = host.playing && host.ppqValid;
    const double bpm = host.bpm > 0 ? host.bpm : 120;
    const double spp = sr * 60.0 / bpm, stepPpq = RATE_TICKS[pat.P.rate] / 480.0;

    if (running && wasPlaying && !host.playing) {          // transport stopped: keep going on the free clock
        freeT = lastPlayedT + 1; nextFreeAbs = (double)absStart;
    }
    wasPlaying = host.playing;

    // synced boundaries: first step boundary at or after the block start. If the host
    // loop wraps inside this block, boundaries continue from the loop start.
    double ppqOrigin = host.ppq, sampleOrigin = 0;
    const bool loops = synced && host.looping && host.loopEnd > host.loopStart;
    long long k = synced ? (long long)std::ceil(host.ppq / stepPpq - 1e-9) : 0;
    size_t ii = 0;
    while (true) {
        double nb = 1e300;
        if (synced && loops && k * stepPpq >= host.loopEnd - 1e-9 && ppqOrigin < host.loopEnd) {
            sampleOrigin += (host.loopEnd - ppqOrigin) * spp;   // where the wrap happens in this block
            ppqOrigin = host.loopStart;
            k = (long long)std::ceil(host.loopStart / stepPpq - 1e-9);
            lastPlayedT = -1;
        }
        if (running) nb = synced ? sampleOrigin + (k * stepPpq - ppqOrigin) * spp : nextFreeAbs - (double)absStart;
        double ni = ii < in.size() ? (double)in[ii].sample : 1e300;
        if (nb >= numSamples && ni >= numSamples) break;
        if (ni <= nb) {                                     // key events first (a key on the beat starts the run)
            const auto& m = in[ii++];
            double at = (double)absStart + m.sample;
            auto it = std::find(held.begin(), held.end(), m.note);
            if (it != held.end()) held.erase(it);
            if (m.vel > 0) {
                held.push_back(m.note); root = m.note; inVel = m.vel;
                if (!running) {
                    startRun(at, host);
                    if (synced) k = std::max(k, lastPlayedT + 1);
                }
            } else if (held.empty() && running) stopRun(at);
        } else {
            double at = (double)absStart + std::max(0.0, nb);
            if (synced) { if (k != lastPlayedT) playStep(k, at, host); ++k; }
            else { playStep(freeT++, at, host); nextFreeAbs += stepSamples(host); }
        }
    }
    flushUntil(absEnd, out);
    absStart += numSamples;
}

} // namespace seqpig
