#pragma once
#include "AuthFlow.h"
#include "Engine.h"
#include <optional>
class DronewallProcessor;

/** Slots are numbered 0..7: amp and cabinet of the first stack, then of the second, and so on. */
inline bool isAmp (int slot) { return slot % 2 == 0; }

/** What the plugin remembers about a tone that came from TONE3000. */
struct ToneInfo
{
    int toneId = 0, modelId = 0, index = 0, count = 0;
    juce::String title, model, creator, gear, format, url;
    bool valid() const { return toneId > 0; }
    juce::File image() const;
    void write (juce::ValueTree&, const juce::String& prefix) const;
    static ToneInfo read (const juce::ValueTree&, const juce::String& prefix);
};

/** TONE3000 for the amp and cabinet slots: sign-in and picking happen in the user's browser. Message thread only.
    Lives in the processor, so closing the plugin window while the browser is open loses nothing. */
class ToneBrowser
{
public:
    explicit ToneBrowser (DronewallProcessor& p) : proc (p) {}
    void browse (int slot);
    void load (int slot, int toneId, int modelId = 0);
    void cancel();
    void signOut();
    bool signedIn();
    void listModels (int slot, std::function<void (juce::Array<t3k::Model>)>);

    bool busy (int slot) const { return phase != idle && forSlot == slot; }
    bool anyBusy() const { return phase != idle; }
    /** Progress or the last problem for a slot; empty when there is nothing to say. */
    juce::String message (int slot) const { return text[slot]; }
    void clearMessage (int slot) { text[slot].clear(); }
private:
    enum Phase { idle, inBrowser, loading };
    t3k::Client& client();
    void startFlow (int slot, t3k::FlowRequest::Kind, int toneId, int modelId);
    void fetch (int slot, int toneId, int modelId, bool mayAsk);
    void use (int slot, const t3k::ToneWithModels&, int modelId);
    void done (int slot, const juce::String& problem = {});
    DronewallProcessor& proc;
    std::optional<juce::SharedResourcePointer<t3k::Client>> shared; // made on first use, not during a plugin scan
    std::unique_ptr<t3k::AuthFlow> flow;
    Phase phase = idle; int forSlot = 0;
    juce::String text[dw::kStacks * 2];
    t3k::AsyncScope scope;
};
