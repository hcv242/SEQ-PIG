#include "PluginEditor.h"
#include "MidiLoop.h"

using namespace seqpig;

// =================================================================== grid
static juce::Colour laneColour (int l, float alpha = 1.0f)
{
    return juce::Colour::fromFloatRGBA (LANES[(size_t) l].r, LANES[(size_t) l].g, LANES[(size_t) l].b, alpha);
}

// value text at the top-left of a step cell, with a faint shadow so it reads on bright bars
static void drawCellValue (juce::Graphics& g, const juce::String& t, float x, float y, float w, float alpha, float size = 10.5f)
{
    g.setFont (juce::FontOptions (size, juce::Font::bold));
    g.setColour (juce::Colours::black.withAlpha (0.55f * alpha));
    g.drawText (t, juce::Rectangle<float> (x + 1.0f, y + 1.0f, w, 13), juce::Justification::centredLeft);
    g.setColour (juce::Colours::white.withAlpha (0.95f * alpha));
    g.drawText (t, juce::Rectangle<float> (x, y, w, 13), juce::Justification::centredLeft);
}

// small padlock icon
static void drawPadlock (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c);
    const float w = r.getWidth(), h = r.getHeight();
    const float sw = w * 0.6f;
    g.drawRoundedRectangle (juce::Rectangle<float> (r.getCentreX() - sw / 2, r.getY(), sw, h * 0.75f), sw / 2, juce::jmax (1.0f, w * 0.14f));
    g.fillRoundedRectangle (juce::Rectangle<float> (r.getX(), r.getY() + h * 0.42f, w, h * 0.58f), w * 0.12f);
}

// dice icon: rounded square with five pips
static void drawDice (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c);
    g.drawRoundedRectangle (r.reduced (0.6f), r.getWidth() * 0.2f, 1.2f);
    const float p = r.getWidth() * 0.14f, a = r.getWidth() * 0.2f;   // pip size, pip offset from centre
    const auto ctr = r.getCentre();
    for (auto o : { juce::Point<float> (-a, -a), { a, -a }, { 0, 0 }, { -a, a }, { a, a } })
        g.fillEllipse (ctr.x + o.x - p / 2, ctr.y + o.y - p / 2, p, p);
}

// ------------------------------------------------------------------ hints (one per element under the mouse)
static juce::String laneAbout (int l)
{
    switch (l)
    {
        case L_ON:    return "On: which steps play a note. A step that is off stays silent whatever the other tracks say.";
        case L_PITCH: return "Pitch: the note of each step, 0-12 semitones above the key you hold (Seq mode). With Snap on it is moved to the nearest note of the Scale.";
        case L_GATE:  return "Gate: how long each note lasts, in % of a step (5-200%). Over 100% the note overlaps the next one, which makes a mono/legato synth glide.";
        case L_OCT:   return "Oct: moves each step's note up or down by whole octaves (-3 to +3).";
        case L_VEL:   return "Vel: the velocity of each step's note (1-127). Vel% on the right mixes it with the velocity you play.";
        case L_PROB:  return "Prob: the chance (0-100%) that each step plays. 100% = always, 50% = half of the time.";
        case L_CC: case L_CC2: case L_CC3: case L_CC4:
                      return "CC: a curve you draw (MSEG), sent as smooth MIDI CC (0-127) while it plays, whether notes play or not. Right-click the curve for shapes, LFOs and rhythms; + under the name adds another CC track (up to 4).";
        default:      return {};
    }
}

static juce::String chanceAbout (int l)
{
    switch (l)
    {
        case L_ON:    return "how many steps Regen switches on or off (about 70% of the changed steps end up on).";
        case L_PITCH: return "how many steps Regen gives a new note, picked from the Scale (notes with a bigger weight come up more often).";
        case L_OCT:   return "how many steps Regen moves to another octave (mostly 0, sometimes +1 or -1, rarely +2 or -2).";
        default:      return "how far Regen moves each step towards a random value (0 = never changes, 100 = fully random).";
    }
}

static juce::String stepValueText (int l, int v)
{
    static const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B","C (octave up)" };
    switch (l)
    {
        case L_ON:    return v > 0 ? "on" : "off";
        case L_PITCH: return juce::String (names[juce::jlimit (0, 12, v)]) + " (" + juce::String (v) + " semitones above the key)";
        case L_GATE:  return juce::String (v) + "% of a step";
        case L_OCT:   return (v > 0 ? "+" : "") + juce::String (v) + " octave" + (std::abs (v) == 1 ? "" : "s");
        case L_VEL:   return "velocity " + juce::String (v);
        case L_PROB:  return juce::String (v) + "% chance to play";
        case L_CC: case L_CC2: case L_CC3: case L_CC4: return "CC value " + juce::String (v);
        default:      return juce::String (v);
    }
}

// ------------------------------------------------------------------ CC curve (MSEG) drawing and editing
float GridComponent::curveX (double x, int n) const { return LW + (float) (x * n) * cellW(); }
float GridComponent::curveY (double v, float rowY, float rh) const { return rowY + rh - 2 - (float) (v / 127.0) * (rh - 5); }

void GridComponent::drawCurve (juce::Graphics& g, const Pattern& snap, int lane, float y, float rh, float cw, int n) const
{
    const int c = lane - L_CC;
    const Mseg& drawn = snap.mseg[(size_t) c];
    const Mseg& played = snap.hasGen ? snap.msegGen[(size_t) c] : snap.mseg[(size_t) c];
    const float xa = LW, xb = juce::jmin (LW + (float) COLS * cw, curveX (1.0, n));
    if (xb <= xa) return;
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (juce::Rectangle<float> (xa, y + 1, xb - xa, rh - 1).toNearestInt());
    juce::Path fill, line;
    bool first = true;
    for (float px = xa; px <= xb + 0.5f; px += 1.0f)
    {
        const double pos = (px - LW) / cw;
        const float py = curveY (played.value (pos / n), y, rh);
        if (first) { line.startNewSubPath (px, py); fill.startNewSubPath (px, y + rh - 2); fill.lineTo (px, py); first = false; }
        else { line.lineTo (px, py); fill.lineTo (px, py); }
    }
    fill.lineTo (xb, y + rh - 2); fill.closeSubPath();
    g.setColour (laneColour (lane, 0.28f)); g.fillPath (fill);
    g.setColour (laneColour (lane, 0.95f)); g.strokePath (line, juce::PathStrokeType (1.2f));
    if (! (played == drawn))   // after Regen: the drawn curve as a thin line
    {
        juce::Path d; first = true;
        for (float px = xa; px <= xb + 0.5f; px += 2.0f)
        {
            const double pos = (px - LW) / cw;
            const float py = curveY (drawn.value (pos / n), y, rh);
            if (first) { d.startNewSubPath (px, py); first = false; } else d.lineTo (px, py);
        }
        g.setColour (juce::Colours::white.withAlpha (0.35f)); g.strokePath (d, juce::PathStrokeType (0.8f));
    }
    for (int i = 0; i < drawn.n; ++i)   // points (of the drawn curve)
    {
        const float px = curveX (drawn.p[(size_t) i].x, n), py = curveY (drawn.p[(size_t) i].y, y, rh);
        if (px < xa - 4 || px > xb + 4) continue;
        const bool active = ((drag == Drag::MsegPoint && i == msegIdx && dragLane == lane) || (i == hoverPoint && hoverLane == lane));
        g.setColour (juce::Colour (0xff1c1d21)); g.fillEllipse (px - 4.5f, py - 4.5f, 9, 9);
        g.setColour (active ? juce::Colours::white : laneColour (lane)); g.drawEllipse (px - 3.5f, py - 3.5f, 7, 7, 1.4f);
        if (active)
        {
            const auto t = juce::String (juce::roundToInt (drawn.p[(size_t) i].y));
            const auto box = juce::Rectangle<float> (px - 14, py - 21 < y + 1 ? py + 7 : py - 21, 28, 14);
            g.setColour (juce::Colour (0xee1c1d21)); g.fillRoundedRectangle (box, 3.0f);
            g.setColour (juce::Colours::white); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (t, box, juce::Justification::centred);
        }
    }
}

int GridComponent::curvePointIn (const Pattern& snap, int lane, float x, float y) const
{
    const float rowY = HH + (float) rowOf (lane) * rowH();
    const int n = snap.laneLen (lane);
    const Mseg& m = snap.mseg[(size_t) (lane - L_CC)];
    int best = -1; float bd = 8.0f;
    for (int i = 0; i < m.n; ++i)
    {
        const float d = juce::Point<float> (curveX (m.p[(size_t) i].x, n), curveY (m.p[(size_t) i].y, rowY, rowH())).getDistanceFrom ({ x, y });
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

int GridComponent::curvePointAt (int lane, float x, float y) const
{
    Pattern snap; { const juce::SpinLock::ScopedLockType lk (proc.patternLock); snap = proc.pattern; }
    return curvePointIn (snap, lane, x, y);
}

float GridComponent::curvePos (const Pattern& p, int lane, float x) const
{
    const double pos = (x - LW) / cellW();
    return (float) juce::jlimit (0.0, 1.0, pos / juce::jmax (1, p.laneLen (lane)));
}

float GridComponent::curveVal (int lane, float y) const
{
    const float rowY = HH + (float) rowOf (lane) * rowH();
    return (float) juce::jlimit (0.0, 127.0, (rowY + rowH() - 2 - y) / (rowH() - 5) * 127.0);
}

void GridComponent::mouseDoubleClick (const juce::MouseEvent& e)
{
    const float x = e.position.x, y = e.position.y;
    const int l = laneAtY (y);
    if (x < LW || y < HH || ! isCC (l)) return;
    {
        const juce::SpinLock::ScopedLockType lk (proc.patternLock);
        auto& p = proc.pattern;
        auto& m = p.mseg[(size_t) (l - L_CC)];
        const int k = curvePointIn (p, l, x, y);
        if (k > 0 && k < m.n - 1) { m.remove (k); p.msegGen[(size_t) (l - L_CC)] = m; }
    }
    drag = Drag::None; hoverPoint = -1;
    repaint();
}

juce::String GridComponent::getTooltip()
{
    const auto pt = getMouseXYRelative();
    const float x = (float) pt.x, y = (float) pt.y;
    if (y < 0 || y >= (float) getHeight() || x < 0) return {};

    if (y < HH)   // lock row
    {
        if (x < LW)
        {
            if (editAllBox().contains (x, y))
                return juce::String ("EDIT ALL is ") + (editAll ? "ON" : "off") + ". While it's on, changing one track's CHANCE, DIV, LENGTH, ROTATE, "
                       "dice (Regen) or Alt-click reset does the same to every track. Click to switch it " + (editAll ? "off." : "on.");
            return "The lock row. Click a step number on the right to lock that step."
                   "\nThe grid shows 16 steps when Len (right panel) is 16 or less, and all 32 (half as wide) when it's more.";
        }
        const int i = stepAtX (x);
        bool locked;
        { const juce::SpinLock::ScopedLockType lk (proc.patternLock); locked = proc.pattern.lock[(size_t) i] != 0; }
        return "Step " + juce::String (i + 1) + (locked ? " is LOCKED (padlock)." : " is unlocked.")
             + "\nClick to " + (locked ? "unlock it." : "lock it.") + " Regen and Auto Gen never change a locked step "
               "in any track, so you can keep the parts you like and re-roll the rest."
               "\nRight-click for Copy, Cut, Paste, Duplicate, Insert, Delete and Clear (all the step tracks of this step), "
               "Copy steps 1-16 to 17-32, and Remove the steps past each track's length.";
    }

    const int l = laneAtY (y);
    const juce::String lane (LANES[(size_t) l].name);
    Pattern snap;
    { const juce::SpinLock::ScopedLockType lk (proc.patternLock); snap = proc.pattern; }

    if (isCC (l) && plusBox (l).contains (x, y))
        return "Add a CC track (up to 4). Each one sends its own curve to its own controller, with its own ROTATE, CHANCE, DIV and LENGTH.";
    if (isCC (l) && minusBox (l).contains (x, y))
        return "Remove this CC track. The tracks below it move up.";
    if (x >= LW && std::abs (x - endMarkerX (snap, l)) <= 4.0f)
        return "End of the track (" + juce::String (snap.laneLen (l)) + " steps). Drag it left/right to set this track's LENGTH"
               + juce::String (editAll ? " (EDIT ALL is on: every track)." : ".");
    if (x < RX)
    {
        if (isCC (l))
            return "CC number: the MIDI controller this track sends (CC off = sends nothing)."
                   "\nClick for a list of common controllers and all 0-127, and to add or remove CC tracks. Drag up/down or scroll to step through them."
                   "\nAlt-click resets this track's curve.";
        return laneAbout (l) + "\nAlt-click the name to reset this track's steps to their defaults.";
    }
    if (x < RX + RW + 0.5f)
        return "Rotate " + lane + " left: every step of this track moves one step earlier (step 1 goes to the end). Nothing is lost.";
    if (x < AX)
        return "Rotate " + lane + " right: every step of this track moves one step later (the last step goes to step 1). Nothing is lost.";
    if (x < AX + AW + 1)
        return lane + " chance: " + juce::String (snap.amt[(size_t) l]) + ". Sets " + chanceAbout (l)
             + "\nDrag up/down (1 per pixel) or left/right, or scroll (5 at a time). Click without dragging to re-roll only this track.";
    if (x < DX + DW + 1.5f)
    {
        const int d = snap.div[(size_t) l];
        return lane + " clock divider: " + (d == 1 ? juce::String ("x1, this track moves every step.")
                                                   : "/" + juce::String (d) + ", this track moves every " + juce::String (d) + " steps.")
             + "\nSlows this track down against the others. Click for a menu, drag up/down or scroll to change.";
    }
    if (x < LW)
        return lane + " length: " + juce::String (snap.llen[(size_t) l]) + " steps. This track loops after this many steps, so tracks with "
               "different lengths drift against each other. Len on the right caps every track.\nClick for a menu, drag up/down or scroll to change.";

    if (isCC (l))
        return "CC curve: one pass over this track's LENGTH (x DIV) steps, sent as smooth CC (8 values per step) to the controller in the track name."
               "\nClick to add a point, drag a point to move it (Shift snaps to the steps), double-click or right-click a point to delete it."
               "\nAlt-drag a segment up/down to bend it. Right-click an empty spot for ready-made Shapes, LFOs (Sine, Triangle, Saw, Square, S&H... at x1-x8) and Rhythmic gates/pumps, plus Invert and Reverse."
               "\nCHANCE + Regen move the points' heights; Undo brings them back.";
    const int i = stepAtX (x);
    juce::String t = lane + ", step " + juce::String (i + 1) + ": " + stepValueText (l, snap.eff (l, i)) + ".\n";
    if (l == L_ON) t << "Click to switch it on/off. Drag across steps to paint the same state.\nRight-click for ready-made rhythms (and to lock this step).";
    else if (l == L_PITCH) t << "Click or drag up/down in the cell to set the value; drag across steps to draw. Shift-drag up/down scales the whole track."
                              "\nRight-click: Transpose up/down (1-12 semitones) and ready-made pitch patterns.";
    else if (! stepPresets (l).empty()) t << "Click or drag up/down in the cell to set the value; drag across steps to draw. Shift-drag up/down scales the whole track."
                              "\nRight-click for ready-made " + juce::String (LANES[(size_t) l].name).toUpperCase() + " patterns.";
    else           t << "Click or drag up/down in the cell to set the value; drag across steps to draw. Shift-drag up/down scales the whole track.";
    if (l < 6) t << "\nAlt-click locks just this step of this track (gold frame + padlock): Regen and Auto Gen leave it alone.";
    if (snap.lock[(size_t) i]) t << "\nThis step is locked: Regen won't change it.";
    else if (l < 6 && snap.cellLock[(size_t) l][(size_t) i]) t << "\nThis step of " + lane.toUpperCase() + " is locked: Regen won't change it (Alt-click to unlock).";
    if (i >= snap.laneLen (l)) t << "\nThis step is past the track's length, so it doesn't play.";
    return t;
}

void GridComponent::paint (juce::Graphics& g)
{
    // copy what we draw under the lock, draw without it
    const Pattern snap = [this] { const juce::SpinLock::ScopedLockType l (proc.patternLock); return proc.pattern; }();
    std::array<int, NL> pos {};
    for (int i = 0; i < NL; ++i) pos[(size_t) i] = proc.shownPos[(size_t) i].load();
    const bool running = proc.running.load();
    updateCols (snap);
    const float W = (float) getWidth(), rh = rowH(), cw = cellW();
    const float pad = narrow() ? 1.5f : 3.0f, valueSize = narrow() ? 7.5f : 10.5f;   // 32 steps: thinner margins, smaller numbers

    g.fillAll (juce::Colour::fromFloatRGBA (0.11f, 0.115f, 0.13f, 1.0f));
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    g.setColour (running ? juce::Colour (0xff80e680) : juce::Colour (0xff9999a6));
    g.drawText (running ? juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6")) : juce::String(), 6, 0, 20, (int) HH, juce::Justification::centredLeft);
    {   // EDIT ALL: lit while on
        const auto r = editAllBox();
        g.setColour (editAll ? juce::Colour (0xffc8a24a) : juce::Colour (0xff2b2b33)); g.fillRoundedRectangle (r, 2.0f);
        g.setColour (editAll ? juce::Colour (0xff1c1d21) : juce::Colour (0xff9999a6));
        g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
        g.drawText ("EDIT ALL", r, juce::Justification::centred);
    }
    // lock row label: "LOCK" + padlock, so it's clear the step numbers lock steps
    g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
    g.setColour (juce::Colour (0xffc8a24a));
    g.drawText ("LOCK", juce::Rectangle<float> (LW - 44, 0, 28, HH), juce::Justification::centredRight);
    drawPadlock (g, { LW - 13, 3.0f, 7.0f, 8.5f }, juce::Colour (0xffc8a24a));

    g.setFont (juce::FontOptions (narrow() ? 8.0f : 9.0f, juce::Font::bold));
    for (int c = 0; c < COLS; ++c)
    {
        const int i = c;
        const float x = LW + (float) c * cw;
        const bool locked = snap.lock[(size_t) i] != 0;
        const auto num = juce::String (i + 1);
        if (locked && narrow())   // no room for the padlock: the gold box says it
        {
            g.setColour (juce::Colour::fromFloatRGBA (0.85f, 0.65f, 0.2f, 0.9f));
            g.fillRoundedRectangle (x + 0.5f, 1.0f, cw - 1, HH - 2, 2.0f);
            g.setColour (juce::Colour (0xff1c1d21));
            g.drawText (num, juce::Rectangle<float> (x, 0, cw, HH), juce::Justification::centred);
        }
        else if (locked)
        {
            g.setColour (juce::Colour::fromFloatRGBA (0.85f, 0.65f, 0.2f, 0.9f));
            g.fillRoundedRectangle (x + 1, 1.0f, cw - 2, HH - 2, 2.0f);
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), num), lw = 6.5f, gap = 2.5f;
            const float sx = x + (cw - (lw + gap + tw)) / 2;
            drawPadlock (g, { sx, 3.0f, lw, 8.0f }, juce::Colour (0xff1c1d21));
            g.setColour (juce::Colour (0xff1c1d21));
            g.drawText (num, juce::Rectangle<float> (sx + lw + gap, 0, tw + 2, HH), juce::Justification::centredLeft);
        }
        else
        {
            g.setColour (i >= snap.P.len ? juce::Colour (0xff595966) : juce::Colour (0xffbfbfcc));
            g.drawText (num, juce::Rectangle<float> (x, 0, cw, HH), juce::Justification::centred);
        }
    }

    for (int l = 0; l < NL; ++l)
    {
        if (! shown (l)) continue;
        const auto& ln = LANES[(size_t) l];
        const float y = HH + (float) rowOf (l) * rh, mid = y + rh / 2;
        const float bt = boxTop (y, rh), bc = bt + 11;   // label-column boxes: top, centre
        const int n = snap.laneLen (l);
        g.setColour (juce::Colour (0xff33333b)); g.fillRect (0.0f, y, W, 1.0f);
        // label area: name, rotate arrows, dice amount, divider, lane length
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.setColour (laneColour (l));
        if (isCC (l))   // name shows the controller number: "CC 74" (click/drag/scroll it to change)
        {
            const int ci = ccIndex (l - L_CC);
            g.setColour (ci == 0 ? laneColour (l, 0.55f) : laneColour (l));
            g.drawFittedText (ci == 0 ? juce::String ("CC OFF") : "CC " + juce::String (ci - 1),
                              juce::Rectangle<float> (3, bt, RX - 4, 22).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
            auto smallButton = [&] (juce::Rectangle<float> r, bool plus)   // "+" adds a CC track, "-" removes this one
            {
                if (r.isEmpty()) return;
                g.setColour (juce::Colour (0xff2a2b31)); g.fillRoundedRectangle (r, 2.0f);
                g.setColour (laneColour (l, 0.8f));
                const auto c = r.getCentre();
                g.fillRect (c.x - 3, c.y - 0.75f, 6.0f, 1.5f);
                if (plus) g.fillRect (c.x - 0.75f, c.y - 3, 1.5f, 6.0f);
            };
            smallButton (plusBox (l), true);
            smallButton (minusBox (l), false);
        }
        else g.drawFittedText (juce::String (ln.name).toUpperCase(), juce::Rectangle<float> (4, bt, RX - 4, 22).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        // captions above the boxes
        {
            g.setFont (juce::FontOptions (7.0f, juce::Font::bold));
            g.setColour (juce::Colour (0xff7d7d8a));
            auto caption = [&] (const char* t, float x0, float w)
            { g.drawText (t, juce::Rectangle<float> (x0 - 6, bt - 10, w + 12, 9), juce::Justification::centredBottom); };
            caption ("ROTATE", RX, 2 * RW + 1);
            caption ("CHANCE", AX, AW);
            caption ("DIV", DX, DW);
            caption ("LENGTH", NX, NW);
        }
        // rotate buttons
        for (int k = 0; k < 2; ++k)
        {
            const float bx = RX + (float) k * (RW + 1);
            g.setColour (juce::Colour (0xff33333d)); g.fillRoundedRectangle (bx, bt, RW, 22, 2.5f);
            juce::Path tri;
            const float cx = bx + RW / 2, s = 3.5f;
            if (k == 0) tri.addTriangle (cx + s * 0.7f, bc - s, cx + s * 0.7f, bc + s, cx - s * 0.8f, bc);
            else        tri.addTriangle (cx - s * 0.7f, bc - s, cx - s * 0.7f, bc + s, cx + s * 0.8f, bc);
            g.setColour (juce::Colour (0xffb3b3bf)); g.fillPath (tri);
        }
        // randomness amount: box with a dice icon and the amount (bar fill = amount)
        const float bx = AX, bw = AW, bh = 22.0f, by = bt;
        g.setColour (juce::Colour (0xff33333d)); g.fillRoundedRectangle (bx, by, bw, bh, 2.5f);
        g.setColour (juce::Colour::fromFloatRGBA (ln.r * 0.6f, ln.g * 0.6f, ln.b * 0.6f, 1.0f));
        g.fillRoundedRectangle (bx, by, juce::jmax (0.0f, bw * (float) snap.amt[(size_t) l] / 100.0f), bh, 2.5f);
        drawDice (g, { bx + 3.0f, bc - 5.5f, 11.0f, 11.0f }, juce::Colours::white.withAlpha (0.9f));
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.setColour (juce::Colours::white.withAlpha (0.95f));
        g.drawText (juce::String (snap.amt[(size_t) l]), juce::Rectangle<float> (bx + 15, by, bw - 17, bh), juce::Justification::centredRight);
        g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
        // clock divider and lane length: small boxes (click = menu, drag up/down or scroll = change)
        auto smallBox = [&] (float bx, float bw, const juce::String& t, juce::Colour c)
        {
            g.setColour (juce::Colour (0xff33333d)); g.fillRoundedRectangle (bx, bt, bw, 22, 2.5f);
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.setColour (c);
            g.drawText (t, juce::Rectangle<float> (bx, bt, bw, 22), juce::Justification::centred);
        };
        smallBox (DX, DW, snap.div[(size_t) l] > 1 ? "/" + juce::String (snap.div[(size_t) l]) : juce::String ("x1"), juce::Colour (0xffb3b3bf));
        smallBox (NX, NW, juce::String (snap.llen[(size_t) l]), juce::Colour (0xfff2d966));

        for (int c = 0; c < COLS; ++c)
        {
            const int i = c;
            const float x0 = LW + (float) c * cw, alpha = i < n ? 1.0f : 0.25f;
            const int v = snap.eff (l, i);
            const float shade = i % 4 == 0 ? 0.8f : 1.0f;   // steps 1, 5, 9, 13... (the beats) a little darker
            g.setColour (juce::Colour::fromFloatRGBA (0.17f * shade, 0.17f * shade, 0.2f * shade, alpha)); g.fillRect (x0 + 1, y + 2, cw - 2, rh - 3);
            g.setColour (laneColour (l, alpha));
            if (l == L_ON) { if (v > 0) { g.setColour (laneColour (l, 0.85f * alpha)); g.fillRect (x0 + pad, y + 4, cw - 2 * pad, rh - 7); } }
            else if (isCC (l)) {}                                // the CC curve is drawn over the whole row below
            else if (l == L_OCT)
            {
                const float hh = (rh - 5) / 2 * (float) std::abs (v) / 3.0f;   // OCT is -3..+3
                g.fillRect (x0 + pad, v >= 0 ? mid - hh : mid, cw - 2 * pad, juce::jmax (1.0f, hh));
                drawCellValue (g, (v > 0 ? "+" : "") + juce::String (v), x0 + pad, y + 2, cw, alpha, valueSize);   // same place as the note names
            }
            else
            {
                const float f = (float) (v - ln.min) / (float) (ln.max - ln.min), bh = juce::jmax (1.0f, (rh - 5) * f);
                g.fillRect (x0 + pad, y + rh - 2 - bh, cw - 2 * pad, bh);
                if (l == L_PITCH)
                {
                    static const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B","C" };
                    drawCellValue (g, snap.P.mode == 0 ? names[juce::jlimit (0, 12, v)] : "-", x0 + pad, y + 2, cw, alpha, valueSize);
                }
            }
            if (! isCC (l) && snap.hasGen && snap.gen[(size_t) l][(size_t) i] != snap.base[(size_t) l][(size_t) i])
            { g.setColour (juce::Colours::white.withAlpha (0.6f)); g.fillRect (x0 + cw - 4, y + 3, 2.0f, 2.0f); }
            if (l < 6 && snap.cellLock[(size_t) l][(size_t) i])   // this one step is locked: gold frame + padlock
            {
                const auto gold = juce::Colour (0xffd9a640);
                g.setColour (gold); g.drawRect (juce::Rectangle<float> (x0 + 1, y + 2, cw - 2, rh - 3), 1.2f);
                const float lw = narrow() ? 5.5f : 7.0f, lh = narrow() ? 7.0f : 8.5f;
                g.setColour (juce::Colour (0xcc1c1d21)); g.fillRoundedRectangle (x0 + cw - lw - 4.5f, y + rh - lh - 4.5f, lw + 3, lh + 3, 1.5f);
                drawPadlock (g, { x0 + cw - lw - 3, y + rh - lh - 3, lw, lh }, gold);
            }
        }
        if (isCC (l)) drawCurve (g, snap, l, y, rh, cw, n);
        if (n <= COLS)      // end-of-track marker
        { g.setColour (juce::Colour (0xe6999ea6)); g.fillRect (LW + (float) n * cw - 1, y + 1, 2.0f, rh - 1); }
        const int pp = pos[(size_t) l];
        if (running && pp >= 0 && pp < COLS)
        {
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.drawRect (juce::Rectangle<float> (LW + (float) pp * cw + 1, y + 1.5f, cw - 2, rh - 2), 1.5f);
        }
    }
    // value of the step under the mouse (also while dragging it)
    {
        const int hl = drag == Drag::Paint ? dragLane : hoverLane;
        const int hs = drag == Drag::Paint ? lastPaintStep : hoverStep;
        if ((hl == L_ON || hl == L_GATE || hl == L_PROB || hl == L_VEL) && hs >= 0 && hs < COLS)   // PITCH and OCT show values in the cells
        {
            static const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B","C+" };
            const int v = snap.eff (hl, hs);
            juce::String t;
            switch (hl)
            {
                case L_ON:    t = v > 0 ? "ON" : "OFF"; break;
                case L_PITCH: t = snap.P.mode == 0 ? juce::String (names[juce::jlimit (0, 12, v)]) : juce::String (v); break;
                case L_GATE:  t = juce::String (v) + "%"; break;
                case L_OCT:   t = (v > 0 ? "+" : "") + juce::String (v); break;
                case L_PROB:  t = juce::String (v) + "%"; break;
                default:      t = juce::String (v); break;
            }
            const float x0 = LW + (float) hs * cw, y0 = HH + (float) rowOf (hl) * rh;
            g.setFont (juce::FontOptions (narrow() ? 9.0f : 10.0f, juce::Font::bold));
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 8;   // wide enough for the text, even at 32 steps
            const float bw = juce::jmax (cw - 2, tw);
            const float bx = juce::jlimit (LW + 1, W - bw - 1, x0 + cw / 2 - bw / 2);
            const auto box = juce::Rectangle<float> (bx, y0 + rh / 2 - 8, bw, 16);
            g.setColour (juce::Colour (0xee1c1d21)); g.fillRoundedRectangle (box, 3.0f);
            g.setColour (laneColour (hl)); g.drawRoundedRectangle (box, 3.0f, 1.0f);
            g.setFont (juce::FontOptions (narrow() ? 9.0f : 10.0f, juce::Font::bold));
            g.setColour (juce::Colours::white);
            g.drawText (t, box, juce::Justification::centred);
        }
    }
    if (snap.P.mode == 1)
    {
        g.setColour (juce::Colour (0xff999999)); g.setFont (juce::FontOptions (7.0f));
        g.drawText ("ARP", juce::Rectangle<float> (6, HH + rh * (float) rowOf (L_PITCH) + rh - 9, 30, 8), juce::Justification::centredLeft);
    }
}

int GridComponent::valueAt (int lane, float y) const
{
    const auto& ln = LANES[(size_t) lane];
    const float top = HH + (float) rowOf (lane) * rowH(), f = 1.0f - (y - top - 2) / (rowH() - 3);
    return juce::jlimit (ln.min, ln.max, (int) std::lround (ln.min + f * (float) (ln.max - ln.min)));
}

void GridComponent::mouseDown (const juce::MouseEvent& e)
{
    const float x = e.position.x, y = e.position.y;
    const juce::SpinLock::ScopedLockType lock (proc.patternLock);
    auto& p = proc.pattern;
    drag = Drag::None; moved = false;
    if (y < HH)
    {
        if (x >= LW && e.mods.isPopupMenu())   // right-click a step number: copy, cut, paste...
        {
            juce::Component::SafePointer<GridComponent> safe (this);
            const int st = stepAtX (x);
            const auto at = e.position;
            juce::MessageManager::callAsync ([safe, st, at] { if (safe != nullptr) safe->showStepActions (st, at); });
            return;
        }
        if (x >= LW) { const int st = stepAtX (x); p.lock[(size_t) st] = p.lock[(size_t) st] ? 0 : 1; }
        else if (editAllBox().contains (x, y)) editAll = ! editAll;
        repaint(); return;
    }
    const int l = laneAtY (y);
    dragLane = l;
    if (isCC (l) && (plusBox (l).contains (x, y) || minusBox (l).contains (x, y)))
    {
        const bool plus = plusBox (l).contains (x, y);
        juce::Component::SafePointer<GridComponent> safe (this);     // outside the pattern lock
        juce::MessageManager::callAsync ([safe, plus, l] { if (safe != nullptr) { if (plus) safe->addCCTrack(); else safe->removeCCTrack (l - L_CC); } });
        return;
    }
    if (x >= LW && ! e.mods.isPopupMenu() && std::abs (x - endMarkerX (p, l)) <= 4.0f)   // drag the end marker: the track's length
    {
        drag = Drag::LaneEnd; startVal = p.llen[(size_t) l];
        return;
    }
    if (x < LW)
    {
        if (x < RX && isCC (l) && ! e.mods.isAltDown()) { drag = Drag::CCNum; startY = y; startVal = ccIndex (l - L_CC); }
        else if (x < RX) { if (e.mods.isAltDown()) forLanes (l, [&] (int k) { p.resetLane (k); }); }
        else if (x < RX + RW + 0.5f) forLanes (l, [&] (int k) { p.rotateLane (k, -1); });
        else if (x < AX) forLanes (l, [&] (int k) { p.rotateLane (k, 1); });
        else if (x < AX + AW + 1) { drag = Drag::Amount; startY = y; startX = x; startVal = p.amt[(size_t) l]; }
        else if (x < DX + DW + 1.5f) { drag = Drag::Div; startY = y; startVal = p.div[(size_t) l]; }
        else { drag = Drag::LaneLen; startY = y; startVal = p.llen[(size_t) l]; }
        repaint(); return;
    }
    if (isCC (l))   // CC curve: add / move / delete points, Alt-drag bends a segment, right-click for shapes
    {
        const int c = l - L_CC;
        auto& m = p.mseg[(size_t) c];
        const int k = curvePointIn (p, l, x, y);
        if (e.mods.isPopupMenu())
        {
            if (k > 0 && k < m.n - 1) { m.remove (k); p.msegGen[(size_t) c] = m; repaint(); return; }
            juce::Component::SafePointer<GridComponent> safe (this);
            const auto at = e.position;
            juce::MessageManager::callAsync ([safe, c, at] { if (safe != nullptr) safe->showShapeMenu (c, at); });
            return;
        }
        if (e.mods.isAltDown())
        {
            const float xx = curvePos (p, l, x);
            int seg = 0; while (seg < m.n - 2 && m.p[(size_t) seg + 1].x <= xx) ++seg;
            drag = Drag::MsegCurve; msegIdx = seg; startY = y; startCurve = m.p[(size_t) seg].c;
            return;
        }
        int idx = k;
        if (idx < 0) idx = m.insert (curvePos (p, l, x), curveVal (l, y));
        if (idx < 0) return;
        drag = Drag::MsegPoint; msegIdx = idx; p.msegGen[(size_t) c] = m;
        repaint(); return;
    }
    if (e.mods.isAltDown() && l < 6 && x >= LW && ! e.mods.isPopupMenu())   // Alt-click: lock / unlock this one step of this track
    {
        const int st = stepAtX (x);
        p.cellLock[(size_t) l][(size_t) st] = p.cellLock[(size_t) l][(size_t) st] ? 0 : 1;
        repaint(); return;
    }
    if (e.mods.isPopupMenu() && ! stepPresets (l).empty())   // right-click the steps: ready-made patterns (and Transpose on PITCH)
    {
        juce::Component::SafePointer<GridComponent> safe (this);
        const auto at = e.position;
        juce::MessageManager::callAsync ([safe, l, at] { if (safe != nullptr) safe->showStepMenu (l, at); });
        return;
    }
    const int i = stepAtX (x);
    if (e.mods.isShiftDown() && l != L_ON)
    {
        for (int j = 0; j < NSTEPS; ++j) orig[(size_t) j] = p.eff (l, j);
        drag = Drag::Scale; startY = y;
    }
    else if (l == L_ON) { paintVal = p.eff (l, i) > 0 ? 0 : 1; p.setStep (l, i, paintVal); drag = Drag::Paint; }
    else { p.setStep (l, i, valueAt (l, y)); drag = Drag::Paint; }
    lastPaintStep = i;
    repaint();
}

void GridComponent::mouseDrag (const juce::MouseEvent& e)
{
    const float x = e.position.x, y = e.position.y;
    const juce::SpinLock::ScopedLockType lock (proc.patternLock);
    auto& p = proc.pattern;
    const int l = dragLane;
    switch (drag)
    {
        case Drag::Amount:
        {
            // drag up/down (1 per pixel) or left/right (the box width = 100)
            const float dx = x - startX, dy = startY - y;
            if (std::abs (dx) > 2 || std::abs (dy) > 2) moved = true;
            const float delta = std::abs (dx) > std::abs (dy) ? dx * 100.0f / AW : dy;
            if (moved) { const int v = juce::jlimit (0, 100, (int) std::lround ((float) startVal + delta)); forLanes (l, [&] (int k) { p.amt[(size_t) k] = v; }); }
        }
            break;
        case Drag::CCNum:
            if (std::abs (y - startY) > 2) moved = true;
            if (moved)
            {
                const int v = juce::jlimit (0, 128, (int) std::lround (startVal + (startY - y) / 3));
                juce::Component::SafePointer<GridComponent> safe (this);     // set the parameter outside the pattern lock
                juce::MessageManager::callAsync ([safe, v, l] { if (safe != nullptr) safe->setCCIndex (l - L_CC, v); });
            }
            break;
        case Drag::MsegPoint:
        {
            if (! isCC (l)) break;
            auto& m = p.mseg[(size_t) (l - L_CC)];
            if (msegIdx < 0 || msegIdx >= m.n) break;
            float xx = curvePos (p, l, x);
            const int n = juce::jmax (1, p.laneLen (l));
            if (e.mods.isShiftDown()) xx = std::round (xx * (float) n) / (float) n;   // Shift: snap to the steps
            if (msegIdx == 0) xx = 0;
            else if (msegIdx == m.n - 1) xx = 1;
            else xx = juce::jlimit (m.p[(size_t) msegIdx - 1].x, m.p[(size_t) msegIdx + 1].x, xx);
            m.p[(size_t) msegIdx].x = xx; m.p[(size_t) msegIdx].y = curveVal (l, y);
            p.msegGen[(size_t) (l - L_CC)] = m;
            break;
        }
        case Drag::MsegCurve:
        {
            if (! isCC (l)) break;
            auto& m = p.mseg[(size_t) (l - L_CC)];
            if (msegIdx < 0 || msegIdx >= m.n - 1) break;
            const float sign = m.p[(size_t) msegIdx + 1].y >= m.p[(size_t) msegIdx].y ? -1.0f : 1.0f;   // drag up = bow up
            m.p[(size_t) msegIdx].c = juce::jlimit (-1.0f, 1.0f, startCurve + sign * (startY - y) / 60.0f);
            p.msegGen[(size_t) (l - L_CC)] = m;
            break;
        }
        case Drag::Div:
            if (std::abs (y - startY) > 2) moved = true;
            if (moved) { const int v = juce::jlimit (1, 16, (int) std::lround (startVal + (startY - y) / 8)); forLanes (l, [&] (int k) { p.div[(size_t) k] = v; }); }
            break;
        case Drag::LaneLen:
            if (std::abs (y - startY) > 2) moved = true;
            if (moved) { const int v = juce::jlimit (1, NSTEPS, (int) std::lround (startVal + (startY - y) / 6)); forLanes (l, [&] (int k) { p.llen[(size_t) k] = v; }); }
            break;
        case Drag::LaneEnd:
        {
            const int len = juce::jlimit (1, COLS, (int) std::lround ((x - LW) / cellW()));
            if (len != p.laneLen (l) || len != p.llen[(size_t) l]) { moved = true; setLaneLength (l, len); }
            break;
        }
        case Drag::Scale:
        {
            const float fct = 1 + (startY - y) / (rowH() * 2);
            for (int j = 0; j < NSTEPS; ++j)
                p.setStep (l, j, juce::jlimit (LANES[(size_t) l].min, LANES[(size_t) l].max, (int) std::lround (orig[(size_t) j] * fct)));
            break;
        }
        case Drag::Paint:
            if (x >= LW)
            {
                const int i = stepAtX (x);
                lastPaintStep = i;
                const float top = HH + (float) rowOf (l) * rowH();
                p.setStep (l, i, l == L_ON ? paintVal : valueAt (l, juce::jlimit (top, top + rowH(), y)));
            }
            break;
        case Drag::None: break;
    }
    repaint();
}

void GridComponent::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::Amount && ! moved)   // click on the dice: regen this lane
    {
        const juce::SpinLock::ScopedLockType lock (proc.patternLock);
        if (editAll) { proc.pattern.pushHist(); forLanes (dragLane, [&] (int k) { proc.pattern.regenLane (k); }); }
        else proc.pattern.regenLaneWithHistory (dragLane);
    }
    if (drag == Drag::Div && ! moved)     showLaneMenu (dragLane, true);
    if (drag == Drag::CCNum && ! moved)   showCCMenu (dragLane - L_CC);
    if (drag == Drag::LaneLen && ! moved) showLaneMenu (dragLane, false);
    drag = Drag::None;
    repaint();
}

void GridComponent::showLaneMenu (int l, bool divider)
{
    int cur;
    { const juce::SpinLock::ScopedLockType lock (proc.patternLock);
      cur = divider ? proc.pattern.div[(size_t) l] : proc.pattern.llen[(size_t) l]; }
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (LANES[(size_t) l].name) + (divider ? ": advance every..." : ": lane length"));
    for (int v = 1; v <= (divider ? 16 : NSTEPS); ++v)
        m.addItem (v, divider ? (v == 1 ? juce::String ("x1  (every step)") : "/" + juce::String (v) + "  (every " + juce::String (v) + " steps)")
                              : juce::String (v) + (v == 1 ? " step" : " steps"),
                   true, v == cur);
    const float bx = divider ? DX : NX, bw = divider ? DW : NW;
    const auto r = juce::Rectangle<float> (bx, boxTop (HH + (float) rowOf (l) * rowH(), rowH()), bw, 22).toNearestInt();
    juce::Component::SafePointer<GridComponent> safe (this);
    m.setLookAndFeel (&getLookAndFeel());   // the plugin's colours and font, not JUCE\'s defaults
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (r)),
                     [safe, l, divider] (int v)
                     {
                         if (safe == nullptr || v <= 0) return;
                         { const juce::SpinLock::ScopedLockType lock (safe->proc.patternLock);
                           safe->forLanes (l, [&] (int k) { (divider ? safe->proc.pattern.div : safe->proc.pattern.llen)[(size_t) k] = v; }); }
                         safe->repaint();
                     });
}

int GridComponent::ccIndex (int c) const
{
    return (int) proc.apvts.getRawParameterValue (SeqPigProcessor::ccParamId (c))->load();
}

void GridComponent::setCCIndex (int c, int index)
{
    if (auto* prm = proc.apvts.getParameter (SeqPigProcessor::ccParamId (c)))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) juce::jlimit (0, 128, index)));
        prm->endChangeGesture();
    }
    repaint();
}

juce::Rectangle<float> GridComponent::plusBox (int l) const
{
    if (! isCC (l) || l - L_CC != ccShown - 1 || ccShown >= NCC) return {};
    return { 4.0f, HH + (float) rowOf (l) * rowH() + rowH() - 12.0f, 11.0f, 10.0f };
}

juce::Rectangle<float> GridComponent::minusBox (int l) const
{
    if (! isCC (l) || ccShown <= 1) return {};
    return { plusBox (l).isEmpty() ? 4.0f : 17.0f, HH + (float) rowOf (l) * rowH() + rowH() - 12.0f, 11.0f, 10.0f };
}

void GridComponent::addCCTrack()
{
    bool added;
    { const juce::SpinLock::ScopedLockType lock (proc.patternLock); added = proc.pattern.addCCTrack(); }
    if (added && onCCTracksChanged) onCCTracksChanged();
}

void GridComponent::removeCCTrack (int c)
{
    bool removed;
    int n;
    { const juce::SpinLock::ScopedLockType lock (proc.patternLock); removed = proc.pattern.removeCCTrack (c); n = proc.pattern.ccTracks; }
    if (! removed) return;
    for (int k = c; k < n; ++k) setCCIndex (k, ccIndex (k + 1));   // the CC numbers move up with their tracks
    if (onCCTracksChanged) onCCTracksChanged();
}

void GridComponent::showShapeMenu (int c, juce::Point<float> at)
{
    juce::PopupMenu m, shapes, lfo, rhythm;
    m.addSectionHeader ("CC " + juce::String (c + 1) + " curve");
    for (int k = 0; k < (int) SHAPE_NAMES.size(); ++k) shapes.addItem (100 + k, SHAPE_NAMES[(size_t) k]);
    for (int k = 0; k < (int) LFO_NAMES.size(); ++k)
    {
        juce::PopupMenu rates;
        for (int r = 0; r < LFO_RATES; ++r)
            rates.addItem (1000 + k * 10 + r, lfoIsRandom (k) ? juce::String (lfoRate (k, r)) + " steps"
                                                              : "x" + juce::String (lfoRate (k, r)) + (r == 0 ? "  (1 cycle)" : "  (" + juce::String (lfoRate (k, r)) + " cycles)"));
        lfo.addSubMenu (LFO_NAMES[(size_t) k], rates);
    }
    rhythm.addSectionHeader ("16 steps across the curve (LENGTH 16 = one bar of 1/16)");
    for (int k = 0; k < (int) RHYTHM_NAMES.size(); ++k) rhythm.addItem (2000 + k, RHYTHM_NAMES[(size_t) k]);
    m.addSubMenu ("Shapes", shapes);
    m.addSubMenu ("LFO", lfo);
    m.addSubMenu ("Rhythmic", rhythm);
    m.addSeparator();
    m.addItem (200, "Invert (upside down)");
    m.addItem (201, "Reverse (back to front)");
    m.addSeparator();
    m.addItem (300, "Add a CC track", ccShown < NCC);
    m.addItem (301, "Remove this CC track", ccShown > 1);
    juce::Component::SafePointer<GridComponent> safe (this);
    m.setLookAndFeel (&getLookAndFeel());   // the plugin's colours and font, not JUCE\'s defaults
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                         .withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> ((int) at.x, (int) at.y, 1, 1))),
                     [safe, c] (int id) { if (safe != nullptr) safe->applyShape (c, id); });
}

void GridComponent::applyShape (int c, int id)
{
    if (id <= 0) return;
    if (id == 300) { addCCTrack(); return; }
    if (id == 301) { removeCCTrack (c); return; }
    {
        const juce::SpinLock::ScopedLockType lock (proc.patternLock);
        auto& p = proc.pattern;
        if (id == 200 || id == 201)                         p.flipCurve (c, id == 201);   // Invert / Reverse
        else if (id >= 2000)                                p.setRhythm (c, id - 2000);
        else if (id >= 1000)                                p.setLfo (c, (id - 1000) / 10, (id - 1000) % 10);
        else if (id >= 100 && id < 100 + (int) SHAPE_NAMES.size()) p.setShape (c, id - 100);
    }
    repaint();
}

void GridComponent::updateCols (const Pattern&)
{
    // zoom: Len (right panel) 16 or less shows 16 steps, more than 16 shows all 32
    COLS = proc.apvts.getRawParameterValue ("len")->load() > 16.5f ? 32 : 16;
}

int GridComponent::columns()
{
    const juce::SpinLock::ScopedLockType lk (proc.patternLock);
    updateCols (proc.pattern);
    return COLS;
}

float GridComponent::endMarkerX (const Pattern& p, int l) const
{
    const int n = p.laneLen (l);
    return n <= COLS ? LW + (float) n * cellW() : -100.0f;
}

void GridComponent::setLaneLength (int l, int len)   // called with the pattern locked
{
    auto& p = proc.pattern;
    forLanes (l, [&] (int k) { p.llen[(size_t) k] = len; });
    if (len > p.P.len)   // past the master Len: raise it so the track really plays that long
    {
        p.P.len = len;
        juce::Component::SafePointer<GridComponent> safe (this);
        juce::MessageManager::callAsync ([safe, len]
        {
            if (safe == nullptr) return;
            if (auto* prm = safe->proc.apvts.getParameter ("len"))
                if ((int) safe->proc.apvts.getRawParameterValue ("len")->load() < len)
                    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) len));
        });
    }
}

void GridComponent::showStepActions (int st, juce::Point<float> at)
{
    bool locked;
    { const juce::SpinLock::ScopedLockType lk (proc.patternLock); locked = proc.pattern.lock[(size_t) st] != 0; }
    juce::PopupMenu m;
    m.addSectionHeader ("Step " + juce::String (st + 1) + "  (ON, PITCH, OCT, GATE, VEL, PROB)");
    m.addItem (1, "Copy");
    m.addItem (2, "Cut");
    m.addItem (3, "Paste", stepClipValid);
    m.addItem (4, "Duplicate (to the next step)", st < NSTEPS - 1);
    m.addSeparator();
    m.addItem (5, "Insert a step here (the rest move right)");
    m.addItem (6, "Delete this step (the rest move left)");
    m.addItem (7, "Clear (default values)");
    m.addSeparator();
    m.addItem (8, locked ? "Unlock" : "Lock (Regen leaves it alone)");
    m.addSeparator();
    m.addSectionHeader ("All steps");
    m.addItem (9, "Copy steps 1-16 to 17-32");
    m.addItem (10, "Remove the steps past each track's length");
    juce::Component::SafePointer<GridComponent> safe (this);
    m.setLookAndFeel (&getLookAndFeel());   // the plugin's colours and font, not JUCE\'s defaults
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                         .withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> ((int) at.x, (int) at.y, 1, 1))),
                     [safe, st] (int id) { if (safe != nullptr) safe->applyStepAction (st, id); });
}

void GridComponent::applyStepAction (int st, int id)
{
    if (id <= 0 || st < 0 || st >= NSTEPS) return;
    {
        const juce::SpinLock::ScopedLockType lock (proc.patternLock);
        auto& p = proc.pattern;
        switch (id)
        {
            case 1: stepClip = p.getStepValues (st); stepClipValid = true; break;
            case 2: stepClip = p.getStepValues (st); stepClipValid = true; p.clearStep (st); break;
            case 3: if (stepClipValid) p.setStepValues (st, stepClip); break;
            case 4: if (st < NSTEPS - 1) p.setStepValues (st + 1, p.getStepValues (st)); break;
            case 5: p.insertStep (st); break;
            case 6: p.deleteStep (st); break;
            case 7: p.clearStep (st); break;
            case 8: p.lock[(size_t) st] = p.lock[(size_t) st] ? 0 : 1; break;
            case 9: p.copyFirstHalf(); break;
            case 10: p.clearPastLength(); break;
            default: break;
        }
    }
    repaint();
}

void GridComponent::showStepMenu (int l, juce::Point<float> at)
{
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (LANES[(size_t) l].name).toUpperCase() + (l == L_ON ? " rhythms" : " steps"));
    if (l == L_PITCH)
    {
        juce::PopupMenu up, down;
        for (int n = 1; n <= 12; ++n)
        {
            const juce::String extra = n == 12 ? "  (octave)" : n == 7 ? "  (fifth)" : n == 5 ? "  (fourth)" : "";
            up.addItem (500 + n, "+" + juce::String (n) + extra);
            down.addItem (500 - n, "-" + juce::String (n) + extra);
        }
        m.addSubMenu ("Transpose up", up);
        m.addSubMenu ("Transpose down", down);
        m.addSeparator();
    }
    const auto& list = stepPresets (l);
    for (int k = 0; k < (int) list.size(); ++k) m.addItem (100 + k, list[(size_t) k].name);
    {
        const int st = stepAtX (at.x);
        bool locked;
        { const juce::SpinLock::ScopedLockType lk (proc.patternLock); locked = proc.pattern.cellLock[(size_t) l][(size_t) st] != 0; }
        m.addSeparator();
        m.addItem (900 + st, (locked ? "Unlock " : "Lock ") + juce::String (LANES[(size_t) l].name).toUpperCase() + " on step " + juce::String (st + 1)
                             + (locked ? juce::String() : juce::String ("  (Alt-click)")));
    }
    juce::Component::SafePointer<GridComponent> safe (this);
    m.setLookAndFeel (&getLookAndFeel());   // the plugin's colours and font, not JUCE\'s defaults
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                         .withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> ((int) at.x, (int) at.y, 1, 1))),
                     [safe, l] (int id) { if (safe != nullptr) safe->applyStepMenu (l, id); });
}

void GridComponent::applyStepMenu (int l, int id)
{
    if (id <= 0) return;
    {
        const juce::SpinLock::ScopedLockType lock (proc.patternLock);
        if (id >= 900 && id < 900 + NSTEPS) { auto& c = proc.pattern.cellLock[(size_t) l][(size_t) (id - 900)]; c = c ? 0 : 1; }
        else if (id >= 488 && id <= 512) proc.pattern.transposePitch (id - 500);
        else if (id >= 100 && id < 100 + (int) stepPresets (l).size()) proc.pattern.applyStepPreset (l, id - 100);
    }
    repaint();
}

void GridComponent::showCCMenu (int c)
{
    const auto names = SeqPigProcessor::ccNumberNames();   // [0] = Off, [n + 1] = CC n
    const int cur = ccIndex (c);
    juce::PopupMenu m, all;
    m.addSectionHeader ("CC track " + juce::String (c + 1) + " sends this controller");
    m.addItem (1, "Off", true, cur == 0);
    m.addSeparator();
    for (int cc : { 1, 2, 7, 10, 11, 71, 72, 73, 74, 75, 91, 93 })
        m.addItem (cc + 2, names[cc + 1], true, cur == cc + 1);
    for (int g = 0; g < 8; ++g)
    {
        juce::PopupMenu sub;
        for (int cc = g * 16; cc < g * 16 + 16; ++cc) sub.addItem (1000 + cc, names[cc + 1], true, cur == cc + 1);
        all.addSubMenu (juce::String (g * 16) + " - " + juce::String (g * 16 + 15), sub);
    }
    m.addSeparator();
    m.addSubMenu ("All controllers", all);
    m.addSeparator();
    m.addItem (2000, "Add a CC track", ccShown < NCC);
    m.addItem (2001, "Remove this CC track", ccShown > 1);
    const auto r = juce::Rectangle<float> (3, boxTop (HH + (float) rowOf (L_CC + c) * rowH(), rowH()), RX - 5, 22).toNearestInt();
    juce::Component::SafePointer<GridComponent> safe (this);
    m.setLookAndFeel (&getLookAndFeel());   // the plugin's colours and font, not JUCE\'s defaults
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (r)),
                     [safe, c] (int id)
                     {
                         if (safe == nullptr || id <= 0) return;
                         if (id == 2000) { safe->addCCTrack(); return; }
                         if (id == 2001) { safe->removeCCTrack (c); return; }
                         safe->setCCIndex (c, id == 1 ? 0 : id >= 1000 ? id - 1000 + 1 : id - 2 + 1);
                     });
}

void GridComponent::mouseMove (const juce::MouseEvent& e)
{
    int hl = -1, hs = -1;
    if (e.position.x >= LW && e.position.y >= HH)
    {
        hl = laneAtY (e.position.y);
        hs = stepAtX (e.position.x);
    }
    const int hp = isCC (hl) ? curvePointAt (hl, e.position.x, e.position.y) : -1;
    bool onMarker = false;
    if (hl >= 0) { const juce::SpinLock::ScopedLockType lk (proc.patternLock); onMarker = std::abs (e.position.x - endMarkerX (proc.pattern, hl)) <= 4.0f; }
    setMouseCursor (onMarker ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    if (hl != hoverLane || hs != hoverStep || hp != hoverPoint) { hoverLane = hl; hoverStep = hs; hoverPoint = hp; repaint(); }
}

void GridComponent::mouseExit (const juce::MouseEvent&)
{
    if (hoverLane >= 0 || hoverPoint >= 0) { hoverLane = hoverStep = hoverPoint = -1; repaint(); }
}

void GridComponent::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float x = e.position.x, y = e.position.y;
    if (y < HH || x >= LW || w.deltaY == 0) return;
    const int l = laneAtY (y);
    const int d = w.deltaY > 0 ? 1 : -1;
    if (x < RX && isCC (l)) { setCCIndex (l - L_CC, ccIndex (l - L_CC) + d); return; }
    if (x < AX) return;
    {
        const juce::SpinLock::ScopedLockType lock (proc.patternLock);
        auto& p = proc.pattern;
        if (x < AX + AW + 1)          { const int v = juce::jlimit (0, 100, p.amt[(size_t) l] + d * 5);   forLanes (l, [&] (int k) { p.amt[(size_t) k] = v; }); }
        else if (x < DX + DW + 1.5f)  { const int v = juce::jlimit (1, 16, p.div[(size_t) l] + d);        forLanes (l, [&] (int k) { p.div[(size_t) k] = v; }); }
        else                          { const int v = juce::jlimit (1, NSTEPS, p.llen[(size_t) l] + d);   forLanes (l, [&] (int k) { p.llen[(size_t) k] = v; }); }
    }
    repaint();
}

// =================================================================== editor
void SeqPigEditor::setupLabel (juce::Label& l, const juce::String& text)
{
    l.setText (text, juce::dontSendNotification);
    l.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    l.setColour (juce::Label::textColourId, CompactLook::label);
    l.setMinimumHorizontalScale (1.0f);
    l.setBorderSize ({ 1, 1, 1, 1 });
    l.setJustificationType (juce::Justification::centredLeft);
    seqPage.addAndMakeVisible (l);
}

void SeqPigEditor::setupCombo (juce::ComboBox& c, const char* id, const juce::String& tip)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)))
        c.addItemList (choice->choices, 1);
    c.setTooltip (tip);
    seqPage.addAndMakeVisible (c);
    comboAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, id, c));
}

void SeqPigEditor::setupNumber (juce::Slider& s, const char* id, const juce::String& tip)
{
    // Number box: drag up/down to change (like Live), mouse wheel works too, double-click to type.
    s.setSliderStyle (juce::Slider::LinearBarVertical);
    s.setSliderSnapsToMousePosition (false);            // relative drag, no jump to the click point
    s.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 15);
    s.setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    s.setTooltip (tip + "\nDrag up/down or scroll to change; double-click to type a value.");
    seqPage.addAndMakeVisible (s);
    sliderAtt.push_back (std::make_unique<APVTS::SliderAttachment> (proc.apvts, id, s));
    // about 8 px of mouse travel per step, at least 120 px for the whole range
    const auto range = s.getRange().getLength() / juce::jmax (1e-9, s.getInterval());
    s.setMouseDragSensitivity (juce::jlimit (120, 400, juce::roundToInt (range * 8.0)));
}

SeqPigEditor::SeqPigEditor (SeqPigProcessor& p) : AudioProcessorEditor (&p), proc (p), grid (p)
{
    setLookAndFeel (&look);
    seqPage.addAndMakeVisible (grid);

    setupCombo (mode, "mode", "Mode.\nSeq: plays the Pitch track as a melody, starting from the key you hold (hold C3 and a step with pitch 7 plays G3).\nArp: plays the keys you hold, one per step, in the order set by the Arp pattern menu. The Pitch track is ignored.");
    setupCombo (arp, "arppat", "Arp pattern (Arp mode only): the order the held keys are played in, e.g. Up, Down, Up-Down, as played, random. The other tracks (On, Gate, Vel, Oct...) still shape each note.");
    setupCombo (play, "playmode", "Play mode.\nLegato: notes last exactly their Gate and can overlap (Gate over 100%), so only the long gates slide on a legato synth.\nMono: one note at a time; each new note cuts the previous one.\nLegato all: every note lasts into the next one, so a mono/legato synth glides on every step.");
    setupCombo (rate, "rate", "Rate: the length of one step, locked to Live's tempo. 1/16 = sixteenth notes, T = triplets, D = dotted.");
    setupCombo (dir, "dir", "Direction every track plays in: Fwd (1 to 16), Bwd (16 to 1), Bounce (back and forth), or Random (any step).");
    setupCombo (scale, "scale", "Scale: the notes Regen picks from for the Pitch track (some notes weigh more and come up more often), and the notes Snap moves pitches to.");
    setupCombo (autoRegen, "autoregen", "Auto Gen: presses Regen for you at this interval while Live plays (e.g. every bar), so the pattern keeps evolving. Off = only when you press Regen. Locked steps are never changed.");
    setupNumber (len, "len", "Len: master length, 1-32 steps (new patterns use 16). Every track loops after its own LENGTH or this value, whichever is shorter. Len 16 or less shows 16 steps; more than 16 shows all 32 (half as wide).");
    setupNumber (swing, "swing", "Swing: delays every second step. 50% = straight, 66% = triplet feel, 75% = heavy shuffle.");
    setupNumber (velBlend, "velpct", "Vel%: how much the Vel track sets the note velocity. 100% = only the Vel track, 0% = only how hard you play the key, in between = a mix.");
    setupNumber (reset, "reset", "Reset: after this many steps every track jumps back to step 1 together, which lines up tracks with different lengths or dividers again. 0 = never.");
    setupNumber (transpose, "transpose", "Trsp: shifts the whole Pitch track up or down in semitones (Seq mode), before Snap moves notes into the Scale.");
    snap.setTooltip ("Snap to scale. On: every pitch is moved to the nearest note of the Scale, so nothing plays out of key. Off: the Pitch track plays exactly as drawn.");
    seqPage.addAndMakeVisible (snap);
    snapAtt = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "snap", snap);

    setupLabel (lPlay, "Play"); setupLabel (lRate, "Rate"); setupLabel (lDir, "Dir"); setupLabel (lLen, "Len");
    setupLabel (lSwing, "Swing"); setupLabel (lVel, "Vel%"); setupLabel (lReset, "Reset"); setupLabel (lTrsp, "Trsp");
    setupLabel (lScale, "Scale"); setupLabel (lAuto, "Auto Gen"); lAuto.setMinimumHorizontalScale (0.6f);
    // each label shows its own control's hint
    for (auto [lab, ctl] : std::initializer_list<std::pair<juce::Label*, juce::SettableTooltipClient*>> {
             { &lPlay, &play }, { &lRate, &rate }, { &lDir, &dir }, { &lLen, &len }, { &lSwing, &swing },
             { &lVel, &velBlend }, { &lReset, &reset }, { &lTrsp, &transpose }, { &lScale, &scale }, { &lAuto, &autoRegen } })
        lab->setTooltip (ctl->getTooltip());

    regenB.setTooltip ("Regen: new random values for every track, as much as each track's CHANCE allows (0 = that track stays as it is). Locked steps are kept. Undo goes back.");
    undoB.setTooltip ("Undo: back to the pattern before the last Regen or track re-roll. Up to 32 levels.");
    redoB.setTooltip ("Redo: brings back a Regen you undid.");
    clearB.setTooltip ("Clear: sets every step of every track back to its default and unlocks all steps. CHANCE, DIV and LENGTH settings are kept. Undo brings the pattern back.");
    regenB.onClick = [this] { proc.regen(); grid.repaint(); };
    undoB.onClick  = [this] { proc.undo();  grid.repaint(); };
    redoB.onClick  = [this] { proc.redo();  grid.repaint(); };
    clearB.onClick = [this] { proc.clearPattern(); grid.repaint(); };
    for (auto* b : { &regenB, &undoB, &redoB, &clearB }) seqPage.addAndMakeVisible (b);

    // Laid out in base units, then drawn 1.5x larger. The preset browser sits in the free space
    // under the sequencer controls (right column), so it is always visible.
    content.addAndMakeVisible (seqPage);
    seqPage.addAndMakeVisible (presetPage);
    presetPage.onPresetLoaded = [this] { grid.repaint(); };

    // MIDI loops: Load / Export / Drag to the DAW
    setupLabel (midiLbl, "MIDI");
    midiLbl.setTooltip ("MIDI loops: Load a .mid file into the steps (or drop one on the plugin), Export what SEQ-P plays as a .mid, or Drag it straight onto a track in Live.");
    loadMidiB.setTooltip ("Load a MIDI loop (.mid) into the steps. Reads up to 32 steps from the bar where the line starts; overlapping notes become slides "
                          "(Legato mode), notes longer than 2 steps become ties, pitches are kept exactly (Chromatic, Snap off), an octave lower. Undo goes back. "
                          "You can also drop a .mid file anywhere on the plugin.");
    exportMidiB.setTooltip ("Export what SEQ-P plays as a MIDI file: notes with their gates, slides, ties, swing and CC, as if C3 is held, "
                            "for one full cycle of all tracks (up to 128 steps).");
    dragMidiB.setTooltip ("Drag this onto a MIDI track or clip slot in Live to drop what SEQ-P plays there as a MIDI clip (same as Export).");
    loadMidiB.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a MIDI loop", juce::File(), "*.mid;*.midi");
        juce::Component::SafePointer<SeqPigEditor> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc) { if (safe != nullptr && fc.getResult().existsAsFile()) safe->loadMidi (fc.getResult()); });
    };
    exportMidiB.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Export the loop as MIDI",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (proc.midiLoopFileName()), "*.mid");
        juce::Component::SafePointer<SeqPigEditor> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr || fc.getResult() == juce::File()) return;
                                  auto f = fc.getResult().withFileExtension ("mid");
                                  int steps = 0;
                                  safe->midiStatus (safe->proc.exportMidiLoop (f, &steps) ? "Saved " + juce::String (steps) + " steps" : "Export failed");
                              });
    };
    dragMidiB.makeFile = [this]
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("SEQ-P");
        dir.createDirectory();
        auto f = dir.getChildFile (proc.midiLoopFileName());
        return proc.exportMidiLoop (f) ? f : juce::File();
    };
    for (auto* b : { &loadMidiB, &exportMidiB }) seqPage.addAndMakeVisible (b);
    seqPage.addAndMakeVisible (dragMidiB);

    hintsB.setToggleState (loadHintsSetting(), juce::dontSendNotification);
    hintsB.setTooltip ("Hints: show these help boxes when the mouse rests on a control. Turn off to hide them. "
                       "Remembered for every SEQ-P.");
    hintsB.onClick = [this] { saveHintsSetting (hintsB.getToggleState()); applyHints(); };
    seqPage.addAndMakeVisible (hintsB);
    applyHints();

    addAndMakeVisible (content);
    content.setTransform (juce::AffineTransform::scale (uiScale));
    grid.onCCTracksChanged = [this] { relayout(); };
    relayout();
    sendLookAndFeelChange();   // controls built before they were attached: rebuild them with the compact style
    startTimerHz (30);
}

// Hints (tooltips) on/off, stored in "SEQ-P/settings.xml" next to the presets folder.
static juce::File settingsFile() { return PresetManager::folder().getParentDirectory().getChildFile ("settings.xml"); }

bool SeqPigEditor::loadHintsSetting()
{
    if (auto xml = juce::XmlDocument::parse (settingsFile())) return xml->getBoolAttribute ("hints", true);
    return true;
}

void SeqPigEditor::saveHintsSetting (bool on)
{
    auto xml = juce::XmlDocument::parse (settingsFile());
    if (xml == nullptr) xml = std::make_unique<juce::XmlElement> ("SEQPIGSETTINGS");
    xml->setAttribute ("hints", on);
    xml->writeTo (settingsFile());
}

void SeqPigEditor::applyHints()
{
    if (hintsB.getToggleState()) { if (tooltips == nullptr) tooltips = std::make_unique<juce::TooltipWindow> (this, 700); }
    else tooltips.reset();
}

bool SeqPigEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi")) return true;
    return false;
}

void SeqPigEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi")) { loadMidi (juce::File (f)); return; }
}

void SeqPigEditor::loadMidi (const juce::File& f)
{
    const auto err = proc.loadMidiLoop (f);
    midiStatus (err.isEmpty() ? "Loaded" : "Can't load");
    if (err.isNotEmpty()) midiLbl.setTooltip (err);
    grid.repaint();
    presetPage.refresh();
}

void SeqPigEditor::midiStatus (const juce::String& text)
{
    midiLbl.setText (text, juce::dontSendNotification);
    juce::Component::SafePointer<SeqPigEditor> safe (this);
    juce::Timer::callAfterDelay (2500, [safe] { if (safe != nullptr) safe->midiLbl.setText ("MIDI", juce::dontSendNotification); });
}

void SeqPigEditor::paint (juce::Graphics& g) { g.fillAll (CompactLook::bg); }

void SeqPigEditor::resized()
{
    grid.setBounds (4, 4, 632, gridH);
    const int A = 644, B = 720, LW = 29, CW = 44;
    auto at = [] (juce::Component& c, int x, int y, int w, int h) { c.setBounds (x, y, w, h); };
    at (mode, A, 4, 72, 16);          at (arp, B, 4, 74, 16);
    at (lPlay, A, 22, LW, 15);        at (play, A + LW, 22, CW, 15);
    at (lRate, B, 22, LW, 15);        at (rate, B + LW, 22, CW + 2, 15);
    at (lDir, A, 39, LW, 15);         at (dir, A + LW, 39, CW, 15);
    at (lLen, B, 39, LW, 15);         at (len, B + LW, 39, CW + 2, 15);
    at (lSwing, A, 56, LW, 15);       at (swing, A + LW, 56, CW, 15);
    at (lVel, B, 56, LW, 15);         at (velBlend, B + LW, 56, CW + 2, 15);
    at (lReset, A, 73, LW, 15);       at (reset, A + LW, 73, CW, 15);
    at (lTrsp, B, 73, LW, 15);        at (transpose, B + LW, 73, CW + 2, 15);
    at (lScale, A, 91, LW, 15);       at (scale, A + LW, 91, 75, 15);     at (snap, A + 106, 91, 46, 15);
    at (lAuto, A, 108, LW + 6, 15);   at (autoRegen, A + LW + 6, 108, CW - 6, 15); at (clearB, B, 108, 74, 15);
    at (regenB, A, 127, 72, 20);      at (undoB, B, 127, 36, 20);          at (redoB, B + 38, 127, 36, 20);
    at (presetPage, A, 151, 150, 4 + gridH - 151 - 38);   // preset browser fills the rest of the column
    const int my = 4 + gridH - 35;                          // MIDI row: label, Load, Export, Drag
    at (midiLbl, A, my, 30, 15); at (loadMidiB, A + 30, my, 38, 15); at (exportMidiB, A + 70, my, 40, 15); at (dragMidiB, A + 112, my, 38, 15);
    at (hintsB, A + 2, 4 + gridH - 16, 70, 15);
}

void SeqPigEditor::relayout()
{
    int n;
    { const juce::SpinLock::ScopedLockType lk (proc.patternLock); n = proc.pattern.ccTracks; }
    n = juce::jlimit (1, seqpig::NCC, n);
    if (n == ccLayout && baseH > 0) return;
    ccLayout = n;
    grid.setCCShown (n);
    gridH = juce::roundToInt (GridComponent::HH + (float) (6 + n) * stepRowH);
    baseH = gridH + 9;
    seqPage.setBounds (0, 0, baseW, baseH);
    content.setBounds (0, 0, baseW, baseH);
    setSize (juce::roundToInt (baseW * uiScale), juce::roundToInt (baseH * uiScale));
    resized();
}

void SeqPigEditor::timerCallback()
{
    relayout();   // a preset, Undo or the host may change the number of CC tracks
    const int v = proc.patternVersion.load();
    const int lenNow = (int) proc.apvts.getRawParameterValue ("len")->load();   // Len changes the zoom (16 / 32 steps)
    if (proc.running.load() || v != lastVersion || lenNow != lastLen) { lastVersion = v; lastLen = lenNow; grid.repaint(); }
}
