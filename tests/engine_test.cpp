// Engine tests: timing, sync, note handling, state, and step-for-step parity with the JS device.
#include "../Source/SeqEngine.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
using namespace seqpig;

static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { std::printf("FAIL: %s\n", msg); ++fails; } else std::printf("ok   %s\n", msg); } while (0)

struct Run {
    Pattern pat; Scheduler sch{pat}; std::vector<MidiOut> out; long long abs = 0; int bs = 256; double sr = 44100;
    Run() { pat.rng.seed(1); sch.prepare(sr); }
    // run nSamples with optional key events at absolute samples; host from lambda
    template <class HostFn>
    void go(long long nSamples, std::vector<std::pair<long long, std::pair<int,int>>> keys, HostFn hostAt) {
        long long end = abs + nSamples; size_t ki = 0;
        while (abs < end) {
            int n = (int)std::min<long long>(bs, end - abs);
            std::vector<MidiIn> in;
            while (ki < keys.size() && keys[ki].first < abs + n) { in.push_back({(int)(keys[ki].first - abs), keys[ki].second.first, keys[ki].second.second}); ++ki; }
            std::vector<MidiOut> o; HostInfo h = hostAt(abs);
            sch.process(n, h, in, o);
            for (auto& m : o) out.push_back({(int)(abs + m.sample), m.note, m.vel, m.cc});
            abs += n;
        }
    }
};
static HostInfo stopped(long long) { HostInfo h; h.playing = false; h.bpm = 120; return h; }
static std::vector<MidiOut> ons(const std::vector<MidiOut>& v) { std::vector<MidiOut> r; for (auto& m : v) if (m.vel) r.push_back(m); return r; }
static bool balanced(const std::vector<MidiOut>& v) {
    std::map<int,int> c; for (auto& m : v) { c[m.note] += m.vel ? 1 : -1; if (c[m.note] > 1 || c[m.note] < 0) return false; }
    for (auto& kv : c) { if (kv.second != 0) return false; }
    return true;
}
static void plain(Pattern& p) { // deterministic pattern: no randomness
    p.amt.fill(0); p.clearPattern(); for (int i = 0; i < NSTEPS; ++i) p.setStep(L_PITCH, i, i % 13);
}

int main() {
    const double STEP = 44100 * 0.125; // 1/16 at 120 bpm

    { // 1. free running when Live is stopped: starts on the key, one step per 1/16
        Run r; plain(r.pat); r.pat.P.playmode = 0; r.pat.P.scale = 0;
        r.go((long long)(STEP * 4.5) + 2000, {{1000, {60, 100}}, {1000 + (long long)(STEP * 4.5), {60, 0}}}, stopped);
        auto o = ons(r.out);
        CHECK(o.size() == 5, "free clock: 5 notes in 4.5 steps");
        CHECK(o.size() >= 2 && o[0].sample == 1000 && std::abs(o[1].sample - (1000 + STEP)) <= 1, "free clock: first note on the key, next exactly one 1/16 later");
        CHECK(o.size() >= 3 && o[0].note == 60 && o[1].note == 61 && o[2].note == 62, "Seq mode: Pitch lane transposes the pressed key (Chromatic)");
        CHECK(balanced(r.out), "free clock: every note-on has a note-off, nothing stuck after release");
    }
    { // 2. synced to the song position: key at bar 1 step 5 starts on step 5
        Run r; plain(r.pat); r.pat.P.playmode = 0; r.pat.P.scale = 0;
        auto host = [&](long long a) { HostInfo h; h.playing = true; h.bpm = 120; h.ppqValid = true; h.ppq = a / (44100 * 0.5); return h; };
        long long at = (long long)(44100 * 0.5 * 1.0);      // ppq 1.0 = bar 1, step 5
        r.go(at + (long long)(STEP * 3) + 10, {{at, {60, 100}}}, host);
        auto o = ons(r.out);
        CHECK(o.size() == 4 && o[0].note == 64 && o[1].note == 65 && o[3].note == 67, "synced: key at bar 1 step 5 plays steps 5,6,7,8");
        CHECK(o.size() == 4 && std::abs(o[1].sample - (at + STEP)) <= 1 && std::abs(o[2].sample - (at + 2 * STEP)) <= 1, "synced: following steps land on Live's 1/16 grid");
    }
    { // 3. loop jump: song position goes back to 0 -> pattern follows
        Run r; plain(r.pat); r.pat.P.playmode = 0; r.pat.P.scale = 0;
        long long loopLen = (long long)(STEP * 4);           // 4-step loop
        auto host = [&](long long a) { HostInfo h; h.playing = true; h.bpm = 120; h.ppqValid = true; h.ppq = (double)(a % loopLen) / (44100 * 0.5);
            h.looping = true; h.loopStart = 0; h.loopEnd = 1.0; return h; };
        r.bs = 300;   // odd block size: the loop wraps in the middle of blocks
        r.go(loopLen * 3, {{0, {60, 100}}}, host);
        auto o = ons(r.out); std::string seq; for (auto& m : o) seq += std::to_string(m.note - 60) + " ";
        CHECK(seq == "0 1 2 3 0 1 2 3 0 1 2 3 ", ("loop: pattern restarts with the loop: " + seq).c_str());
    }
    { // 4. Mono / Legato note handling
        Run r; plain(r.pat); r.pat.P.scale = 0; r.pat.P.playmode = 2; r.pat.base[L_GATE].fill(50);
        r.go((long long)(STEP * 2.5), {{0, {60, 100}}}, stopped);
        // legato: next note-on comes before the previous note-off
        int on61 = -1, off60 = -1; for (auto& m : r.out) { if (m.vel && m.note == 61 && on61 < 0) on61 = m.sample; if (!m.vel && m.note == 60 && off60 < 0) off60 = m.sample; }
        CHECK(on61 >= 0 && off60 > on61, "Legato: next note starts before the previous one ends (glide)");
        Run m; plain(m.pat); m.pat.P.scale = 0; m.pat.P.playmode = 1; m.pat.base[L_GATE].fill(200);
        m.go((long long)(STEP * 3.5), {{0, {60, 100}}, {(long long)(STEP * 3.5) - 1, {60, 0}}}, stopped);
        int maxPoly = 0, cur = 0; for (auto& x : m.out) { cur += x.vel ? 1 : -1; maxPoly = std::max(maxPoly, cur); }
        CHECK(maxPoly == 1 && balanced(m.out), "Mono: long gates never overlap, one note at a time");
        Run p; plain(p.pat); p.pat.P.scale = 0; p.pat.P.playmode = 0; p.pat.base[L_GATE].fill(200);
        p.go((long long)(STEP * 4), {{0, {60, 100}}, {(long long)(STEP * 4) - 1, {60, 0}}}, stopped);
        int mp = 0; cur = 0; for (auto& x : p.out) { cur += x.vel ? 1 : -1; mp = std::max(mp, cur); }
        CHECK(mp >= 2 && balanced(p.out), "Poly: long gates overlap, all notes released at the end");
    }
    { // 5. same pitch repeated with long gates: never doubled, never stuck
        Run r; r.pat.amt.fill(0); r.pat.clearPattern(); r.pat.P.playmode = 0; r.pat.base[L_GATE].fill(200);
        r.go((long long)(STEP * 6), {{0, {60, 100}}, {(long long)(STEP * 6) - 1, {60, 0}}}, stopped);
        CHECK(balanced(r.out), "repeated pitch with 200% gate: no doubled or stuck notes");
    }
    { // 6. swing, velocity blend, probability 0 steps
        Run r; plain(r.pat); r.pat.P.scale = 0; r.pat.P.playmode = 0; r.pat.P.swing = 75; r.pat.P.velpct = 50;
        r.pat.setStep(L_VEL, 0, 20); r.pat.setStep(L_VEL, 1, 20); r.pat.setStep(L_PROB, 2, 0);
        r.go((long long)(STEP * 3.9), {{0, {60, 100}}}, stopped);
        auto o = ons(r.out);
        CHECK(o.size() == 3 && std::abs(o[1].sample - 1.5 * STEP) <= 1, "Swing 75%: second step delayed by half a step");
        CHECK(o.size() >= 1 && o[0].vel == 60, "Vel blend 50%: (100 + 20) / 2 = 60");
        CHECK(o.size() == 3 && o[2].note == 63, "Prob 0% step is skipped");
    }
    { // 6b. several CC tracks, shapes
        Run run; plain(run.pat); run.pat.ccTracks = 2; run.pat.P.ccnum = {{74, 71, -1, -1}};
        run.pat.base[L_ON].fill(0); run.pat.gen = run.pat.base;
        run.go((long long)(STEP * 16), {{0, {60, 100}}}, stopped);
        int c74 = 0, c71 = 0, other = 0; for (auto& x : run.out) { if (x.cc && x.note == 74) ++c74; else if (x.cc && x.note == 71) ++c71; else ++other; }
        CHECK(c74 > 50 && c71 > 50 && other == 0, "2 CC tracks: both curves are sent, each on its own controller");
        Run three; plain(three.pat); three.pat.ccTracks = 1; three.pat.P.ccnum = {{74, 71, 20, 21}};
        three.go((long long)(STEP * 8), {{0, {60, 100}}}, stopped);
        bool onlyFirst = true; for (auto& x : three.out) if (x.cc && x.note != 74) onlyFirst = false;
        CHECK(onlyFirst, "CC tracks that aren't shown send nothing");
        Pattern sh; bool shapesOk = true;
        for (int k = 0; k < (int)SHAPE_NAMES.size(); ++k) {
            sh.setShape(0, k); const auto& m = sh.mseg[0];
            shapesOk &= m.n >= 2 && m.p[0].x == 0 && m.p[m.n - 1].x == 1;
            for (int i = 1; i < m.n; ++i) shapesOk &= m.p[i].x >= m.p[i - 1].x;
        }
        CHECK(shapesOk, "every ready-made shape starts at 0, ends at 1, points in order");
        sh.setShape(0, 1); CHECK(sh.mseg[0].value(0.25) < 33 && sh.mseg[0].value(0.75) > 94, "shape: ramp up");
        Mseg inv = sh.mseg[0]; inv.invert(); CHECK(std::abs(inv.value(0.25) - (127 - sh.mseg[0].value(0.25))) < 0.01, "invert");
        { Mseg bent = rhythmShape(8), up = bent; up.invert(); bool ok = true;   // a curve with bends: every value turns upside down
          for (int i = 0; i <= 100; ++i) ok &= std::abs(up.value(i / 100.0) - (127 - bent.value(i / 100.0))) < 0.01;
          Mseg s2 = lfoShape(0, 1, [] { return 0.5; }), s2i = s2; s2i.invert();
          for (int i = 0; i <= 100; ++i) ok &= std::abs(s2i.value(i / 100.0) - (127 - s2.value(i / 100.0))) < 0.01;
          CHECK(ok, "invert turns bent curves (pump, sine) exactly upside down"); }
        sh.setShape(0, 6); Mseg rev = sh.mseg[0]; rev.reverse(); CHECK(std::abs(rev.value(0.2) - sh.mseg[0].value(0.8)) < 0.5, "reverse keeps the bends");
        sh.setShape(0, 1); const Mseg ramp = sh.mseg[0]; sh.setShape(0, 3); CHECK(!(sh.mseg[0] == ramp), "shape changes the curve"); sh.undo(); CHECK(sh.mseg[0] == ramp && sh.msegGen[0] == ramp, "Undo after a shape brings the previous curve back");
        {   // LFO and rhythm shapes: valid curves that fit, and they sound where they should
            bool valid = true; int most = 0;
            auto ok = [&](const Mseg& m) {
                bool v = m.n >= 2 && m.n <= MSEG_MAX && m.p[0].x == 0 && m.p[m.n - 1].x == 1;
                for (int i = 1; i < m.n; ++i) v &= m.p[i].x >= m.p[i - 1].x;
                most = std::max(most, m.n); return v;
            };
            std::mt19937 rg(3); auto rnd = [&rg] { return std::uniform_real_distribution<double>(0, 1)(rg); };
            for (int k = 0; k < (int)LFO_NAMES.size(); ++k) for (int r = 0; r < LFO_RATES; ++r) valid &= ok(lfoShape(k, r, rnd));
            for (int k = 0; k < (int)RHYTHM_NAMES.size(); ++k) valid &= ok(rhythmShape(k));
            CHECK(valid, "every LFO (4 rates) and rhythm shape is a valid curve within 64 points");
            std::printf("     (most points in one shape: %d)\n", most);
            const Mseg sine = lfoShape(0, 0, rnd), saw2 = lfoShape(2, 1, rnd), sq4 = lfoShape(4, 2, rnd), sh = lfoShape(5, 3, rnd);
            CHECK(sine.value(0.25) > 125 && sine.value(0.75) < 2 && std::abs(sine.value(0.5) - 64) < 2 && sine.value(0.125) > 95 && sine.value(0.125) < 115,
                  "LFO sine x1: peak at 1/4, trough at 3/4, smooth in between");
            CHECK(saw2.value(0.49) > 120 && saw2.value(0.51) < 8 && std::abs(saw2.value(0.25) - 63.5) < 2, "LFO saw up x2: two ramps");
            CHECK(sq4.value(0.06) == 127 && sq4.value(0.19) == 0 && sq4.value(0.31) == 127, "LFO square x4");
            int levels = 0; for (int i = 0; i < 32; ++i) levels += sh.value((i + 0.5) / 32) != sh.value((i + 1.5) / 32);
            CHECK(sh.n == 2 + 2 * levels && levels > 20, "LFO S&H: 32 held random steps");
            auto slot = [](const Mseg& m, double s) { return m.value(s / 16); };
            const Mseg g16 = rhythmShape(2), off = rhythmShape(3), trance = rhythmShape(7), pump = rhythmShape(8), pluck = rhythmShape(10);
            bool gateOk = true; for (int i = 0; i < 16; ++i) gateOk &= slot(g16, i + 0.25) == 127 && slot(g16, i + 0.75) == 0;
            CHECK(gateOk, "Gate 1/16: on for the first half of every step");
            CHECK(slot(off, 0.5) == 0 && slot(off, 2.5) == 127 && slot(off, 4.5) == 0 && slot(off, 14.5) == 127, "Off-beat: on the 'and' of each beat");
            CHECK(slot(trance, 1.5) == 0 && slot(trance, 2.3) == 127 && slot(trance, 2.9) == 0, "Trance gate pattern");
            CHECK(slot(pump, 0.1) < 30 && slot(pump, 3.9) > 120 && slot(pump, 4.1) < 30, "Sidechain pump: ducks on each beat, back up before the next");
            CHECK(slot(pluck, 0.05) > 115 && slot(pluck, 3.95) < 8 && slot(pluck, 4.05) > 115, "Pluck: jumps on the beat, decays away");
            Pattern u; const Mseg before = u.mseg[1]; u.setLfo(1, 0, 2); CHECK(u.mseg[1].n == 17, "setLfo sine x4"); u.undo();
            CHECK(u.mseg[1] == before, "Undo after an LFO shape");
            Pattern sv; sv.setRhythm(0, 2); Pattern back; back.setState(sv.getState()); CHECK(back.mseg[0] == sv.mseg[0] && back.mseg[0].n == 64, "a 64-point curve saves and loads");
        }
        Pattern cl; cl.ccTracks = 3; cl.clearPattern(); CHECK(cl.ccTracks == 3, "Clear keeps the CC tracks you added");
    }
    { // 6c. step presets and transpose (right-click menus)
        bool inRange = true; int count = 0;
        for (int l : {L_ON, L_PITCH, L_OCT, L_VEL, L_PROB, L_GATE}) {
            CHECK(!stepPresets(l).empty(), (std::string("presets for ") + LANES[l].name).c_str());
            for (auto& sp : stepPresets(l)) { ++count; for (int v : sp.v) inRange &= v >= LANES[l].min && v <= LANES[l].max; }
        }
        CHECK(inRange && !stepPresets(L_ON).empty() && stepPresets(L_CC).empty(), "every step preset is within its track's range (ON has rhythms, CC none)");
        std::printf("     (%d step presets)\n", count);
        Pattern p; p.hasGen = true;
        const auto before = p.base;
        int tamb = -1; for (size_t k = 0; k < stepPresets(L_VEL).size(); ++k) if (std::string(stepPresets(L_VEL)[k].name) == "Tambourine 16ths") tamb = (int)k;
        p.applyStepPreset(L_VEL, tamb);
        CHECK(p.eff(L_VEL, 4) == 127 && p.eff(L_VEL, 20) == 127 && p.eff(L_VEL, 1) < p.eff(L_VEL, 2) && p.eff(L_VEL, 2) < p.eff(L_VEL, 0), "Tambourine: backbeat loudest, 8ths, then soft 16ths; repeats on 17-32");
        p.undo(); CHECK(p.base == before, "Undo after a step preset");
        Pattern t; for (int i = 0; i < NSTEPS; ++i) { t.setStep(L_PITCH, i, i % 12); t.setStep(L_OCT, i, 0); }
        t.transposePitch(7);
        bool ok = true; for (int i = 0; i < NSTEPS; ++i) ok &= t.base[L_PITCH][i] + 12 * t.base[L_OCT][i] == i % 12 + 7 && t.base[L_PITCH][i] <= 11;
        CHECK(ok && t.base[L_PITCH][5] == 0 && t.base[L_OCT][5] == 1, "transpose +7: G -> D an octave up (carries into OCT)");
        t.transposePitch(-12); ok = true; for (int i = 0; i < NSTEPS; ++i) ok &= t.base[L_PITCH][i] + 12 * t.base[L_OCT][i] == i % 12 - 5;
        CHECK(ok, "transpose -12: every note an octave lower");
        t.undo(); t.undo(); ok = true; for (int i = 0; i < NSTEPS; ++i) ok &= t.base[L_PITCH][i] == i % 12 && t.base[L_OCT][i] == 0;
        CHECK(ok, "Undo after transposing");
    }
    { // 6f. copy 1-16 to 17-32, remove the steps past the length
        Pattern p; p.hasGen = true;
        for (int i = 0; i < NSTEPS; ++i) { p.setStep(L_PITCH, i, i % 12); p.setStep(L_VEL, i, 1 + i); p.setStep(L_ON, i, 1); }
        p.copyFirstHalf();
        bool ok = true; for (int i = 0; i < 16; ++i) ok &= p.eff(L_PITCH, 16 + i) == i % 12 && p.eff(L_VEL, 16 + i) == 1 + i;
        CHECK(ok && p.eff(L_VEL, 3) == 4, "copy steps 1-16 onto 17-32");
        p.undo(); CHECK(p.eff(L_VEL, 20) == 21, "Undo after copying");
        p.P.len = 32; p.llen[L_VEL] = 10; p.llen[L_ON] = 12; p.llen[L_PITCH] = 32;
        p.clearPastLength();
        CHECK(p.eff(L_VEL, 9) == 10 && p.eff(L_VEL, 10) == LANES[L_VEL].def && p.eff(L_VEL, 31) == LANES[L_VEL].def, "VEL past its length back to default");
        CHECK(p.eff(L_ON, 11) == 1 && p.eff(L_ON, 12) == 0 && p.eff(L_PITCH, 31) == 31 % 12, "ON past its length switched off; a full-length track untouched");
        p.undo(); CHECK(p.eff(L_ON, 20) == 1 && p.eff(L_VEL, 20) == 21, "Undo after removing");
        Pattern m; m.P.len = 16; for (int i = 0; i < NSTEPS; ++i) m.setStep(L_ON, i, 1);
        m.clearPastLength(); CHECK(m.eff(L_ON, 15) == 1 && m.eff(L_ON, 16) == 0, "Len 16: everything from step 17 is removed");
    }
    { // 6g. single-step locks
        Pattern p; for (auto& a : p.amt) a = 100;
        p.setStep(L_PITCH, 4, 7); p.setStep(L_VEL, 4, 33);
        p.cellLock[L_PITCH][4] = 1;
        bool pitchKept = true; int velChanged = 0;
        for (int r = 0; r < 30; ++r) { p.regenAll(); pitchKept &= p.eff(L_PITCH, 4) == 7; velChanged += p.eff(L_VEL, 4) != 33; }
        CHECK(pitchKept && velChanged > 10, "a locked PITCH step keeps its value through Regen; the same step's VEL still changes");
        Pattern back; back.setState(p.getState());
        CHECK(back.cellLock[L_PITCH][4] == 1 && back.cellLock[L_VEL][4] == 0, "single-step locks are saved and loaded");
        auto old = p.getState(); old.resize(old.size() - 6 * NSTEPS);   // a state saved before single-step locks
        Pattern o; CHECK(o.setState(old) && o.cellLock[L_PITCH][4] == 0 && o.eff(L_PITCH, 4) == 7, "states without single-step locks still load");
    }
    { // 6e. Auto Gen: regenerates while playing, as much as CHANCE allows
        auto count = [STEP](int autoregen, int amt) {
            Run r; plain(r.pat); r.pat.P.autoregen = autoregen; r.pat.P.rate = 4;   // 1/16
            for (int l = 0; l < 6; ++l) r.pat.amt[l] = amt;
            const auto before = r.pat.base;
            r.go((long long)(STEP * 16 * 3 + 500), {{0, {60, 100}}}, stopped);       // 3 bars, key held
            int d = 0; for (int l = 0; l < 6; ++l) for (int i = 0; i < 16; ++i) d += r.pat.eff(l, i) != before[l][i];
            return std::make_pair(d, r.pat.hasGen);
        };
        const auto on = count(5, 50), zero = count(5, 0), off = count(0, 50);
        std::printf("     (changed values: Auto Gen 1 bar + CHANCE 50: %d, CHANCE 0: %d, Auto Gen off: %d)\n", on.first, zero.first, off.first);
        CHECK(on.first > 10 && on.second, "Auto Gen every bar changes the pattern while playing");
        CHECK(zero.first == 0, "Auto Gen with CHANCE 0 on every track changes nothing");
        CHECK(off.first == 0, "Auto Gen off: nothing changes by itself");
    }
    { // 6d. step actions (right-click a step number)
        Pattern p; for (int i = 0; i < NSTEPS; ++i) { p.setStep(L_PITCH, i, i % 12); p.setStep(L_VEL, i, 10 + i); }
        const auto s5 = p.getStepValues(5);
        CHECK(s5[L_PITCH] == 5 && s5[L_VEL] == 15, "getStepValues");
        p.setStepValues(9, s5); CHECK(p.eff(L_PITCH, 9) == 5 && p.eff(L_VEL, 9) == 15, "paste a step");
        p.undo(); CHECK(p.eff(L_PITCH, 9) == 9, "Undo after paste");
        p.insertStep(3);
        CHECK(p.eff(L_PITCH, 3) == 0 && p.eff(L_VEL, 3) == LANES[L_VEL].def && p.eff(L_PITCH, 4) == 3 && p.eff(L_VEL, 31) == 10 + 30, "insert: later steps move right");
        p.undo(); p.deleteStep(3);
        CHECK(p.eff(L_PITCH, 3) == 4 && p.eff(L_VEL, 30) == 10 + 31 && p.eff(L_VEL, 31) == LANES[L_VEL].def, "delete: later steps move left");
        p.undo(); p.clearStep(7); CHECK(p.eff(L_PITCH, 7) == 0 && p.eff(L_VEL, 7) == LANES[L_VEL].def && p.eff(L_PITCH, 8) == 8, "clear a step");
        p.undo(); CHECK(p.eff(L_PITCH, 7) == 7, "Undo after clear");
    }
    { // 7. state round trip
        Pattern a; a.rng.seed(5); a.regen(); a.amt[2] = 77; a.llen[5] = 12; a.lock[3] = 1; a.P.autoregen = 4;
        auto s = a.getState(); Pattern b; bool ok = b.setState(s);
        CHECK(ok && b.getState() == s, "state: save/load gives the identical pattern (v4 format, 7 tracks)");
    }
    { // 8. undo / redo
        Pattern p; p.rng.seed(9); auto A = p.getState(); p.regen(); auto B = p.getState(); p.regen();
        p.undo(); bool b1 = p.getState() == B; p.undo(); bool a1 = p.getState() == A; p.redo(); bool b2 = p.getState() == B;
        CHECK(b1 && a1 && b2, "undo/redo steps through Regen history");
    }
    { // 6. CC curve (MSEG)
        Mseg m; m.setDefault();
        CHECK(m.value(0) == 0 && std::abs(m.value(0.5) - 127) < 0.01 && m.value(1) == 0 && std::abs(m.value(0.25) - 63.5) < 0.01,
              "curve: default triangle 0 -> 127 -> 0, straight segments");
        Mseg bend = m; bend.p[0].c = 0.5f;
        CHECK(bend.value(0.25) < m.value(0.25), "curve: a positive bend starts slow");
        Mseg r = m; r.rotate(0.25);
        CHECK(std::abs(r.value(0.25) - m.value(0.0)) < 0.5 && std::abs(r.value(0.75) - m.value(0.5)) < 0.5 && std::abs(r.value(0.0) - m.value(0.75)) < 0.5,
              "curve: rotate shifts the shape and wraps around");
        Mseg ins = m; int k = ins.insert(0.25f, 100); CHECK(k == 1 && ins.n == 4 && std::abs(ins.value(0.25) - 100) < 0.01, "curve: insert a point");
        ins.remove(k); CHECK(ins == m, "curve: remove the point again");

        Run run; plain(run.pat); run.pat.P.ccnum[0] = 74; run.pat.base[L_ON].fill(0); run.pat.gen = run.pat.base;   // no notes
        run.pat.mseg[0].n = 2; run.pat.mseg[0].p[0] = {0, 0, 0}; run.pat.mseg[0].p[1] = {1, 127, 0}; run.pat.msegGen[0] = run.pat.mseg[0];   // a ramp
        run.go((long long)(STEP * 16), {{0, {60, 100}}}, stopped);
        std::vector<int> vals; bool onlyCC = true, num = true, rising = true;
        for (auto& x : run.out) { if (!x.cc) onlyCC = false; else { if (x.note != 74) num = false; if (!vals.empty() && x.vel <= vals.back()) rising = false; vals.push_back(x.vel); } }
        CHECK(onlyCC && num, "CC curve: CC 74 is sent even when every note is off");
        CHECK(vals.size() >= 100 && rising && vals.front() == 0 && vals.back() >= 120, ("CC curve: a smooth rising ramp, " + std::to_string(vals.size()) + " values").c_str());
        Run off; plain(off.pat); off.pat.P.ccnum[0] = -1; off.go((long long)(STEP * 8), {{0, {60, 100}}}, stopped);
        bool anyCC = false; for (auto& x : off.out) if (x.cc) anyCC = true;
        CHECK(!anyCC, "CC curve: nothing is sent while the CC number is Off");
        Pattern sp; sp.mseg[0].insert(0.3f, 90); sp.mseg[0].p[0].c = -0.4f; sp.msegGen[0] = sp.mseg[0]; sp.ccTracks = 3; sp.mseg[2].insert(0.6f, 10); Pattern back; back.setState(sp.getState());
        CHECK(back.mseg[0] == sp.mseg[0] && back.mseg[2] == sp.mseg[2] && back.ccTracks == 3, "CC curve: saved and loaded with the pattern");
        Pattern u; u.amt[L_CC] = 100; const Mseg before = u.mseg[0]; u.regenLaneWithHistory(L_CC); u.undo();
        CHECK(u.mseg[0] == before && u.msegGen[0] == before, "CC curve: Undo after Regen brings the curve back");
    }
    { // 7. state round trip
        Pattern a; a.rng.seed(5); a.regen(); a.amt[2] = 77; a.llen[5] = 12; a.lock[3] = 1; a.P.autoregen = 4;
        auto s = a.getState(); Pattern b; bool ok = b.setState(s);
        CHECK(ok && b.getState() == s, "state: save/load gives the identical pattern (v4 format, 7 tracks)");
    }
    { // 8. undo / redo
        Pattern p; p.rng.seed(9); auto A = p.getState(); p.regen(); auto B = p.getState(); p.regen();
        p.undo(); bool b1 = p.getState() == B; p.undo(); bool a1 = p.getState() == A; p.redo(); bool b2 = p.getState() == B;
        CHECK(b1 && a1 && b2, "undo/redo steps through Regen history");
    }
    { // 7. Poly: a 100% note followed by the same pitch is played again (not tied); touching notes never overlap
        Run r; plain(r.pat); r.pat.P.playmode = 0; r.pat.base[L_ON].fill(1); r.pat.base[L_PITCH].fill(0); r.pat.base[L_GATE].fill(100);
        r.pat.gen = r.pat.base;
        r.go((long long)(STEP * 8), {{0, {60, 100}}}, stopped);
        int onsN = 0; for (auto& m : r.out) if (m.vel) ++onsN;
        CHECK(onsN >= 7, "Poly: same pitch with 100% gate is retriggered every step");
        Run t; plain(t.pat); t.pat.P.playmode = 0; t.pat.P.scale = 0; t.pat.P.snap = false; t.pat.base[L_ON].fill(1); t.pat.base[L_GATE].fill(100);
        for (int i = 0; i < NSTEPS; ++i) t.pat.base[L_PITCH][i] = i % 2 ? 7 : 0;
        t.pat.gen = t.pat.base;
        t.go((long long)(STEP * 8), {{0, {60, 100}}}, stopped);
        int cur = 0, mx = 0; for (auto& m : t.out) { cur += m.vel ? 1 : -1; mx = std::max(mx, cur); }
        CHECK(mx == 1, "Poly: notes that only touch (100% gate) never overlap, so no accidental slides");
    }
    { // 8. 32 steps: tracks longer than 16 steps play steps 17-32
        Run r; plain(r.pat); r.pat.P.len = 32; for (auto& v : r.pat.llen) v = 32;
        r.pat.base[L_ON].fill(0); r.pat.base[L_ON][20] = 1; r.pat.gen = r.pat.base;
        r.go((long long)(STEP * 32), {{0, {60, 100}}}, stopped);
        int n = 0; for (auto& m : r.out) if (m.vel) ++n;
        CHECK(n == 1, "32 steps: step 21 plays once per 32-step loop");
    }
    std::printf("\n%s (%d failure%s)\n", fails ? "SOME TESTS FAILED" : "ALL TESTS PASSED", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
