// SeqEngine.h - SEQ-P sequencer engine (no JUCE dependency, unit-testable).
//
// Two parts:
//   Pattern   : the 6 lanes x 16 steps, randomness (Regen), scales, arp patterns,
//               directions, polymetry, undo/redo, state (de)serialisation.
//   Scheduler : turns held keys + host transport into sample-accurate MIDI events.
//
// Behaviour matches the SEQ_PIG Max for Live device.
#pragma once
#include <array>
#include <functional>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace seqpig {

constexpr int NSTEPS = 32;   // max steps per track; new patterns use 16 (Len / LENGTH)
constexpr int NCC = 4;                    // CC curve tracks (1 to 4 are shown)
constexpr int NL = 6 + NCC;
enum Lane { L_ON = 0, L_PITCH, L_OCT, L_VEL, L_PROB, L_GATE, L_CC, L_CC2, L_CC3, L_CC4 };
inline bool isCC(int l) { return l >= L_CC && l < L_CC + NCC; }

struct LaneInfo { const char* name; int min, max, def, amt; float r, g, b; };
extern const std::array<LaneInfo, NL> LANES;
int defaultStep(int lane, int step);   // a step's default value (CC: triangle)

struct ScaleInfo { const char* name; std::array<double, 12> w; };
extern const std::vector<ScaleInfo> SCALES;

extern const std::vector<int> RATE_TICKS;       // 480 = quarter note
extern const std::vector<const char*> RATE_NAMES;
extern const std::vector<int> REGEN_TICKS;      // Auto Regen intervals, 0 = off
extern const std::vector<const char*> REGEN_NAMES;
extern const std::vector<const char*> ARP_NAMES;
extern const std::vector<const char*> DIR_NAMES;
extern const std::vector<const char*> PLAY_NAMES;

// Settings that come from plugin parameters
struct Params {
    int mode = 0;        // 0 Seq, 1 Arp
    int arppat = 1;
    int rate = 4;        // index into RATE_TICKS
    double swing = 50;   // 50..75
    int dir = 0;         // 0 fwd 1 bwd 2 bounce 3 random
    int playmode = 2;    // 0 poly 1 mono 2 legato
    int scale = 0;
    bool snap = true;
    int transpose = 0;
    double velpct = 100;
    int len = 16;        // master length (caps every lane)
    int resetsteps = 0;
    int autoregen = 0;   // index into REGEN_TICKS
    std::array<int, NCC> ccnum{{-1, -1, -1, -1}};   // each CC track's controller number, -1 = off
};

// Per-run playback context (positions for random directions, arp counter)
struct Ctx {
    long long t = 0;
    int arpIdx = 0, walk = 0, walkPrev = -1;
    std::array<long long, NL> lastK{};
    std::array<int, NL> ridx{};
    std::array<int, NL> pos{};
    Ctx() { lastK.fill(-1); ridx.fill(0); pos.fill(0); }
};

// One step's result, relative to the step length
struct StepEvent {
    bool play = false;
    int rel = 0;          // semitones added to the base note
    int base = -1;        // absolute arp note, or -1 = use the last played key
    int svel = 100;       // step velocity
    double gate = 0.5;    // note length in steps
    bool legato = false;
    double swing = 0;     // delay in steps
};

// CC track envelope (MSEG): points across one loop of the CC track. x 0..1, y 0..127,
// c = bend of the segment to the next point (-1..1, 0 = straight). The first point is at x 0, the last at x 1.
struct MsegPoint { float x = 0, y = 0, c = 0; };
constexpr int MSEG_MAX = 64;   // a 1/16 gate needs 64 (two points per edge)
constexpr int CC_PER_STEP = 8;          // CC curve resolution: values sent per step
// Ready-made step patterns for a track (16 steps, repeated on 17-32), shown when right-clicking its steps.
struct StepPreset { const char* name; std::array<int, 16> v; };
const std::vector<StepPreset>& stepPresets(int lane);   // empty for tracks without presets
extern const std::vector<const char*> SHAPE_NAMES;   // ready-made curves for the CC tracks
extern const std::vector<const char*> LFO_NAMES;     // Sine, Triangle, Saw up, Saw down, Square, S&H, Smooth random
extern const std::vector<const char*> RHYTHM_NAMES;  // gates, pumps, plucks... on 16 slots across the curve
constexpr int LFO_RATES = 4;                         // x1 x2 x4 x8 cycles (random ones: 4 8 16 32 steps)
bool lfoIsRandom(int kind);
int lfoRate(int kind, int rateIdx);                  // cycles, or steps for the random ones
struct Mseg;
Mseg lfoShape(int kind, int rateIdx, const std::function<double()>& rand01);   // rand01: 0..1
Mseg rhythmShape(int kind);
struct Mseg {
    std::array<MsegPoint, MSEG_MAX> p{};
    int n = 0;
    float value(double x) const;                 // 0..127 at position x (0..1)
    void setDefault();                           // triangle: 0 -> 127 at the middle -> 0
    int insert(float x, float y);                // returns the new point's index (or -1 if full)
    void remove(int i);                          // not the first or last point
    void rotate(double shift);                   // move the curve right by shift (fraction of the loop), wrapping
    bool operator==(const Mseg& o) const;
    void invert();                               // upside down
    void reverse();                              // back to front
};

class Pattern {
public:
    Pattern();
    Params P;
    std::array<std::array<int, NSTEPS>, NL> base{}, gen{};
    std::array<int, NL> amt{}, div{}, llen{};
    std::array<int, NSTEPS> lock{};
    std::array<std::array<int, NSTEPS>, 6> cellLock{};   // one step of one step track locked (Alt-click); saved at the end of the state
    bool hasGen = false;
    std::array<Mseg, NCC> mseg, msegGen;         // each CC track's curve as drawn, and as played (after Regen)
    int ccTracks = 1;                            // how many CC tracks are used (1..NCC)
    void setShape(int cc, int shape);            // a ready-made curve (see SHAPE_NAMES), with Undo
    void setCurve(int cc, const Mseg& m);        // any curve, with Undo
    void setLfo(int cc, int kind, int rateIdx) { setCurve(cc, lfoShape(kind, rateIdx, [this] { return rand01(); })); }
    void setRhythm(int cc, int kind) { setCurve(cc, rhythmShape(kind)); }
    void flipCurve(int cc, bool reverse);        // Invert (upside down) or Reverse (back to front), with Undo
    void applyStepPreset(int lane, int index);   // all 32 steps of the track, with Undo
    // One step of every step track (ON, PITCH, OCT, VEL, PROB, GATE): right-click a step number.
    using StepValues = std::array<int, 6>;
    StepValues getStepValues(int step) const;                  // what plays (the regenerated values if any)
    void setStepValues(int step, const StepValues& v);         // with Undo
    void insertStep(int step);                                 // later steps move right, the last falls off; with Undo
    void deleteStep(int step);                                 // later steps move left, the last becomes a default step; with Undo
    void clearStep(int step);                                  // back to the defaults; with Undo
    void copyFirstHalf();                                      // steps 1-16 copied onto 17-32 (step tracks); with Undo
    void clearPastLength();                                    // steps past each track's length: defaults, ON switched off; with Undo
    void transposePitch(int semitones);          // every step; past an octave it carries into OCT; with Undo
    bool addCCTrack();                           // shows one more CC track, starting from the defaults
    bool removeCCTrack(int cc);                  // the tracks below it move up

    // editing
    int eff(int l, int i) const { return hasGen ? gen[l][i] : base[l][i]; }
    void setStep(int l, int i, int v);
    void initLanes();
    void clearPattern();
    void rotateLane(int l, int d);
    void resetLane(int l);
    // randomness
    void regenLane(int l);
    void regenAll();
    void regen();               // with undo history
    void regenLaneWithHistory(int l);
    bool undo();
    bool redo();
    bool canUndo() const { return !hist.empty(); }
    bool canRedo() const { return !fut.empty(); }
    // playback
    int laneLen(int l) const;
    int laneIndex(Ctx& c, int l, long long tt);
    StepEvent computeEvent(Ctx& c, const std::vector<int>& held);
    int snapToScale(int p) const;
    int autoRegenEvery() const;
    // state (version 5: steps, settings, locks, then the CC curve)
    std::vector<double> getState() const;
    bool setState(const std::vector<double>& a);
    // random source (seedable for tests)
    std::mt19937 rng;
    double rand01() { return std::uniform_real_distribution<double>(0.0, 1.0)(rng); }
    int pickDegree();
    void pushHist();                       // remember the pattern for Undo
private:
    struct Snap { decltype(base) b, g; bool h; std::array<Mseg, NCC> m, mg; };
    std::vector<Snap> hist, fut;
    std::vector<int> arpNotes(const std::vector<int>& held);
};

// MIDI event out of the scheduler: vel 0 = note off
struct MidiOut { int sample; int note; int vel; bool cc = false; };   // cc: note = controller, vel = value
struct MidiIn { int sample; int note; int vel; };
struct HostInfo {
    bool playing = false; double bpm = 120; double ppq = 0; bool ppqValid = false;
    bool looping = false; double loopStart = 0, loopEnd = 0;   // host loop (ppq), wraps can happen mid-block
};

class Scheduler {
public:
    explicit Scheduler(Pattern& p) : pat(p) {}
    void prepare(double sampleRate) { sr = sampleRate; reset(); }
    void reset();
    // Process one audio block. Input notes must be sorted by sample.
    void process(int numSamples, const HostInfo& host, const std::vector<MidiIn>& in, std::vector<MidiOut>& out);
    // display
    bool isRunning() const { return running; }
    std::array<int, NL> playPos() const { return shownPos; }
    long long playedSteps = 0;
    bool patternChanged = false;           // set when Auto Regen changed the pattern
private:
    Pattern& pat;
    double sr = 44100;
    long long absStart = 0;                // absolute sample at block start
    bool running = false, wasPlaying = false;
    std::vector<int> held;                 // keys in press order
    int root = 60, inVel = 100;
    Ctx ctx;
    long long lastPlayedT = -1;
    long long freeT = 0; double nextFreeAbs = 0;
    std::array<int, NL> shownPos{};
    struct Pend { double at; int note; int vel; long long id; bool cc = false; };
    std::array<int, NCC> lastCCValue{{-1, -1, -1, -1}}, lastCCNum{{-1, -1, -1, -1}};  // only send a CC when it changes
    std::vector<Pend> pend;
    long long nextId = 1;
    std::array<int, 128> sounding{};       // how many note-ons are active per pitch
    std::array<long long, 128> offId{};    // pending note-off id per pitch (0 = none)
    int monoNote = -1;

    double stepSamples(const HostInfo& h) const;
    void playStep(long long t, double atAbs, const HostInfo& h);
    void schedule(double at, int note, int vel);
    void scheduleOff(double at, int note);
    void cancelOff(int note);
    void startRun(double atAbs, const HostInfo& h);
    void stopRun(double atAbs);
    void flushUntil(double endAbs, std::vector<MidiOut>& out);
};

} // namespace seqpig
