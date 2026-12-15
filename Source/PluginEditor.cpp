#include "PluginEditor.h"

using namespace seqpig;

// =================================================================== grid
static juce::Colour laneColour (int l, float alpha = 1.0f)
{
    return juce::Colour::fromFloatRGBA (LANES[(size_t) l].r, LANES[(size_t) l].g, LANES[(size_t) l].b, alpha);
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

juce::String GridComponent::getTooltip()
{
    const auto p = getMouseXYRelative();
    if (p.y < HH && p.x >= LW)
        return "Lock row: click a step number to lock that step (padlock). Regen and Auto Regen never change "
               "locked steps, so you can keep the parts you like and re-roll the rest. Click again to unlock.";
    if (p.y >= HH && p.x < LW)
    {
        const float x = (float) p.x;
        if (x < RX && (int) ((p.y - HH) / rowH()) == rowOf (L_CC))
            return "CC track: the controller number it sends (Off = sends nothing). Click for a list, drag up/down or scroll to change. "
                   "The track's steps are the CC values (0-127), sent on every step when the value changes, whether a note plays or not.";
        if (x >= RX && x < AX) return "Rotate this lane one step left / right (the pattern shifts, nothing is lost).";
        if (x >= AX && x < AX + AW + 1)
            return "Randomness amount for Regen. Drag up/down or left/right (or scroll) to set it. Click to re-roll only this lane.";
        if (x >= AX + AW + 1 && x < DX + DW + 1.5f)
            return "Clock divider: x1 = this lane moves every step, /2 = every 2nd step, ... Click for a menu, drag up/down or scroll to change.";
        if (x >= DX + DW + 1.5f)
            return "Lane length (steps before this lane loops). Click for a menu, drag up/down or scroll to change.";
        return "Alt-click the lane name to reset this lane.";
    }
    return SettableTooltipClient::getTooltip();
}

void GridComponent::paint (juce::Graphics& g)
{
    // copy what we draw under the lock, draw without it
    const Pattern snap = [this] { const juce::SpinLock::ScopedLockType l (proc.patternLock); return proc.pattern; }();
    std::array<int, NL> pos {};
    for (int i = 0; i < NL; ++i) pos[(size_t) i] = proc.shownPos[(size_t) i].load();
    const bool running = proc.running.load();
    const float W = (float) getWidth(), rh = rowH(), cw = cellW();

    g.fillAll (juce::Colour::fromFloatRGBA (0.11f, 0.115f, 0.13f, 1.0f));
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    g.setColour (running ? juce::Colour (0xff80e680) : juce::Colour (0xff9999a6));
    g.drawText (running ? juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 RUN")) : juce::String ("STEPS"), 6, 0, 100, (int) HH, juce::Justification::centredLeft);

    // lock row label: "LOCK" + padlock, so it's clear the step numbers lock steps
    g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
    g.setColour (juce::Colour (0xffc8a24a));
    g.drawText ("LOCK", juce::Rectangle<float> (LW - 44, 0, 28, HH), juce::Justification::centredRight);
    drawPadlock (g, { LW - 13, 3.0f, 7.0f, 8.5f }, juce::Colour (0xffc8a24a));

    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    for (int i = 0; i < NSTEPS; ++i)
    {
        const float x = LW + (float) i * cw;
        const bool locked = snap.lock[(size_t) i] != 0;
        const auto num = juce::String (i + 1);
        if (locked)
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
        const auto& ln = LANES[(size_t) l];
        const float y = HH + (float) rowOf (l) * rh, mid = y + rh / 2;
        const float bt = boxTop (y, rh), bc = bt + 11;   // label-column boxes: top, centre
        const int n = snap.laneLen (l);
        g.setColour (juce::Colour (0xff33333b)); g.fillRect (0.0f, y, W, 1.0f);
        // label area: name, rotate arrows, dice amount, divider, lane length
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.setColour (laneColour (l));
        if (l == L_CC)
        {
            const int ci = ccIndex();
            g.setFont (juce::FontOptions (7.0f, juce::Font::bold));
            g.drawText ("CC NUM", juce::Rectangle<float> (2, bt - 10, RX - 4, 9), juce::Justification::centredBottom);
            g.setColour (juce::Colour (0xff33333d)); g.fillRoundedRectangle (3, bt, RX - 5, 22, 2.5f);
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.setColour (ci == 0 ? juce::Colour (0xff7d7d8a) : laneColour (l));
            g.drawText (ci == 0 ? juce::String ("Off") : juce::String (ci - 1), juce::Rectangle<float> (3, bt, RX - 5, 22), juce::Justification::centred);
        }
        else g.drawText (ln.name, juce::Rectangle<float> (6, bt, RX - 7, 22), juce::Justification::centredLeft);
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

        for (int i = 0; i < NSTEPS; ++i)
        {
            const float x0 = LW + (float) i * cw, alpha = i < n ? 1.0f : 0.25f;
            const int v = snap.eff (l, i);
            g.setColour (juce::Colour::fromFloatRGBA (0.17f, 0.17f, 0.2f, alpha)); g.fillRect (x0 + 1, y + 2, cw - 2, rh - 3);
            g.setColour (laneColour (l, alpha));
            if (l == L_ON) { if (v > 0) { g.setColour (laneColour (l, 0.85f * alpha)); g.fillRect (x0 + 3, y + 4, cw - 6, rh - 7); } }
            else if (l == L_OCT)
            {
                const float hh = (rh - 5) / 2 * (float) std::abs (v) / 2.0f;
                g.fillRect (x0 + 3, v >= 0 ? mid - hh : mid, cw - 6, juce::jmax (1.0f, hh));
                g.setColour (juce::Colours::white.withAlpha (0.8f * alpha));
                g.setFont (juce::FontOptions (8.0f));
                g.drawText ((v > 0 ? "+" : "") + juce::String (v), juce::Rectangle<float> (x0 + 3, y, cw, rh), juce::Justification::centredLeft);
            }
            else
            {
                const float f = (float) (v - ln.min) / (float) (ln.max - ln.min), bh = juce::jmax (1.0f, (rh - 5) * f);
                g.fillRect (x0 + 3, y + rh - 2 - bh, cw - 6, bh);
                if (l == L_CC)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.85f * alpha));
                    g.setFont (juce::FontOptions (8.0f));
                    g.drawText (juce::String (v), juce::Rectangle<float> (x0 + 3, y + 2, cw, 10), juce::Justification::centredLeft);
                }
                if (l == L_PITCH)
                {
                    static const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B","C" };
                    g.setColour (juce::Colours::white.withAlpha (0.85f * alpha));
                    g.setFont (juce::FontOptions (8.0f));
                    g.drawText (snap.P.mode == 0 ? names[juce::jlimit (0, 12, v)] : "-", juce::Rectangle<float> (x0 + 3, y + 2, cw, 10), juce::Justification::centredLeft);
                }
            }
            if (snap.hasGen && snap.gen[(size_t) l][(size_t) i] != snap.base[(size_t) l][(size_t) i])
            { g.setColour (juce::Colours::white.withAlpha (0.6f)); g.fillRect (x0 + cw - 4, y + 3, 2.0f, 2.0f); }
        }
        g.setColour (juce::Colour (0xe6999ea6)); g.fillRect (LW + (float) n * cw - 1, y + 1, 2.0f, rh - 1);
        if (running && pos[(size_t) l] >= 0)
        {
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.drawRect (juce::Rectangle<float> (LW + (float) pos[(size_t) l] * cw + 1, y + 1.5f, cw - 2, rh - 2), 1.5f);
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
        if (x >= LW) { int s = (int) ((x - LW) / cellW()); if (s >= 0 && s < NSTEPS) p.lock[(size_t) s] = p.lock[(size_t) s] ? 0 : 1; }
        repaint(); return;
    }
    const int l = laneAtRow (juce::jlimit (0, NL - 1, (int) ((y - HH) / rowH())));
    dragLane = l;
    if (x < LW)
    {
        if (x < RX && l == L_CC && ! e.mods.isAltDown()) { drag = Drag::CCNum; startY = y; startVal = ccIndex(); }
        else if (x < RX) { if (e.mods.isAltDown()) p.resetLane (l); }
        else if (x < RX + RW + 0.5f) p.rotateLane (l, -1);
        else if (x < AX) p.rotateLane (l, 1);
        else if (x < AX + AW + 1) { drag = Drag::Amount; startY = y; startX = x; startVal = p.amt[(size_t) l]; }
        else if (x < DX + DW + 1.5f) { drag = Drag::Div; startY = y; startVal = p.div[(size_t) l]; }
        else { drag = Drag::LaneLen; startY = y; startVal = p.llen[(size_t) l]; }
        repaint(); return;
    }
    const int i = juce::jlimit (0, NSTEPS - 1, (int) ((x - LW) / cellW()));
    if (e.mods.isShiftDown() && l != L_ON)
    {
        for (int j = 0; j < NSTEPS; ++j) orig[(size_t) j] = p.eff (l, j);
        drag = Drag::Scale; startY = y;
    }
    else if (l == L_ON) { paintVal = p.eff (l, i) > 0 ? 0 : 1; p.setStep (l, i, paintVal); drag = Drag::Paint; }
    else { p.setStep (l, i, valueAt (l, y)); drag = Drag::Paint; }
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
            if (moved) p.amt[(size_t) l] = juce::jlimit (0, 100, (int) std::lround ((float) startVal + delta));
        }
            break;
        case Drag::CCNum:
            if (std::abs (y - startY) > 2) moved = true;
            if (moved)
            {
                const int v = juce::jlimit (0, 128, (int) std::lround (startVal + (startY - y) / 3));
                juce::Component::SafePointer<GridComponent> safe (this);     // set the parameter outside the pattern lock
                juce::MessageManager::callAsync ([safe, v] { if (safe != nullptr) safe->setCCIndex (v); });
            }
            break;
        case Drag::Div:
            if (std::abs (y - startY) > 2) moved = true;
            if (moved) p.div[(size_t) l] = juce::jlimit (1, 16, (int) std::lround (startVal + (startY - y) / 8));
            break;
        case Drag::LaneLen:
            if (std::abs (y - startY) > 2) moved = true;
            if (moved) p.llen[(size_t) l] = juce::jlimit (1, 16, (int) std::lround (startVal + (startY - y) / 6));
            break;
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
                const int i = juce::jlimit (0, NSTEPS - 1, (int) ((x - LW) / cellW()));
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
        proc.pattern.regenLaneWithHistory (dragLane);
    }
    if (drag == Drag::Div && ! moved)     showLaneMenu (dragLane, true);
    if (drag == Drag::CCNum && ! moved)   showCCMenu();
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
    for (int v = 1; v <= 16; ++v)
        m.addItem (v, divider ? (v == 1 ? juce::String ("x1  (every step)") : "/" + juce::String (v) + "  (every " + juce::String (v) + " steps)")
                              : juce::String (v) + (v == 1 ? " step" : " steps"),
                   true, v == cur);
    const float bx = divider ? DX : NX, bw = divider ? DW : NW;
    const auto r = juce::Rectangle<float> (bx, boxTop (HH + (float) rowOf (l) * rowH(), rowH()), bw, 22).toNearestInt();
    juce::Component::SafePointer<GridComponent> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (r)),
                     [safe, l, divider] (int v)
                     {
                         if (safe == nullptr || v <= 0) return;
                         { const juce::SpinLock::ScopedLockType lock (safe->proc.patternLock);
                           (divider ? safe->proc.pattern.div : safe->proc.pattern.llen)[(size_t) l] = v; }
                         safe->repaint();
                     });
}

int GridComponent::ccIndex() const
{
    return (int) proc.apvts.getRawParameterValue ("ccnum")->load();
}

void GridComponent::setCCIndex (int index)
{
    if (auto* prm = proc.apvts.getParameter ("ccnum"))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) juce::jlimit (0, 128, index)));
        prm->endChangeGesture();
    }
    repaint();
}

void GridComponent::showCCMenu()
{
    const auto names = SeqPigProcessor::ccNumberNames();   // [0] = Off, [n + 1] = CC n
    const int cur = ccIndex();
    juce::PopupMenu m, all;
    m.addSectionHeader ("CC track sends this controller");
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
    const auto r = juce::Rectangle<float> (3, boxTop (HH + (float) rowOf (L_CC) * rowH(), rowH()), RX - 5, 22).toNearestInt();
    juce::Component::SafePointer<GridComponent> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (r)),
                     [safe] (int id)
                     {
                         if (safe == nullptr || id <= 0) return;
                         safe->setCCIndex (id == 1 ? 0 : id >= 1000 ? id - 1000 + 1 : id - 2 + 1);
                     });
}

void GridComponent::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float x = e.position.x, y = e.position.y;
    if (y < HH || x >= LW || w.deltaY == 0) return;
    const int l = laneAtRow (juce::jlimit (0, NL - 1, (int) ((y - HH) / rowH())));
    const int d = w.deltaY > 0 ? 1 : -1;
    if (x < RX && l == L_CC) { setCCIndex (ccIndex() + d); return; }
    if (x < AX) return;
    {
        const juce::SpinLock::ScopedLockType lock (proc.patternLock);
        auto& p = proc.pattern;
        if (x < AX + AW + 1)          p.amt[(size_t) l]  = juce::jlimit (0, 100, p.amt[(size_t) l] + d * 5);
        else if (x < DX + DW + 1.5f)  p.div[(size_t) l]  = juce::jlimit (1, 16, p.div[(size_t) l] + d);
        else                          p.llen[(size_t) l] = juce::jlimit (1, 16, p.llen[(size_t) l] + d);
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
    s.setTooltip (tip + " Drag up/down or scroll to change; double-click to type.");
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
    grid.setTooltip ("Lanes: On, Pitch, Oct, Vel, Prob, Gate. Click or drag in a lane to set step values; shift-drag scales the lane. "
                     "Lane label: arrows rotate the lane, click the dice to regen that lane, drag the dice to set its randomness, "
                     "click x1 or /n for the lane divider (shift-click goes back), drag the yellow number for the lane length, "
                     "alt-click the name to reset the lane. Click a step number to lock that step from Regen.");

    setupCombo (mode, "mode", "Seq plays the Pitch lane, transposed by the key you hold. Arp plays the held keys in the Arp pattern.");
    setupCombo (arp, "arppat", "Order in which held keys are played in Arp mode.");
    setupCombo (play, "playmode", "Poly: notes can overlap. Mono: each note cuts the previous one. Legato: each note overlaps the next (glide).");
    setupCombo (rate, "rate", "Step length, synced to the host tempo.");
    setupCombo (dir, "dir", "Playback direction for every lane.");
    setupCombo (scale, "scale", "Scale used by Regen to pick pitches and by Snap.");
    setupCombo (autoRegen, "autoregen", "Regenerates the random values automatically at this interval while playing.");
    setupNumber (len, "len", "Master length (1-16). Each lane plays its own length or this value, whichever is shorter.");
    setupNumber (swing, "swing", "Delays every second step. 50% = straight, 75% = full shuffle.");
    setupNumber (velBlend, "velpct", "Mix between the velocity of the key you play (0%) and the Vel lane (100%).");
    setupNumber (reset, "reset", "Restarts every lane together after this many steps. 0 = off.");
    setupNumber (transpose, "transpose", "Shifts the Pitch lane in semitones (Seq mode), before Snap.");
    snap.setTooltip ("On: pitches move to the nearest note of the scale. Off: the Pitch lane plays exactly as drawn.");
    seqPage.addAndMakeVisible (snap);
    snapAtt = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "snap", snap);

    setupLabel (lPlay, "Play"); setupLabel (lRate, "Rate"); setupLabel (lDir, "Dir"); setupLabel (lLen, "Len");
    setupLabel (lSwing, "Swing"); setupLabel (lVel, "Vel%"); setupLabel (lReset, "Reset"); setupLabel (lTrsp, "Trsp");
    setupLabel (lScale, "Scale"); setupLabel (lAuto, "Auto");

    regenB.setTooltip ("New random values for every lane whose dice amount is above 0. Locked steps are kept.");
    undoB.setTooltip ("Back to the pattern before the last Regen (up to 32 steps).");
    redoB.setTooltip ("Bring back a Regen you undid.");
    clearB.setTooltip ("Reset every step to its default. Dice amounts, dividers and lane lengths are kept.");
    regenB.onClick = [this] { proc.regen(); grid.repaint(); };
    undoB.onClick  = [this] { proc.undo();  grid.repaint(); };
    redoB.onClick  = [this] { proc.redo();  grid.repaint(); };
    clearB.onClick = [this] { proc.clearPattern(); grid.repaint(); };
    for (auto* b : { &regenB, &undoB, &redoB, &clearB }) seqPage.addAndMakeVisible (b);

    // Laid out in base units, then drawn 1.5x larger. The preset browser sits in the free space
    // under the sequencer controls (right column), so it is always visible.
    content.addAndMakeVisible (seqPage);
    seqPage.setBounds (0, 0, baseW, baseH);
    seqPage.addAndMakeVisible (presetPage);
    presetPage.onPresetLoaded = [this] { grid.repaint(); };

    addAndMakeVisible (content);
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (uiScale));
    setSize (juce::roundToInt (baseW * uiScale), juce::roundToInt (baseH * uiScale));
    sendLookAndFeelChange();   // controls built before they were attached: rebuild them with the compact style
    startTimerHz (30);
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
    at (lAuto, A, 108, LW, 15);       at (autoRegen, A + LW, 108, CW, 15); at (clearB, B, 108, 74, 15);
    at (regenB, A, 127, 72, 20);      at (undoB, B, 127, 36, 20);          at (redoB, B + 38, 127, 36, 20);
    at (presetPage, A, 151, 150, 4 + gridH - 151);   // preset browser fills the rest of the column
}

void SeqPigEditor::timerCallback()
{
    const int v = proc.patternVersion.load();
    if (proc.running.load() || v != lastVersion) { lastVersion = v; grid.repaint(); }
}
