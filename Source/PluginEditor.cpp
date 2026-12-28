#include "PluginEditor.h"
using namespace VK;

juce::Font VK::font (float size, bool bold)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

static juce::Colour wheelColour (float t) // 0..1 around the circle
{
    t = t - std::floor (t);
    if (t < 1.0f / 3.0f) return accentC.interpolatedWith (accentA, t * 3.0f);
    if (t < 2.0f / 3.0f) return accentA.interpolatedWith (accentB, (t - 1.0f / 3.0f) * 3.0f);
    return accentB.interpolatedWith (accentC, (t - 2.0f / 3.0f) * 3.0f);
}

//==================================================================== LookAndFeel
void VKLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float thick = std::max (3.0f, radius * 0.12f);
    const float arcR = radius - thick;
    const float angle = a0 + pos * (a1 - a0);
    const bool hover = s.isMouseOverOrDragging();

    juce::Path track; track.addCentredArc (c.x, c.y, arcR, arcR, 0, a0, a1, true);
    g.setColour (juce::Colour (0xff221d30));
    g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (pos > 0.001f)
    {
        juce::Path val; val.addCentredArc (c.x, c.y, arcR, arcR, 0, a0, angle, true);
        juce::ColourGradient grad (accentC, c.x - radius, c.y + radius, accentB, c.x + radius, c.y - radius, false);
        grad.addColour (0.5, accentA);
        g.setGradientFill (grad);
        g.setOpacity (hover ? 0.22f : 0.12f);
        g.strokePath (val, juce::PathStrokeType (thick * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setOpacity (1.0f);
        g.strokePath (val, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    const float bodyR = arcR - thick * 1.4f;
    auto body = juce::Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (c);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (body.translated (0, bodyR * 0.08f).expanded (2.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2d2642), c.x, c.y - bodyR, juce::Colour (0xff120f1b), c.x, c.y + bodyR, false));
    g.fillEllipse (body);
    g.setColour (juce::Colours::white.withAlpha (hover ? 0.16f : 0.08f));
    g.drawEllipse (body.reduced (0.5f), 1.0f);
    const juce::Point<float> dir (std::sin (angle), -std::cos (angle));
    g.setColour (text);
    g.drawLine ({ c + dir * (bodyR * 0.35f), c + dir * (bodyR * 0.8f) }, std::max (2.0f, thick * 0.45f));
}

//==================================================================== Knob
Knob::Knob (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& n) : name (n)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, id, slider);
    if (auto* p = apvts.getParameter (id))
    {
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        auto update = [this, p] { valueText = p->getCurrentValueAsText(); repaint(); };
        slider.onValueChange = update;
        update();
    }
}
void Knob::resized() { auto b = getLocalBounds(); b.removeFromTop (16); b.removeFromBottom (18); slider.setBounds (b); }
void Knob::paint (juce::Graphics& g)
{
    auto b = getLocalBounds();
    g.setColour (dimText); g.setFont (font (10.5f, true).withExtraKerningFactor (0.16f));
    g.drawText (name.toUpperCase(), b.removeFromTop (16), juce::Justification::centred);
    g.setColour (text); g.setFont (font (12.5f));
    g.drawText (valueText, b.removeFromBottom (18), juce::Justification::centred);
}

//==================================================================== ChordWheel
static juce::Point<float> polar (juce::Point<float> c, float r, float degrees)
{
    const float a = juce::degreesToRadians (degrees);
    return { c.x + r * std::sin (a), c.y - r * std::cos (a) };
}

// options arcs (right side of the wheel)
static const int optInner[] = { Chords::None, Chords::Seven, Chords::Maj7, Chords::Add9, Chords::Sus4, Chords::Dim, Chords::Aug };
static const int optOuter[] = { Chords::Six, Chords::Nine, Chords::Eleven, Chords::Thirteen, Chords::SevenSharp9, Chords::Sus2 };
static constexpr float optFrom = 45.0f, optTo = 135.0f;     // degrees, clockwise from 12 o'clock
static constexpr float leftFrom = 225.0f, leftTo = 315.0f;
static const char* leftTitles[] = { "KEY", "INVERSION", "OCTAVE", "BASS" };

static juce::String optionLabel (int ext, bool minor)
{
    if (ext == Chords::None) return minor ? "Minor" : "Major";
    if (minor)
        switch (ext)
        {
            case Chords::Six: return "m6";      case Chords::Seven: return "m7";    case Chords::Maj7: return "mMaj7";
            case Chords::Nine: return "m9";     case Chords::Add9: return "madd9";  case Chords::Eleven: return "m11";
            case Chords::Thirteen: return "m13"; default: break;
        }
    return Chords::extensionLabel (ext);
}

ChordWheel::Geo ChordWheel::geo() const
{
    const float scale = (float) getHeight() / 382.0f;
    return { { (float) getWidth() * 0.5f + 28.0f * scale, (float) getHeight() * 0.5f }, 142.0f * scale, scale };
}

bool ChordWheel::animate()
{
    const float d = rotationTarget - rotation;
    if (std::abs (d) < 0.05f) { const bool moved = std::abs (d) > 0.0f; rotation = rotationTarget; return moved; }
    rotation += d * 0.22f;
    return true;
}

ChordWheel::Hit ChordWheel::hitAt (juce::Point<float> p) const
{
    const auto gm = geo();
    const float R = gm.R, s = gm.scale;
    const float d = p.getDistanceFrom (gm.c);
    float deg = juce::radiansToDegrees (std::atan2 (p.x - gm.c.x, -(p.y - gm.c.y)));
    if (deg < 0) deg += 360.0f;
    Hit h;
    if (d < R * 0.40f) { h.ring = 2; return h; }
    if (d <= R)
    {
        h.ring = d > R * 0.70f ? 0 : (d > R * 0.44f ? 1 : -1);
        if (h.ring < 0) return h;
        h.pos = ((int) std::round ((deg + rotation) / 30.0f) % 12 + 12) % 12;
        return h;
    }
    if (deg >= optFrom && deg <= optTo)
    {
        if (d >= R + 6 * s && d <= R + 58 * s)  { h.ring = 3; h.pos = juce::jlimit (0, 6, (int) ((deg - optFrom) / ((optTo - optFrom) / 7.0f))); }
        if (d >= R + 62 * s && d <= R + 114 * s) { h.ring = 4; h.pos = juce::jlimit (0, 5, (int) ((deg - optFrom) / ((optTo - optFrom) / 6.0f))); }
        return h;
    }
    if (deg >= leftFrom && deg <= leftTo && d >= R + 6 * s && d <= R + 100 * s)
    {
        h.ring = 5;
        h.pos = juce::jlimit (0, 3, (int) ((leftTo - deg) / ((leftTo - leftFrom) / 4.0f)));
        const float mid = leftTo - ((float) h.pos + 0.5f) * (leftTo - leftFrom) / 4.0f;
        h.leftHalf = p.x < polar (gm.c, R + 53 * s, mid).x;   // "<" left half, ">" right half
    }
    return h;
}

void ChordWheel::paint (juce::Graphics& g)
{
    const auto gm = geo();
    const auto c = gm.c;
    const float R = gm.R, sc = gm.scale;
    const float rMajIn = R * 0.70f, rMinIn = R * 0.44f, rCentre = R * 0.40f;
    const int keyPos = Chords::circlePosition (key);
    auto circle = [&] (float r) { return juce::Rectangle<float> (r * 2, r * 2).withCentre (c); };
    auto sector = [&] (float rIn, float rOut, float a0, float a1)
    {
        juce::Path p;
        p.addPieSegment (circle (rOut), juce::degreesToRadians (a0), juce::degreesToRadians (a1), rIn / rOut);
        return p;
    };

    // ---------------- option arcs (right) and settings arc (left)
    auto drawBand = [&] (int ring, int count, float rIn, float rOut, float from, float to, bool reverse)
    {
        const float step = (to - from) / (float) count;
        for (int i = 0; i < count; ++i)
        {
            const float a0 = reverse ? to - step * (float) (i + 1) : from + step * (float) i;
            const float a1 = a0 + step;
            auto seg = sector (rIn, rOut, a0 + 0.7f, a1 - 0.7f);
            const int ext = ring == 3 ? optInner[i] : (ring == 4 ? optOuter[i] : -1);
            const bool sel = ring != 5 && hasCurrent && ext == current.ext;
            const bool avail = ring == 5 || Chords::extensionAvailable (ext, current.minor);
            const bool isHover = hover.ring == ring && hover.pos == i;
            const bool isPressed = pressed.ring == ring && pressed.pos == i;
            const auto mid = (a0 + a1) * 0.5f;
            const auto lp = polar (c, (rIn + rOut) * 0.5f, mid);

            if (sel)
                g.setGradientFill (juce::ColourGradient (accentA, polar (c, rIn, a0), accentB, polar (c, rOut, a1), false));
            else
                g.setColour (ring == 4 ? panel2.darker (0.12f) : panel2);
            g.fillPath (seg);
            if (! sel && avail && (isHover || isPressed)) { g.setColour (accentA.withAlpha (isPressed ? 0.4f : 0.16f)); g.fillPath (seg); }
            g.setColour (juce::Colours::white.withAlpha (0.06f)); g.strokePath (seg, juce::PathStrokeType (1.0f));

            const float boxW = (rOut - rIn) - 4.0f * sc, boxH = std::min (40.0f * sc, (rIn + rOut) * 0.5f * juce::degreesToRadians (step));
            auto box = juce::Rectangle<float> (boxW, boxH).withCentre (lp);
            if (ring == 5)
            {
                g.setColour (dimText); g.setFont (font (8.5f * sc, true).withExtraKerningFactor (0.12f));
                box = box.withSizeKeepingCentre (boxW, 44.0f * sc);
                g.drawText (leftTitles[i], box.withHeight (16.0f * sc), juce::Justification::centred);
                auto valueArea = box.withTrimmedTop (20.0f * sc).withHeight (20.0f * sc);
                g.setColour (text); g.setFont (font (13.5f * sc, true));
                g.drawText (leftValues[(size_t) i], valueArea, juce::Justification::centred);
                g.setColour (accentA.brighter (0.3f)); g.setFont (font (13.0f * sc, true));
                g.drawText ("<", valueArea.withWidth (14.0f * sc), juce::Justification::centred);
                g.drawText (">", valueArea.withTrimmedLeft (boxW - 14.0f * sc), juce::Justification::centred);
            }
            else
            {
                g.setColour (sel ? juce::Colours::white : (avail ? text : dimText.withAlpha (0.35f)));
                g.setFont (font (12.5f * sc, sel));
                g.drawText (optionLabel (ext, current.minor), box, juce::Justification::centred);
            }
        }
    };
    drawBand (3, 7, R + 6 * sc, R + 58 * sc, optFrom, optTo, false);
    drawBand (4, 6, R + 62 * sc, R + 114 * sc, optFrom, optTo, false);
    drawBand (5, 4, R + 6 * sc, R + 100 * sc, leftFrom, leftTo, true);

    g.setColour (dimText); g.setFont (font (9.0f * sc, true).withExtraKerningFactor (0.2f));
    g.drawText ("OPTIONS", juce::Rectangle<float> (90 * sc, 14 * sc).withCentre (polar (c, R + 32 * sc, optFrom - 6.0f)), juce::Justification::centred);
    g.drawText ("MORE", juce::Rectangle<float> (90 * sc, 14 * sc).withCentre (polar (c, R + 88 * sc, optFrom - 4.5f)), juce::Justification::centred);

    // ---------------- the wheel
    g.setColour (accentA.withAlpha (0.08f)); g.fillEllipse (circle (R + 4));
    g.setColour (panel); g.fillEllipse (circle (R));

    int selPos = -1, selRing = -1;
    if (hasCurrent)
    {
        selRing = current.minor ? 1 : 0;
        selPos = Chords::circlePosition (current.minor ? (current.root + 3) % 12 : current.root);
    }

    for (int ring = 0; ring < 2; ++ring)
    {
        const float rOut = ring == 0 ? R : rMajIn, rIn = ring == 0 ? rMajIn : rMinIn;
        for (int p = 0; p < 12; ++p)
        {
            const float mid = (float) p * 30.0f - rotation;
            auto seg = sector (rIn, rOut, mid - 15.0f, mid + 15.0f);
            int rel = ((p - keyPos) % 12 + 12) % 12; if (rel > 6) rel -= 12;
            const bool diatonic = std::abs (rel) <= 1;
            const bool isSel = p == selPos && ring == selRing;
            const bool isHover = hover.ring == ring && hover.pos == p;
            const bool isPressed = pressed.ring == ring && pressed.pos == p;
            const auto col = wheelColour ((float) p / 12.0f);

            if (isSel)
            {
                g.setGradientFill (juce::ColourGradient (col.brighter (0.2f), polar (c, rOut, mid - 15), accentB, polar (c, rIn, mid + 15), false));
                g.fillPath (seg);
                if (isPressed) { g.setColour (juce::Colours::white.withAlpha (0.15f)); g.fillPath (seg); }
            }
            else
            {
                g.setColour (diatonic ? panel2.brighter (0.12f) : (ring == 0 ? panel2 : panel2.darker (0.15f)));
                g.fillPath (seg);
                if (isHover || isPressed) { g.setColour (col.withAlpha (isPressed ? 0.45f : 0.18f)); g.fillPath (seg); }
            }
            g.setColour (juce::Colour (0xff0a0810)); g.strokePath (seg, juce::PathStrokeType (1.5f));

            const int pc = Chords::pcAtCirclePosition (p);
            juce::String label = ring == 0 ? juce::String (Chords::noteName (pc)) : juce::String (Chords::noteName ((pc + 9) % 12)) + "m";
            const auto lp = polar (c, (rOut + rIn) * 0.5f, mid);
            g.setColour (isSel ? juce::Colours::white : (diatonic ? text : dimText));
            g.setFont (font (ring == 0 ? R * 0.095f : R * 0.075f, isSel || diatonic));
            g.drawText (label, juce::Rectangle<float> (R * 0.4f, R * 0.15f).withCentre (lp), juce::Justification::centred);
        }
    }

    {   // diatonic wedge outline
        const float mid = (float) keyPos * 30.0f - rotation;
        g.setColour (accentA.withAlpha (0.55f));
        g.strokePath (sector (rMinIn, R, mid - 45.0f, mid + 45.0f), juce::PathStrokeType (1.6f));
    }

    // centre
    auto cc = circle (rCentre);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2140), c.x, c.y - rCentre, juce::Colour (0xff0f0c17), c.x, c.y + rCentre, false));
    g.fillEllipse (cc);
    g.setColour (pressed.ring == 2 ? accentB : accentA.withAlpha (0.6f));
    g.drawEllipse (cc.reduced (1.0f), 1.5f);
    g.setColour (text);
    g.setFont (font (rCentre * (centreName.length() > 6 ? 0.24f : 0.32f), true));
    g.drawText (centreName, cc.withTrimmedTop (rCentre * 0.45f).withHeight (rCentre * 0.55f), juce::Justification::centred);
    g.setColour (dimText); g.setFont (font (rCentre * 0.13f));
    g.drawText (centreNotes, cc.withTrimmedTop (rCentre * 1.05f).withHeight (rCentre * 0.25f).reduced (rCentre * 0.1f, 0), juce::Justification::centred);
    g.setFont (font (rCentre * 0.11f, true).withExtraKerningFactor (0.2f));
    g.drawText ("KEY " + juce::String (Chords::noteName (key)), cc.withTrimmedTop (rCentre * 0.22f).withHeight (rCentre * 0.22f), juce::Justification::centred);
}

void ChordWheel::mouseDown (const juce::MouseEvent& e)
{
    pressed = hitAt (e.position);
    if (pressed.ring == 2) { if (onCentre) onCentre(); }
    else if (pressed.ring == 0 || pressed.ring == 1)
    {
        const int pc = Chords::pcAtCirclePosition (pressed.pos);
        if (onPress) onPress (pressed.ring == 0 ? pc : (pc + 9) % 12, pressed.ring == 1);
    }
    else if (pressed.ring == 3 || pressed.ring == 4)
    {
        const int ext = pressed.ring == 3 ? optInner[pressed.pos] : optOuter[pressed.pos];
        if (Chords::extensionAvailable (ext, current.minor) && onExtension) onExtension (ext);
        else pressed = {};
    }
    else if (pressed.ring == 5)
    {
        if (onStep) onStep (pressed.pos, pressed.leftHalf ? -1 : 1);
    }
    repaint();
}

void ChordWheel::mouseUp (const juce::MouseEvent&)
{
    if (pressed.ring >= 0 && pressed.ring != 5 && pressed.ring != 2 && onRelease) onRelease();
    pressed = {};
    repaint();
}

void ChordWheel::mouseMove (const juce::MouseEvent& e)
{
    auto h = hitAt (e.position);
    if (h.ring != hover.ring || h.pos != hover.pos) { hover = h; repaint(); }
    setMouseCursor (h.ring >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void ChordWheel::mouseExit (const juce::MouseEvent&) { hover = {}; repaint(); }

//==================================================================== KeyboardView
static bool isBlackKey (int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

juce::Rectangle<float> KeyboardView::keyRect (int note) const
{
    auto keys = getLocalBounds().toFloat().reduced (10.0f, 8.0f);
    int numWhite = 0, whiteIndex = 0;
    for (int n = lowNote; n <= highNote; ++n) if (! isBlackKey (n)) { if (n < note) ++whiteIndex; ++numWhite; }
    const float ww = keys.getWidth() / (float) numWhite;
    if (isBlackKey (note))
        return { keys.getX() + ww * (float) whiteIndex - ww * 0.32f, keys.getY(), ww * 0.64f, keys.getHeight() * 0.6f };
    return { keys.getX() + ww * (float) whiteIndex + 1.0f, keys.getY(), ww - 2.0f, keys.getHeight() };
}

int KeyboardView::noteAt (juce::Point<float> p) const
{
    for (int n = lowNote; n <= highNote; ++n) if (isBlackKey (n) && keyRect (n).contains (p)) return n;
    for (int n = lowNote; n <= highNote; ++n) if (! isBlackKey (n) && keyRect (n).contains (p)) return n;
    return -1;
}

void KeyboardView::mouseDown (const juce::MouseEvent& e)
{
    heldNote = noteAt (e.position);
    if (heldNote >= 0 && onNoteOn) onNoteOn (heldNote);
}

void KeyboardView::mouseDrag (const juce::MouseEvent& e)
{
    const int n = noteAt (e.position);
    if (n == heldNote) return;
    if (heldNote >= 0 && onNoteOff) onNoteOff (heldNote);
    heldNote = n;
    if (heldNote >= 0 && onNoteOn) onNoteOn (heldNote);
}

void KeyboardView::mouseUp (const juce::MouseEvent&)
{
    if (heldNote >= 0 && onNoteOff) onNoteOff (heldNote);
    heldNote = -1;
}

void KeyboardView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel); g.fillRoundedRectangle (b, 12.0f);
    auto bit = [] (uint64_t lo, uint64_t hi, int n) { return n < 64 ? ((lo >> n) & 1) != 0 : ((hi >> (n - 64)) & 1) != 0; };

    const std::array<int, 8> trig { 36, 38, 40, 41, 43, 45, 47, 48 };
    for (int n = lowNote; n <= highNote; ++n)
    {
        if (isBlackKey (n)) continue;
        auto r = keyRect (n);
        const bool down = bit (soundLo, soundHi, n), inChord = bit (chordLo, chordHi, n);
        const int slot = (int) (std::find (trig.begin(), trig.end(), n) - trig.begin());
        if (down)
            g.setGradientFill (juce::ColourGradient (accentC, r.getX(), r.getY(), accentB, r.getX(), r.getBottom(), false));
        else
            g.setColour (triggerZone && slot < 8 ? juce::Colour (0xffcfc3ee) : juce::Colour (0xffe8e4f0));
        g.fillRoundedRectangle (r, 3.0f);
        if (inChord && ! down) { g.setColour (accentA); g.fillEllipse (r.getCentreX() - 3.5f, r.getBottom() - 14.0f, 7.0f, 7.0f); }
        if (triggerZone && slot < 8)
        {
            g.setColour (down ? juce::Colours::white : accentA.darker (0.3f)); g.setFont (font (9.5f, true));
            g.drawText (juce::String (slot + 1), r.withTrimmedTop (r.getHeight() * 0.55f).withTrimmedBottom (r.getHeight() * 0.25f), juce::Justification::centred);
        }
        if (n % 12 == 0)
        {
            g.setColour (juce::Colour (0xff8a83a0)); g.setFont (font (8.5f));
            g.drawText ("C" + juce::String (n / 12 - 2), r.withTrimmedTop (r.getHeight() - 14.0f), juce::Justification::centred);
        }
    }
    for (int n = lowNote; n <= highNote; ++n)
    {
        if (! isBlackKey (n)) continue;
        auto r = keyRect (n);
        const bool down = bit (soundLo, soundHi, n), inChord = bit (chordLo, chordHi, n);
        if (down) g.setGradientFill (juce::ColourGradient (accentC, r.getX(), r.getY(), accentB, r.getX(), r.getBottom(), false));
        else      g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2438), r.getX(), r.getY(), juce::Colour (0xff121018), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 2.5f);
        if (inChord && ! down) { g.setColour (accentB); g.fillEllipse (r.getCentreX() - 3.0f, r.getBottom() - 11.0f, 6.0f, 6.0f); }
    }
}

//==================================================================== ParamStepper / ToggleParam / PlayButton
ParamStepper::ParamStepper (juce::RangedAudioParameter& p, const juce::String& t, bool drag)
    : param (p), attachment (p, [this] (float) { repaint(); }, nullptr), title (t), draggable (drag)
{
    attachment.sendInitialUpdate();
    setMouseCursor (drag ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::PointingHandCursor);
}

void ParamStepper::step (float delta)
{
    const auto& r = param.getNormalisableRange();
    const float interval = r.interval > 0.0f ? r.interval : (r.end - r.start) / 100.0f;
    const float cur = param.convertFrom0to1 (param.getValue());
    attachment.setValueAsCompleteGesture (juce::jlimit (r.start, r.end, cur + delta * interval));
}

void ParamStepper::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (panel2); g.fillRoundedRectangle (b, 12.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawRoundedRectangle (b, 12.0f, 1.0f);
    auto top = b.removeFromTop (b.getHeight() * 0.42f);
    g.setColour (dimText); g.setFont (font (10.0f, true).withExtraKerningFactor (0.16f));
    g.drawText (title.toUpperCase(), top.translated (0, 3), juce::Justification::centred);
    g.setColour (text); g.setFont (font (15.5f, true));
    g.drawText (overrideText.isNotEmpty() ? overrideText : param.getCurrentValueAsText(), b.translated (0, -2), juce::Justification::centred);
    if (overrideText.isEmpty())
    {
        g.setColour (accentA.brighter (0.3f)); g.setFont (font (15.0f, true));
        g.drawText ("<", b.removeFromLeft (24).translated (5, -2), juce::Justification::centred);
        g.drawText (">", b.removeFromRight (24).translated (-5, -2), juce::Justification::centred);
    }
}

void ParamStepper::mouseDown (const juce::MouseEvent& e)
{
    dragged = false;
    dragStartValue = param.convertFrom0to1 (param.getValue());
    if (! draggable && overrideText.isEmpty()) step (e.x < getWidth() / 2 ? -1.0f : 1.0f);
}

void ParamStepper::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggable || overrideText.isNotEmpty() || std::abs (e.getDistanceFromDragStartY()) < 3) return;
    if (! dragged) { dragged = true; attachment.beginGesture(); }
    const auto& r = param.getNormalisableRange();
    attachment.setValueAsPartOfGesture (juce::jlimit (r.start, r.end, std::round (dragStartValue - (float) e.getDistanceFromDragStartY() * 0.5f)));
}

void ParamStepper::mouseUp (const juce::MouseEvent& e)
{
    if (dragged) { attachment.endGesture(); return; }
    if (draggable && overrideText.isEmpty()) step (e.x < getWidth() / 2 ? -1.0f : 1.0f);
}

void ParamStepper::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    if (overrideText.isEmpty()) step (w.deltaY > 0 ? 1.0f : -1.0f);
}

ToggleParam::ToggleParam (juce::RangedAudioParameter& p, const juce::String& t, const juce::String& onT, const juce::String& offT)
    : param (p), attachment (p, [this] (float v) { on = v > 0.5f; repaint(); }, nullptr), title (t), onText (onT), offText (offT)
{
    attachment.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ToggleParam::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (panel2); g.fillRoundedRectangle (b, 12.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawRoundedRectangle (b, 12.0f, 1.0f);
    auto top = b.removeFromTop (b.getHeight() * 0.42f);
    g.setColour (dimText); g.setFont (font (10.0f, true).withExtraKerningFactor (0.16f));
    g.drawText (title.toUpperCase(), top.translated (0, 3), juce::Justification::centred);
    auto pill = b.withSizeKeepingCentre (std::min (b.getWidth() - 16.0f, 64.0f), 22.0f).translated (0, -2);
    if (on && ! dimmed) g.setGradientFill (juce::ColourGradient (accentA, pill.getX(), 0, accentB, pill.getRight(), 0, false));
    else g.setColour (juce::Colour (0xff100c19));
    g.fillRoundedRectangle (pill, 11.0f);
    g.setColour (on && ! dimmed ? juce::Colours::white : dimText); g.setFont (font (11.5f, true));
    g.drawText (on ? onText : offText, pill, juce::Justification::centred);
}

void ToggleParam::mouseDown (const juce::MouseEvent&) { attachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f); }

PlayButton::PlayButton (juce::RangedAudioParameter& p)
    : param (p), attachment (p, [this] (float v) { on = v > 0.5f; repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void PlayButton::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    const float d = std::min (b.getWidth(), b.getHeight()) - 6.0f;
    auto c = juce::Rectangle<float> (d, d).withCentre (b.getCentre());
    if (running)
    {
        g.setColour (accentB.withAlpha (0.18f + 0.22f * pulse));
        g.fillEllipse (c.expanded (2.0f + 3.0f * pulse));
    }
    if (on) g.setGradientFill (juce::ColourGradient (accentC, c.getX(), c.getY(), accentB, c.getRight(), c.getBottom(), false));
    else    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2d2642), c.getX(), c.getY(), juce::Colour (0xff15111f), c.getX(), c.getBottom(), false));
    g.fillEllipse (c);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.35f : 0.1f));
    g.drawEllipse (c.reduced (0.5f), 1.2f);

    g.setColour (juce::Colours::white);
    const auto cc = c.getCentre();
    const float s = d * 0.2f;
    if (on)
        g.fillRoundedRectangle (juce::Rectangle<float> (s * 1.7f, s * 1.7f).withCentre (cc), 3.0f);
    else
    {
        juce::Path tri;
        tri.addTriangle (cc.x - s * 0.7f, cc.y - s, cc.x - s * 0.7f, cc.y + s, cc.x + s * 1.05f, cc.y);
        g.fillPath (tri);
    }
    if (waiting)
    {
        g.setColour (dimText); g.setFont (font (9.0f, true));
        g.drawText ("WAITING FOR DAW", b.withTrimmedTop (b.getHeight() - 10.0f).translated (0, 6), juce::Justification::centred);
    }
}

void PlayButton::mouseDown (const juce::MouseEvent&) { attachment.setValueAsCompleteGesture (on ? 0.0f : 1.0f); }

//==================================================================== SlotStrip
juce::Rectangle<float> SlotStrip::toggleRect() const { return getLocalBounds().toFloat().reduced (10.0f).removeFromLeft (118.0f); }
juce::Rectangle<float> SlotStrip::slotRect (int i) const
{
    auto b = getLocalBounds().toFloat().reduced (10.0f);
    b.removeFromLeft (130.0f);
    const float w = b.getWidth() / (float) VaporKeysProcessor::numSlots;
    return juce::Rectangle<float> (b.getX() + w * (float) i, b.getY(), w, b.getHeight()).reduced (4.0f, 0.0f);
}

void SlotStrip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel); g.fillRoundedRectangle (b, 14.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawRoundedRectangle (b.reduced (0.5f), 14.0f, 1.0f);

    auto t = toggleRect();
    g.setColour (dimText); g.setFont (font (10.0f, true).withExtraKerningFactor (0.16f));
    g.drawText ("MIDI TRIGGER", t.removeFromTop (t.getHeight() * 0.42f), juce::Justification::centredBottom);
    auto pill = t.withSizeKeepingCentre (70.0f, 26.0f).translated (0, 2);
    if (triggerOn) g.setGradientFill (juce::ColourGradient (accentA, pill.getX(), 0, accentB, pill.getRight(), 0, false));
    else g.setColour (panel2);
    g.fillRoundedRectangle (pill, 13.0f);
    g.setColour (triggerOn ? juce::Colours::white : dimText); g.setFont (font (12.0f, true));
    g.drawText (triggerOn ? "ON" : "OFF", pill, juce::Justification::centred);

    static const char* keyNames[] = { "C1", "D1", "E1", "F1", "G1", "A1", "B1", "C2" };
    for (int i = 0; i < VaporKeysProcessor::numSlots; ++i)
    {
        auto r = slotRect (i);
        auto label = r.removeFromBottom (18.0f);
        const bool sel = i == selected;
        g.setColour (panel2); g.fillRoundedRectangle (r, 10.0f);
        if (i == flashSlot && flash > 0.0f)
        {
            g.setColour (accentB.withAlpha (0.45f * flash)); g.fillRoundedRectangle (r, 10.0f);
        }
        if (sel)
        {
            g.setColour (accentA.withAlpha (0.18f)); g.fillRoundedRectangle (r, 10.0f);
            g.setGradientFill (juce::ColourGradient (accentC, r.getX(), 0, accentB, r.getRight(), 0, false));
            g.drawRoundedRectangle (r.reduced (1.0f), 10.0f, 2.0f);
        }
        if (i == playingSlot)
        {
            auto bar = r.reduced (8.0f, 0.0f).removeFromBottom (4.0f).translated (0, -6.0f);
            g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (bar, 2.0f);
            g.setGradientFill (juce::ColourGradient (accentC, bar.getX(), 0, accentB, bar.getRight(), 0, false));
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress)), 2.0f);
        }
        const bool outOfLoop = i >= loopLen && playingSlot >= 0;
        g.setColour (sel ? juce::Colours::white : (outOfLoop ? text.withAlpha (0.35f) : text));
        g.setFont (font (names[(size_t) i].length() > 7 ? 13.0f : 16.0f, true));
        g.drawText (names[(size_t) i], r, juce::Justification::centred);
        g.setColour (triggerOn ? dimText : dimText.withAlpha (0.35f)); g.setFont (font (9.5f, true));
        g.drawText (juce::String (i + 1) + juce::String::fromUTF8 ("  \xc2\xb7  ") + keyNames[i], label, juce::Justification::centredBottom);
    }
}

void SlotStrip::mouseDown (const juce::MouseEvent& e)
{
    if (toggleRect().contains (e.position)) { if (onToggleTrigger) onToggleTrigger(); return; }
    for (int i = 0; i < VaporKeysProcessor::numSlots; ++i)
        if (slotRect (i).contains (e.position)) { if (onPress) onPress (i); return; }
}
void SlotStrip::mouseUp (const juce::MouseEvent&) { if (onRelease) onRelease(); }

//==================================================================== Editor
VaporKeysEditor::VaporKeysEditor (VaporKeysProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      playButton (*p.apvts.getParameter ("play")),
      patternStep (*p.apvts.getParameter ("pattern"), "Pattern", false),
      tempoStep (*p.apvts.getParameter ("tempo"), "Tempo", true),
      lengthStep (*p.apvts.getParameter ("chordlen"), "Chord Length", false),
      loopStep (*p.apvts.getParameter ("loop"), "Loop", false),
      syncToggle (*p.apvts.getParameter ("sync"), "DAW Sync", "ON", "OFF"),
      tone (p.apvts, "tone", "Tone"), hammer (p.apvts, "hammer", "Hammer"), decay (p.apvts, "decay", "Decay"),
      release (p.apvts, "release", "Release"), unison (p.apvts, "unison", "Unison"), width (p.apvts, "width", "Width"),
      room (p.apvts, "room", "Room"), strum (p.apvts, "strum", "Strum"), volume (p.apvts, "volume", "Volume")
{
    setLookAndFeel (&lnf);
    spec = proc.getSlot (proc.selectedSlot);

    for (auto* c : std::initializer_list<juce::Component*> { &keyboard, &wheel, &strip,
                                                             &tone, &hammer, &decay, &release, &unison, &width, &room, &strum, &volume,
                                                             &playButton, &patternStep, &tempoStep, &lengthStep, &loopStep, &syncToggle })
        addAndMakeVisible (c);

    keyboard.onNoteOn  = [this] (int n) { proc.uiNoteOn (n); };
    keyboard.onNoteOff = [this] (int n) { proc.uiNoteOff (n); };
    if (proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone) syncToggle.setVisible (false);

    wheel.onPress = [this] (int root, bool minor)
    {
        spec.root = root; spec.minor = minor; spec.ext = Chords::None;
        if (spec.bass >= 0) spec.bass = Chords::bassRoot;
        commit (false);
    };
    wheel.onRelease = [this] { proc.uiChordOff(); };
    wheel.onCentre  = [this] { proc.uiChordOn (spec, 0.75f, true); };

    wheel.onExtension = [this] (int ext)
    {
        spec.ext = (ext == spec.ext) ? Chords::None : ext;
        commit (false);
    };
    wheel.onStep = [this] (int which, int d)
    {
        if (which == 0)
        {
            auto* param = proc.apvts.getParameter ("key");
            const int k = ((getKey() + d * 7) % 12 + 12) % 12;   // step around the circle of fifths
            param->setValueNotifyingHost (param->convertTo0to1 ((float) k));
            const float target = (float) (Chords::circlePosition (k) * 30);
            const float cur = wheel.getProperties().getWithDefault ("rot", 0.0f);
            const float delta = std::fmod (target - cur + 540.0f, 360.0f) - 180.0f;
            wheel.getProperties().set ("rot", cur + delta);
            wheel.setRotationTarget (cur + delta);
            refresh();
            return;
        }
        if (which == 1) spec.inversion = ((spec.inversion + d) % Chords::NumInversions + Chords::NumInversions) % Chords::NumInversions;
        if (which == 2) spec.octave = juce::jlimit (-1, 2, spec.octave + d);
        if (which == 3) spec.bass = spec.bass + d > 11 ? -2 : (spec.bass + d < -2 ? 11 : spec.bass + d);
        commit (true);
    };

    strip.onPress = [this] (int i)
    {
        proc.selectedSlot = i;
        spec = proc.getSlot (i);
        proc.uiChordOn (spec, 0.75f, false);
        refresh();
    };
    strip.onRelease = [this] { proc.uiChordOff(); };
    strip.onToggleTrigger = [this]
    {
        auto* t = proc.apvts.getParameter ("trigger");
        t->setValueNotifyingHost (t->getValue() > 0.5f ? 0.0f : 1.0f);
        refresh();
    };

    const float rot = (float) (Chords::circlePosition (getKey()) * 30);
    wheel.getProperties().set ("rot", rot);
    wheel.setRotationTarget (rot);
    while (wheel.animate()) {}

    lastTriggerCount = proc.triggerCounter.load();
    refresh();
    setSize (1040, 790);
    startTimerHz (30);
}

VaporKeysEditor::~VaporKeysEditor() { setLookAndFeel (nullptr); }

int VaporKeysEditor::getKey() const { return juce::roundToInt (proc.apvts.getRawParameterValue ("key")->load()); }

void VaporKeysEditor::commit (bool preview)
{
    proc.setSlot (proc.selectedSlot, spec);
    proc.uiChordOn (spec, 0.75f, preview);
    refresh();
}

void VaporKeysEditor::refresh()
{
    wheel.key = getKey();
    wheel.current = spec; wheel.hasCurrent = true;
    wheel.centreName = Chords::name (spec);
    wheel.leftValues[0] = juce::String (Chords::noteName (getKey())) + " / " + Chords::noteName ((getKey() + 9) % 12) + "m";
    wheel.leftValues[1] = Chords::inversionLabel (spec.inversion);
    wheel.leftValues[2] = (spec.octave > 0 ? "+" : "") + juce::String (spec.octave);
    wheel.leftValues[3] = spec.bass == Chords::bassOff ? juce::String ("Off") : spec.bass == Chords::bassRoot ? juce::String ("Root")
                                                  : "/" + juce::String (Chords::noteName (spec.bass));
    for (int i = 0; i < VaporKeysProcessor::numSlots; ++i) strip.names[(size_t) i] = Chords::name (proc.getSlot (i));
    strip.selected = proc.selectedSlot;
    strip.triggerOn = proc.apvts.getRawParameterValue ("trigger")->load() > 0.5f;
    keyboard.triggerZone = strip.triggerOn;
    for (auto* c : std::initializer_list<juce::Component*> { &wheel, &strip, &keyboard }) c->repaint();
}

void VaporKeysEditor::timerCallback()
{
    // follow MIDI-triggered slots
    const int tc = proc.triggerCounter.load();
    if (tc != lastTriggerCount)
    {
        lastTriggerCount = tc;
        const int s = proc.lastTriggeredSlot.load();
        if (s >= 0)
        {
            proc.selectedSlot = s; spec = proc.getSlot (s);
            if (proc.playingSlot.load() < 0) { strip.flashSlot = s; strip.flash = 1.0f; }
            refresh();
        }
    }
    if (strip.flash > 0.0f) { strip.flash = std::max (0.0f, strip.flash - 0.08f); strip.repaint(); }

    // player
    const int ps = proc.playingSlot.load();
    const bool playOn = proc.apvts.getRawParameterValue ("play")->load() > 0.5f;
    const bool sync = proc.syncActive.load();
    playButton.running = ps >= 0;
    playButton.waiting = playOn && ps < 0 && sync;
    playButton.pulse = ps >= 0 ? 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.006f) : 0.0f;
    playButton.repaint();
    const juce::String hostTempo = sync ? juce::String (juce::roundToInt (proc.currentBpm.load())) + " BPM" : juce::String();
    if (tempoStep.overrideText != hostTempo) { tempoStep.overrideText = hostTempo; tempoStep.repaint(); }
    const int loopLen = proc.apvts.getRawParameterValue ("loop")->load() > 0.5f ? 8 : 4;
    if (ps != strip.playingSlot || ps >= 0 || loopLen != strip.loopLen)
    {
        strip.playingSlot = ps; strip.progress = proc.playProgress.load(); strip.loopLen = loopLen;
        strip.repaint();
    }

    const uint64_t a = proc.soundingLo.load(), b = proc.soundingHi.load(), c = proc.chordLo.load(), d = proc.chordHi.load();
    if (a != keyboard.soundLo || b != keyboard.soundHi || c != keyboard.chordLo || d != keyboard.chordHi)
    {
        keyboard.soundLo = a; keyboard.soundHi = b; keyboard.chordLo = c; keyboard.chordHi = d;
        juce::StringArray names;
        for (int n = 0; n < 128; ++n)
            if (n < 64 ? ((c >> n) & 1) : ((d >> (n - 64)) & 1)) names.addIfNotAlreadyThere (Chords::noteName (n));
        wheel.centreNotes = names.joinIntoString ("  ");
        keyboard.repaint(); wheel.repaint();
    }
    if (wheel.animate()) wheel.repaint();
    if (wheel.key != getKey()) refresh();   // key changed by host automation
}

void VaporKeysEditor::paint (juce::Graphics& g)
{
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (std::abs (scale - bgScale) > 0.01f || background.isNull())
    {
        bgScale = scale;
        background = juce::Image (juce::Image::RGB, juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), true);
        juce::Graphics bg (background);
        bg.addTransform (juce::AffineTransform::scale (scale));
        auto b = getLocalBounds().toFloat();
        bg.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, b.getHeight(), false)); bg.fillAll();
        bg.setGradientFill (juce::ColourGradient (accentB.withAlpha (0.09f), b.getRight(), 0, accentB.withAlpha (0.0f), b.getRight() - 420, 300, true)); bg.fillRect (b);
        bg.setGradientFill (juce::ColourGradient (accentC.withAlpha (0.07f), 0, b.getBottom(), accentC.withAlpha (0.0f), 380, b.getBottom() - 300, true)); bg.fillRect (b);

        auto logoFont = font (28.0f, true).withExtraKerningFactor (0.3f);
        juce::GlyphArrangement ga; ga.addLineOfText (logoFont, "VAPOR", 28.0f, 42.0f);
        juce::Path logo; ga.createPath (logo);
        const auto lb = logo.getBounds();
        bg.setGradientFill (juce::ColourGradient (accentC, lb.getX(), 0, accentB, lb.getRight(), 0, false)); bg.fillPath (logo);
        bg.setColour (text); bg.setFont (font (28.0f).withExtraKerningFactor (0.3f));
        bg.drawText ("KEYS", juce::Rectangle<float> (lb.getRight() + 14.0f, 14.0f, 140.0f, 36.0f), juce::Justification::centredLeft);
        bg.setColour (dimText); bg.setFont (font (10.5f, true).withExtraKerningFactor (0.3f));
        bg.drawText (juce::String::fromUTF8 ("MODELLED PIANO  \xc2\xb7  CHORD WHEEL"), juce::Rectangle<float> (b.getRight() - 360.0f, 14.0f, 332.0f, 36.0f), juce::Justification::centredRight);

        auto knobCard = juce::Rectangle<float> (726.0f, 178.0f, 294.0f, 382.0f);
        bg.setColour (panel); bg.fillRoundedRectangle (knobCard, 14.0f);
        bg.setColour (juce::Colours::white.withAlpha (0.07f)); bg.drawRoundedRectangle (knobCard.reduced (0.5f), 14.0f, 1.0f);
        bg.setColour (dimText); bg.setFont (font (10.5f, true).withExtraKerningFactor (0.18f));
        bg.drawText ("PIANO", knobCard.withHeight (30.0f).translated (0, 6), juce::Justification::centred);
    }
    g.drawImage (background, getLocalBounds().toFloat());
}

void VaporKeysEditor::resized()
{
    background = {};
    keyboard.setBounds (20, 64, 1000, 100);

    const int top = 178;
    wheel.setBounds (20, top, 696, 382);

    auto knobs = juce::Rectangle<int> (726, top + 30, 294, 352).reduced (6, 4);
    const int kw = knobs.getWidth() / 3, kh = knobs.getHeight() / 3;
    Knob* grid[9] = { &tone, &hammer, &decay, &release, &unison, &width, &room, &strum, &volume };
    for (int i = 0; i < 9; ++i) grid[i]->setBounds (knobs.getX() + (i % 3) * kw, knobs.getY() + (i / 3) * kh, kw, kh);

    // player row
    auto row = juce::Rectangle<int> (20, 572, 1000, 76);
    playButton.setBounds (row.removeFromLeft (84));
    row.removeFromLeft (8);
    const int w = (row.getWidth() - 4 * 10) / 5;
    for (auto* c : std::initializer_list<juce::Component*> { &patternStep, &tempoStep, &lengthStep, &loopStep, &syncToggle })
    { c->setBounds (row.removeFromLeft (w)); row.removeFromLeft (10); }

    strip.setBounds (20, 662, 1000, 108);
}
