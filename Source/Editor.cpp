#include "Editor.h"
#include "BinaryData.h"
using namespace juce;

namespace { const Colour paper (0xffcdc9bd), ink (0xff171614), mid (0xff69655b), rust (0xffb02a17); constexpr int bandH = 106;
// Tones to start a drone from. They are opened on TONE3000 for the user, never shipped with the plugin.
struct Pick { const char* name; int id; };
const Pick ampPicks[] { { "4x Sunn Model T, by dronefeind", 27467 }, { "Sunn Beta Lead", 40459 }, { "Sunn Model T Reissue 1998, by maestrodimusica", 13705 } };
const Pick cabPicks[] { { "Drone Doom Essentials, Sunn 4x12, by serjthedruid", 45930 }, { "Sunn 2x15 from 1968", 5937 } };
Drawable& logo() { static auto d = Drawable::createFromImageData (BinaryData::t3k_logo_svg, BinaryData::t3k_logo_svgSize); return *d; }
Drawable& mark() { static auto d = Drawable::createFromImageData (BinaryData::t3k_mark_svg, BinaryData::t3k_mark_svgSize); return *d; }
void draw (Graphics& g, Drawable& d, Rectangle<float> r) { d.drawWithin (g, r, RectanglePlacement::centred, 1.0f); } }

DwLook::DwLook()
{
    faces[0] = Typeface::createSystemTypefaceFor (BinaryData::FiraSansCondensedRegular_ttf, BinaryData::FiraSansCondensedRegular_ttfSize);
    faces[1] = Typeface::createSystemTypefaceFor (BinaryData::FiraSansCondensedSemiBold_ttf, BinaryData::FiraSansCondensedSemiBold_ttfSize);
    faces[2] = Typeface::createSystemTypefaceFor (BinaryData::FiraSansCondensedBlack_ttf, BinaryData::FiraSansCondensedBlack_ttfSize);
    setColour (Slider::textBoxTextColourId, ink);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, rust.withAlpha (0.4f));
    setColour (Label::textWhenEditingColourId, ink);
    setColour (TextEditor::focusedOutlineColourId, rust);
    setColour (TextEditor::textColourId, ink);
    setColour (CaretComponent::caretColourId, rust);
    setColour (ComboBox::textColourId, ink);
    setColour (PopupMenu::backgroundColourId, ink);
    setColour (PopupMenu::textColourId, paper);
    setColour (PopupMenu::highlightedBackgroundColourId, rust);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (TooltipWindow::backgroundColourId, ink);
    setColour (TooltipWindow::textColourId, paper);
}
Font DwLook::text (float h, int w) const { return Font (faces[w]).withHeight (h * 0.92f); }

void DwLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto r = Rectangle<int> (x, y, w, h).toFloat().withSizeKeepingCentre ((float) jmin (w, h), (float) jmin (w, h));
    const auto c = r.getCentre(); const float rad = r.getWidth() * 0.5f;
    const float th = rad > 45 ? 8.0f : 5.0f, arc = rad - th * 0.5f, a = a0 + pos * (a1 - a0);
    Path back; back.addCentredArc (c.x, c.y, arc, arc, 0, a0, a1, true);
    g.setColour (ink.withAlpha (0.2f)); g.strokePath (back, PathStrokeType (th));
    const float zero = s.getMinimum() < 0 ? a0 + (float) s.valueToProportionOfLength (0) * (a1 - a0) : a0;
    Path val; val.addCentredArc (c.x, c.y, arc, arc, 0, jmin (a, zero), jmax (a, zero), true);
    g.setColour (rust); g.strokePath (val, PathStrokeType (th));
    const float body = rad - th - 4;
    g.setColour (s.isMouseOverOrDragging() ? ink.brighter (0.12f) : ink); g.fillEllipse (Rectangle<float> (body * 2, body * 2).withCentre (c));
    Path tick; tick.addRectangle (-1.75f, -body + 3, 3.5f, body * 0.5f);
    g.setColour (paper); g.fillPath (tick, AffineTransform::rotation (a).translated (c));
}
void DwLook::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& b)
{
    g.setColour (b.isMouseOver (true) ? rust : ink); g.drawRect (0, 0, w, h, 2);
    Path p; p.addTriangle ((float) w - 20, h * 0.42f, (float) w - 10, h * 0.42f, (float) w - 15, h * 0.62f); g.fillPath (p);
}
void DwLook::positionComboBoxText (ComboBox& b, Label& l) { l.setBounds (4, 0, b.getWidth() - 26, b.getHeight()); l.setFont (text (17, 1)); }

Knob::Knob (DronewallProcessor& p, const String& id, const String& n, DwLook& l, bool b)
    : look (l), name (n), big (b), att (p.state, id, slider)
{
    slider.setLookAndFeel (&l);
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, 90, 22);
    if (auto* prm = p.state.getParameter (id)) slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    slider.setTitle (n);
    addAndMakeVisible (slider);
}
void Knob::paint (Graphics& g)
{
    g.setColour (ink); g.setFont (look.text (big ? 24.0f : 18.0f, big ? 2 : 1));
    g.drawText (name, getLocalBounds().removeFromTop (big ? 28 : 22), Justification::centred);
}
void Knob::resized() { auto r = getLocalBounds(); r.removeFromTop (big ? 30 : 24); slider.setBounds (r); }

FileSlot::FileSlot (DronewallProcessor& p, DwLook& l, int i)
    : proc (p), look (l), slot (i), amp (isAmp (i)), copies (i > 1), cabId (DronewallProcessor::cabId (i / 2)), button (l)
{
    setMouseCursor (MouseCursor::PointingHandCursor);
    addAndMakeVisible (button);
    button.onClick = [this] { if (proc.tones.busy (slot)) proc.tones.cancel(); else if (withAccount) withAccount ([this] { proc.tones.browse (slot); }); };
}
void FileSlot::resized() { button.setBounds (getLocalBounds().reduced (8).removeFromRight (82)); }
void FileSlot::BrowseButton::paintButton (Graphics& g, bool over, bool down)
{
    g.setColour (down ? rust : over ? ink.brighter (0.15f) : ink); g.fillRect (getLocalBounds());
    auto r = getLocalBounds().reduced (6, 7);
    if (cancels) { g.setColour (paper); g.setFont (look.text (17, 1)); g.drawText ("Cancel", r, Justification::centred); return; }
    draw (g, mark(), r.removeFromTop (15).toFloat());
    g.setColour (paper); g.setFont (look.text (16, 1)); g.drawText ("Browse", r, Justification::centredBottom);
}
void FileSlot::refresh()
{
    const auto s = proc.slot (slot); const auto m = proc.tones.message (slot);
    const bool c = proc.state.getRawParameterValue (cabId)->load() > 0.5f, busy = proc.tones.busy (slot);
    if (busy != button.cancels) { button.cancels = busy; button.repaint(); }
    if (s.tone.valid() && (! image.isValid() || s.tone.toneId != shown.tone.toneId))
    { image = ImageFileFormat::loadFrom (s.tone.image()); if (image.isValid()) repaint(); }
    if (! s.tone.valid()) image = {};
    if (s.path == shown.path && s.error == shown.error && s.tone.modelId == shown.tone.modelId && m == message && c == cabOn) return;
    shown = s; message = m; cabOn = c; repaint();
}
void FileSlot::paint (Graphics& g)
{
    auto r = getLocalBounds(); const bool off = ! amp && ! cabOn; const auto& t = shown.tone;
    g.setColour (isMouseOver() ? rust : ink); g.drawRect (r, 2);
    auto tag = r.removeFromLeft (52); if (! off) g.fillRect (tag); else g.fillRect (tag.removeFromRight (2));
    g.setColour (off ? ink : paper); g.setFont (look.text (19, 2)); g.drawText (amp ? "AMP" : "CAB", tag, Justification::centred);
    if (image.isValid()) g.drawImage (image, r.removeFromLeft (r.getHeight()).reduced (2, 2).toFloat());
    r.removeFromLeft (10); r.setRight (button.getX() - 8); r.reduce (0, 8);

    const auto file = File::createFileWithoutCheckingPath (shown.path).getFileNameWithoutExtension();
    String a, b, c; bool bad = false;
    if (t.valid())
    {
        a = t.title; b = "by " + t.creator + ", " + t3k::gearLabel (t.gear) + " " + t3k::formatLabel (t.format);
        c = t.count > 1 ? String (t.index) + " of " + String (t.count) + ": " + t.model : t.model;
    }
    else if (shown.path.isNotEmpty()) { a = file; b = "File from this computer"; }
    else { a = amp ? "Built-in drive" : "Built-in cabinet"; b = amp ? "Click for captures, or drop a .nam" : "Click for cabinets, or drop a .wav"; }
    if (copies && shown.path.isEmpty()) { a = "Same as stack 1"; b = amp ? "Click to give it its own capture" : "Click to give it its own cabinet"; }
    if (off) { a = "Cabinet off"; b = "Click to turn it back on"; c = {}; }
    if (shown.error.isNotEmpty()) { bad = true; c = {}; b = t.valid() && shown.error == "file not found" ? String ("Not on this computer. Click to get it") : shown.error; }
    if (message.isNotEmpty()) { bad = ! proc.tones.busy (slot); b = message; c = {}; }
    const int lines = c.isEmpty() ? 2 : 3; auto box = r.withSizeKeepingCentre (r.getWidth(), lines == 3 ? 52 : 40);
    g.setColour (ink); g.setFont (look.text (18, 1)); g.drawText (a, box.removeFromTop (21), Justification::centredLeft, true);
    g.setColour (bad ? rust : mid.darker (0.35f)); g.setFont (look.text (15)); g.drawText (b, box.removeFromTop (17), Justification::centredLeft, true);
    if (lines == 3) g.drawText (c, box, Justification::centredLeft, true);
}
void FileSlot::mouseUp (const MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition()) || proc.tones.busy (slot)) return;
    if (shown.error == "file not found" && shown.tone.valid()) { withAccount ([this] { proc.tones.load (slot, shown.tone.toneId, shown.tone.modelId); }); return; }
    if (! amp && ! cabOn) { proc.state.getParameter (cabId)->setValueNotifyingHost (1.0f); return; }
    menu();
}
void FileSlot::menu()
{
    proc.tones.clearMessage (slot);
    PopupMenu m; const auto t = shown.tone; SafePointer<FileSlot> self (this);
    auto item = [&] (const String& text, std::function<void()> f) { m.addItem (text, [self, f] { if (self) f(); }); };
    if (t.count > 1) item ("Other files in this pack...", [this] { models(); });
    if (t.valid()) item ("Open this tone on tone3000.com", [t] { if (t.url.startsWith ("https://")) URL (t.url).launchInDefaultBrowser(); });
    if (t.valid()) m.addSeparator();
    item ("Browse TONE3000...", [this] { withAccount ([this] { proc.tones.browse (slot); }); });
    item (amp ? "Open a .nam file..." : "Open a .wav file...", [this] { if (onOpen) onOpen(); });
    m.addSectionHeader ("Sunn on TONE3000");
    auto pick = [&] (const Pick& p) { item (p.name, [this, id = p.id] { withAccount ([this, id] { proc.tones.load (slot, id); }); }); };
    if (amp) for (auto& p : ampPicks) pick (p); else for (auto& p : cabPicks) pick (p);
    m.addSeparator();
    if (! amp) item ("Turn the cabinet off", [this] { proc.state.getParameter (cabId)->setValueNotifyingHost (0.0f); });
    if (shown.path.isNotEmpty()) item (copies ? "Same as stack 1" : amp ? "Back to the built-in drive" : "Back to the built-in cabinet", [this] { proc.clear (slot); });
    if (proc.tones.signedIn()) item ("Sign out of TONE3000", [this] { proc.tones.signOut(); });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this));
}
void FileSlot::models()
{
    SafePointer<FileSlot> self (this);
    proc.tones.listModels (slot, [self] (Array<t3k::Model> list)
    {
        if (! self) return;
        PopupMenu m; const auto t = self->shown.tone;
        for (auto& x : list) m.addItem (x.name, true, x.id == t.modelId, [self, id = x.id, tone = t.toneId] { if (self) self->proc.tones.load (self->slot, tone, id); });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (self.getComponent()));
    });
}

Splash::Splash (DwLook& l) : look (l), go ("Continue in browser", l, true), no ("Not now", l, false)
{
    addAndMakeVisible (go); addAndMakeVisible (no); setWantsKeyboardFocus (true);
    go.onClick = [this] { setVisible (false); if (auto f = std::exchange (onGo, nullptr)) f(); };
    no.onClick = [this] { onGo = nullptr; setVisible (false); };
}
bool Splash::keyPressed (const KeyPress& k) { if (k == KeyPress::escapeKey) { no.onClick(); return true; } return false; }
void Splash::resized() { auto r = card().reduced (36, 30).removeFromBottom (44); go.setBounds (r.removeFromLeft (230)); r.removeFromLeft (14); no.setBounds (r.removeFromLeft (120)); }
void Splash::paint (Graphics& g)
{
    g.fillAll (ink.withAlpha (0.72f)); auto r = card(); g.setColour (ink); g.fillRect (r); g.setColour (paper); g.drawRect (r, 2);
    r.reduce (36, 30); auto top = r.removeFromTop (30);
    g.setFont (look.text (30, 2)); g.drawText ("DRONEWALL  +", top.removeFromLeft (188), Justification::centredLeft);
    draw (g, logo(), top.removeFromLeft (190).toFloat());
    r.removeFromTop (18); g.setFont (look.text (18));
    g.drawFittedText ("TONE3000 is a free library of amp captures and cabinet IRs made by players. Sign in or create an account in your browser, pick a tone, and it loads into this slot.\n\nDronewall never sees your email or sign-in code.", r.removeFromTop (130), Justification::topLeft, 7, 1.0f);
}
void Splash::Flat::paintButton (Graphics& g, bool over, bool)
{
    g.setColour (main ? (over ? rust.brighter (0.15f) : rust) : ink); g.fillRect (getLocalBounds());
    if (! main) { g.setColour (over ? Colours::white : paper); g.drawRect (getLocalBounds(), 2); }
    g.setColour (main ? Colours::white : paper); g.setFont (look.text (19, 1)); g.drawText (getButtonText(), getLocalBounds(), Justification::centred);
}

StackTile::StackTile (DronewallProcessor& p, DwLook& l, int i) : proc (p), look (l), stack (i) { setMouseCursor (MouseCursor::PointingHandCursor); setTitle ("Stack " + String (i + 1)); }
void StackTile::refresh (bool sel)
{
    const bool o = stack == 0 || proc.state.getRawParameterValue (DronewallProcessor::stackId (stack, "on"))->load() > 0.5f;
    const auto s = proc.slot (stack * 2);
    const auto n = s.tone.valid() ? s.tone.title : s.path.isNotEmpty() ? File::createFileWithoutCheckingPath (s.path).getFileNameWithoutExtension() : stack == 0 ? String ("built-in") : String ("same as 1");
    if (sel == selected && o == on && n == name) return;
    selected = sel; on = o; name = n; repaint();
}
void StackTile::mouseUp (const MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    if (on && stack > 0 && removeArea().contains (e.getPosition())) { if (onRemove) onRemove(); }
    else if (onSelect) onSelect();
}
void StackTile::paint (Graphics& g)
{
    auto r = getLocalBounds(); const bool over = isMouseOver();
    if (! on)
    {
        g.setColour (over ? rust : ink.withAlpha (0.45f)); g.drawRect (r, 2);
        g.setFont (look.text (18, 1)); g.setColour (over ? rust : mid.darker (0.35f)); g.drawText ("+ Stack " + String (stack + 1), r, Justification::centred); return;
    }
    // A cabinet: solid when it is the one being edited, outlined otherwise.
    g.setColour (selected ? ink : over ? rust : ink); if (selected) g.fillRect (r); else g.drawRect (r, 2);
    const auto fg = selected ? paper : ink; g.setColour (fg);
    g.setFont (look.text (34, 2)); g.drawText (String (stack + 1), r.reduced (10, 6), Justification::topLeft);
    g.setFont (look.text (14)); g.drawText (name, r.reduced (10, 8).removeFromBottom (18), Justification::centredLeft, true);
    if (stack > 0) { g.setFont (look.text (18, 1)); g.drawText (String::charToString (0x00d7), removeArea(), Justification::centred); }
}

void FreezeBar::paintButton (Graphics& g, bool over, bool down)
{
    const bool on = getToggleState(); auto r = getLocalBounds();
    g.setColour (on ? rust : ink); if (down) g.setColour (rust.darker (0.3f));
    g.fillRect (r);
    if (over && ! on) { g.setColour (rust); g.drawRect (r, 3); }
    g.setColour (on ? Colours::white : paper);
    g.setFont (look.text (38, 2)); g.drawText (on ? "FROZEN" : "FREEZE", r.withTrimmedLeft (22), Justification::centredLeft);
    g.setFont (look.text (18)); g.drawText (on ? "click to let go" : "click to hold what is ringing now", r.withTrimmedRight (22), Justification::centredRight);
}

DronewallEditor::DronewallEditor (DronewallProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      input (p, "input", "Input", look), sub (p, "sub", "Sub", look), level (p, "level", "Level", look), feedback (p, "feedback", "Feedback", look, true),
      bloom (p, "bloom", "Bloom", look), decay (p, "decay", "Decay", look), howl (p, "howl", "Howl", look), distance (p, "distance", "Distance", look),
      frzLevel (p, "freezeLevel", "Hold level", look), frzFade (p, "freezeFade", "Fade", look), freeze (look), splash (look),
      harmonicAtt ([&]() -> AudioProcessorValueTreeState::ComboBoxAttachment {
          harmonic.addItemList (dynamic_cast<AudioParameterChoice*> (p.state.getParameter ("harmonic"))->choices, 1);
          return { p.state, "harmonic", harmonic }; }()),
      sourceAtt ([&]() -> AudioProcessorValueTreeState::ComboBoxAttachment {
          source.addItemList (dynamic_cast<AudioParameterChoice*> (p.state.getParameter ("freezeSource"))->choices, 1);
          return { p.state, "freezeSource", source }; }()),
      freezeAtt (p.state, "freeze", freeze)
{
    setLookAndFeel (&look);
    for (Component* c : std::initializer_list<Component*> { &input, &sub, &level, &feedback, &bloom, &decay, &howl, &distance, &frzLevel, &frzFade, &harmonic, &source, &freeze })
        addAndMakeVisible (c);
    for (int i = 0; i < dw::kStacks * 2; ++i)
    {
        auto* slot = slots.add (new FileSlot (p, look, i)); addChildComponent (slot);
        slot->onOpen = [this, i] { choose (i); };
        slot->withAccount = [this] (std::function<void()> f) { if (proc.tones.signedIn()) f(); else splash.ask (std::move (f)); };
    }
    for (int i = 0; i < dw::kStacks; ++i)
    {
        auto* tile = tiles.add (new StackTile (p, look, i)); addAndMakeVisible (tile);
        auto turn = [this, i] (bool on) { if (i > 0) proc.state.getParameter (DronewallProcessor::stackId (i, "on"))->setValueNotifyingHost (on ? 1.0f : 0.0f); };
        tile->onSelect = [this, i, turn] { turn (true); select (i); };
        tile->onRemove = [this, i, turn] { turn (false); if (proc.selectedStack == i) select (0); };
        for (auto* w : { "level", "pan", "detune", "delay" })
            addChildComponent (stackKnobs.add (new Knob (p, DronewallProcessor::stackId (i, w), String (w).substring (0, 1).toUpperCase() + String (w).substring (1), look)));
    }
    addAndMakeVisible (site); site.setTooltip ("Open tone3000.com");
    addChildComponent (splash);
    setSize (900, 640);
    select (p.selectedStack);
    timerCallback();
    startTimerHz (30);
}
DronewallEditor::~DronewallEditor() { setLookAndFeel (nullptr); }

void DronewallEditor::select (int stack)
{
    proc.selectedStack = stack;
    for (int i = 0; i < slots.size(); ++i) slots[i]->setVisible (i / 2 == stack);
    for (int i = 0; i < stackKnobs.size(); ++i) stackKnobs[i]->setVisible (i / 4 == stack);
    for (int i = 0; i < tiles.size(); ++i) tiles[i]->refresh (i == stack);
}

void DronewallEditor::resized()
{
    splash.setBounds (getLocalBounds()); site.setBounds (262, 18, 150, 42);
    auto r = getLocalBounds(); r.removeFromTop (bandH); r.reduce (24, 16);
    freeze.setBounds (r.removeFromBottom (58)); r.removeFromBottom (14);
    // the wall on the left, the selected stack's own knobs on the right, its files below
    auto wallRow = r.removeFromTop (92); r.removeFromTop (12);
    auto left = wallRow.removeFromLeft (418); wallRow.removeFromLeft (16);
    for (int i = 0; i < tiles.size(); ++i) { tiles[i]->setBounds (left.removeFromLeft (98)); left.removeFromLeft (8); }
    for (int i = 0; i < stackKnobs.size(); ++i) stackKnobs[i]->setBounds (wallRow.withWidth (wallRow.getWidth() / 4).translated (i % 4 * wallRow.getWidth() / 4, 0));
    auto files = r.removeFromTop (68);
    for (int i = 0; i < slots.size(); ++i) slots[i]->setBounds (isAmp (i) ? files.withWidth (418) : files.withTrimmedLeft (434));
    r.removeFromTop (18);
    // strings and output | feedback | freeze, same columns as the rules drawn in paint()
    auto a = r.removeFromLeft (170); const int h = 112;
    { auto top = a.removeFromTop (h); input.setBounds (top.removeFromLeft (85)); sub.setBounds (top); level.setBounds (a.removeFromBottom (h).withSizeKeepingCentre (85, h)); }
    r.removeFromLeft (28);
    auto f = r.removeFromRight (180); r.removeFromRight (28);
    auto big = r.removeFromLeft (190);
    harmonic.setBounds (big.removeFromBottom (32)); big.removeFromBottom (6); feedback.setBounds (big);
    r.removeFromLeft (12);
    auto top = r.removeFromTop (h), bot = r.removeFromBottom (h);
    bloom.setBounds (top.removeFromLeft (top.getWidth() / 2)); decay.setBounds (top);
    howl.setBounds (bot.removeFromLeft (bot.getWidth() / 2)); distance.setBounds (bot);
    source.setBounds (f.removeFromBottom (32)); auto pair = f.removeFromTop (h);
    frzLevel.setBounds (pair.removeFromLeft (90)); frzFade.setBounds (pair);
}

void DronewallEditor::paint (Graphics& g)
{
    g.fillAll (paper);
    auto band = getLocalBounds().removeFromTop (bandH);
    g.setColour (ink); g.fillRect (band);
    // The wall: the last few seconds of output, standing on the bottom edge like a row of cabinets.
    const float bw = (float) getWidth() / (float) wall.size();
    for (size_t i = 0; i < wall.size(); ++i)
    {
        const auto k = ((size_t) wallPos + i) % wall.size();
        const float hgt = wall[k] * (float) (bandH - 66);
        g.setColour (wallHot[k] ? rust : Colour (0xff4a463e));
        g.fillRect ((float) i * bw, (float) bandH - hgt, bw - 1.0f, hgt);
    }
    g.setColour (paper); g.setFont (look.text (52, 2)); g.drawText ("DRONEWALL", band.withTrimmedLeft (24).withTrimmedTop (12).withHeight (52), Justification::topLeft);
    g.setFont (look.text (14)); g.drawText ("Powered by", site.getBounds().withHeight (16), Justification::centredLeft);
    draw (g, logo(), site.getBounds().toFloat().withTrimmedTop (19).withHeight (20));
    g.setFont (look.text (22, 1)); g.setColour (singing ? Colours::white : paper);
    g.drawText (readout, band.withTrimmedRight (24).withTrimmedTop (22).withHeight (28), Justification::topRight);
    g.setColour (ink.withAlpha (0.35f));
    const int y0 = input.getY(), y1 = freeze.getY() - 14;
    g.fillRect (sub.getRight() + 13, y0, 1, y1 - y0);
    g.fillRect (source.getX() - 15, y0, 1, y1 - y0);
}

static String noteName (float hz)
{
    if (hz < 15) return {};
    static const char* n[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int m = roundToInt (69.0f + 12.0f * std::log2 (hz / 440.0f));
    return String (n[(m % 12 + 12) % 12]) + String (m / 12 - 1);
}

void DronewallEditor::timerCallback()
{
    for (auto* x : slots) if (x->isVisible()) x->refresh();
    for (int i = 0; i < tiles.size(); ++i) tiles[i]->refresh (i == proc.selectedStack);
    auto& e = proc.engine;
    const float pk = e.outPeak.exchange (0.0f), fl = e.feedbackLevel.load();
    const float d = Decibels::gainToDecibels (pk, -60.0f);
    singing = fl > 0.25f && pk > 0.001f;
    wall[(size_t) wallPos] = jlimit (0.0f, 1.0f, (d + 60.0f) / 60.0f); wallHot[(size_t) wallPos] = singing;
    wallPos = (wallPos + 1) % (int) wall.size();
    const auto played = noteName (e.noteHz.load());
    readout = singing ? (played.isNotEmpty() ? played + "  feeds back as  " : String ("holding  ")) + noteName (e.feedbackHz.load())
                      : played.isNotEmpty() ? "hearing  " + played : String ("play something low");
    repaint (0, 0, getWidth(), bandH);
}

void DronewallEditor::choose (int slot)
{
    const auto cur = proc.slot (slot).path; const bool amp = isAmp (slot);
    const File start = cur.isNotEmpty() ? File (cur).getParentDirectory() : File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads");
    chooser = std::make_unique<FileChooser> (amp ? "Choose a NAM capture" : "Choose a cabinet IR", start, amp ? "*.nam" : "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, slot] (const FileChooser& fc)
    {
        const auto f = fc.getResult(); if (f != File()) proc.load (slot, f);
    });
}
int DronewallEditor::slotAt (Point<int> where, bool amp) const
{
    // Dropped on a cabinet of the wall: that stack. Anywhere else: the selected one.
    int stack = proc.selectedStack;
    for (int i = 0; i < tiles.size(); ++i) if (tiles[i]->getBounds().contains (where)) stack = i;
    return stack * 2 + (amp ? 0 : 1);
}
bool DronewallEditor::isInterestedInFileDrag (const StringArray& fs)
{
    for (auto& f : fs) if (File (f).hasFileExtension ("nam;wav;aif;aiff;flac")) return true;
    return false;
}
void DronewallEditor::filesDropped (const StringArray& fs, int x, int y)
{
    for (auto& path : fs)
    {
        const File f (path); const bool amp = f.hasFileExtension ("nam");
        if (! amp && ! f.hasFileExtension ("wav;aif;aiff;flac")) continue;
        const int slot = slotAt ({ x, y }, amp); proc.load (slot, f);
        if (auto* t = tiles[slot / 2]; t->onSelect) t->onSelect();
    }
}
