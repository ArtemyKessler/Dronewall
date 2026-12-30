#pragma once
#include "Processor.h"

class DwLook : public juce::LookAndFeel_V4
{
public:
    DwLook();
    juce::Font text (float h, int weight = 0) const; // 0 regular, 1 semibold, 2 black
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return text (17, 1); }
    juce::Font getPopupMenuFont() override { return text (17); }
    juce::Font getLabelFont (juce::Label&) override { return text (17, 1); }
private:
    juce::Typeface::Ptr faces[3];
};

class Knob : public juce::Component
{
public:
    Knob (DronewallProcessor&, const juce::String& id, const juce::String& name, DwLook&, bool big = false);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    DwLook& look; juce::String name; bool big;
    juce::Slider slider;
    juce::AudioProcessorValueTreeState::SliderAttachment att;
};

class FileSlot : public juce::Component
{
public:
    FileSlot (DronewallProcessor&, DwLook&, int slot);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    std::function<void()> onOpen;
    /** Runs the action at once when signed in, otherwise after the splash. */
    std::function<void (std::function<void()>)> withAccount;
private:
    struct BrowseButton : juce::Button
    {
        BrowseButton (DwLook& l) : Button ("Browse TONE3000"), look (l) {}
        void paintButton (juce::Graphics&, bool, bool) override;
        DwLook& look; bool cancels = false;
    };
    void menu();
    void models();
    DronewallProcessor& proc; DwLook& look; const int slot; const bool amp, copies; const juce::String cabId;
    BrowseButton button;
    DronewallProcessor::Slot shown; juce::String message; bool cabOn = true; juce::Image image;
};

/** Shown once before the first sign-in: what TONE3000 is and what is about to happen. */
class Splash : public juce::Component
{
public:
    explicit Splash (DwLook&);
    void ask (std::function<void()> go) { onGo = std::move (go); setVisible (true); toFront (true); }
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
private:
    juce::Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (500, 290); }
    struct Flat : juce::Button { Flat (const juce::String& t, DwLook& l, bool m) : Button (t), look (l), main (m) {} void paintButton (juce::Graphics&, bool, bool) override; DwLook& look; bool main; };
    DwLook& look; Flat go, no; std::function<void()> onGo;
};

/** One cabinet of the wall. Click to select it; an empty place adds a stack. */
class StackTile : public juce::Component
{
public:
    StackTile (DronewallProcessor&, DwLook&, int stack);
    void refresh (bool selected);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    std::function<void()> onSelect, onRemove;
private:
    juce::Rectangle<int> removeArea() const { return getLocalBounds().removeFromTop (26).removeFromRight (26); }
    DronewallProcessor& proc; DwLook& look; const int stack; bool selected = false, on = false; juce::String name;
};

class FreezeBar : public juce::Button
{
public:
    explicit FreezeBar (DwLook& l) : Button ("Freeze"), look (l) { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool, bool) override;
private:
    DwLook& look;
};

class DronewallEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit DronewallEditor (DronewallProcessor&);
    ~DronewallEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void testTick() { timerCallback(); }
    void testSelect (int i) { select (i); }
    void testSplash() { splash.ask ([] {}); }
private:
    void timerCallback() override;
    void choose (int slot);
    void select (int stack);
    int slotAt (juce::Point<int>, bool amp) const;
    DronewallProcessor& proc;
    DwLook look;
    juce::OwnedArray<FileSlot> slots; juce::OwnedArray<StackTile> tiles; juce::OwnedArray<Knob> stackKnobs;
    Knob input, sub, level, feedback, bloom, decay, howl, distance, frzLevel, frzFade;
    juce::ComboBox harmonic, source;
    FreezeBar freeze;
    juce::HyperlinkButton site { {}, juce::URL ("https://www.tone3000.com") };
    Splash splash;
    juce::AudioProcessorValueTreeState::ComboBoxAttachment harmonicAtt, sourceAtt;
    juce::AudioProcessorValueTreeState::ButtonAttachment freezeAtt;
    std::unique_ptr<juce::FileChooser> chooser;
    std::array<float, 172> wall {}; std::array<bool, 172> wallHot {}; int wallPos = 0;
    juce::String readout; bool singing = false;
};
