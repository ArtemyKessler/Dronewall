#include "Processor.h"
using namespace juce;

File ToneInfo::image() const { return t3k::Client::modelCacheDirectory().getChildFile ("images").getChildFile (String (toneId) + ".png"); }
void ToneInfo::write (ValueTree& t, const String& p) const
{
    for (auto* k : { "ToneId", "ModelId", "Index", "Count", "Title", "Model", "Creator", "Gear", "Format", "Url" }) t.removeProperty (p + k, nullptr);
    if (! valid()) return;
    t.setProperty (p + "ToneId", toneId, nullptr); t.setProperty (p + "ModelId", modelId, nullptr);
    t.setProperty (p + "Index", index, nullptr); t.setProperty (p + "Count", count, nullptr);
    t.setProperty (p + "Title", title, nullptr); t.setProperty (p + "Model", model, nullptr); t.setProperty (p + "Creator", creator, nullptr);
    t.setProperty (p + "Gear", gear, nullptr); t.setProperty (p + "Format", format, nullptr); t.setProperty (p + "Url", url, nullptr);
}
ToneInfo ToneInfo::read (const ValueTree& t, const String& p)
{
    ToneInfo i; auto s = [&] (const char* k) { return t.getProperty (p + k).toString(); };
    i.toneId = t.getProperty (p + "ToneId", 0); i.modelId = t.getProperty (p + "ModelId", 0);
    i.index = t.getProperty (p + "Index", 0); i.count = t.getProperty (p + "Count", 0);
    i.title = s ("Title"); i.model = s ("Model"); i.creator = s ("Creator"); i.gear = s ("Gear"); i.format = s ("Format"); i.url = s ("Url");
    return i;
}

t3k::Client& ToneBrowser::client() { if (! shared) shared.emplace(); return **shared; }
bool ToneBrowser::signedIn() { return client().isConnected(); }
void ToneBrowser::signOut() { client().clearTokens(); }

void ToneBrowser::done (int slot, const String& problem) { phase = idle; text[slot] = problem; }

void ToneBrowser::cancel()
{
    if (flow) { auto f = std::move (flow); f->cancel(); }
    scope.reset();           // drops a download still on its way
    if (phase != idle) done (forSlot);
}

void ToneBrowser::browse (int slot) { startFlow (slot, t3k::FlowRequest::Kind::selectTone, 0, 0); }

void ToneBrowser::startFlow (int slot, t3k::FlowRequest::Kind kind, int toneId, int modelId)
{
    cancel(); client();
    t3k::FlowRequest rq; rq.kind = kind;
    if (toneId > 0) rq.toneId = String (toneId);
    rq.catalog.gears = isAmp (slot) ? "amp_amp-cab" : "cab";
    rq.catalog.format = isAmp (slot) ? t3k::format::nam : t3k::format::ir;
    rq.catalog.preview = true;
    phase = inBrowser; forSlot = slot; text[slot] = "Continue in your browser";
    flow = std::make_unique<t3k::BrowserAuthFlow>();
    flow->start (rq, scope.wrap ([this, slot, modelId] (t3k::FlowResult r)
    {
        // This runs inside the flow, so let it return before it is destroyed.
        MessageManager::callAsync ([f = std::shared_ptr<t3k::AuthFlow> (flow.release())] {});
        if (r.canceled())                 done (slot);
        else if (! r.connected())         done (slot, r.error == "access_denied" ? "Sign-in was declined" : "Sign-in failed: " + r.error);
        else if (r.toneId.isEmpty())      done (slot, "No tone was picked");
        else                              fetch (slot, r.toneId.getIntValue(), modelId, false);
    }));
}

void ToneBrowser::load (int slot, int toneId, int modelId)
{
    cancel();
    if (signedIn()) fetch (slot, toneId, modelId, true);
    else startFlow (slot, t3k::FlowRequest::Kind::loadTone, toneId, modelId);
}

void ToneBrowser::fetch (int slot, int toneId, int modelId, bool mayAsk)
{
    phase = loading; forSlot = slot; text[slot] = "Loading from TONE3000";
    client().getToneWithModels (toneId, scope.wrap ([=, this] (t3k::Result<t3k::ToneWithModels> r)
    {
        if (r.ok()) { use (slot, *r, modelId); return; }
        // Gone, private or signed out: TONE3000's own page sorts it out and can offer a replacement.
        const int s = r.error.status;
        if (mayAsk && (s == 401 || s == 403 || s == 404)) startFlow (slot, t3k::FlowRequest::Kind::loadTone, toneId, modelId);
        else done (slot, r.error.userMessage ("Loading the tone"));
    }));
}

void ToneBrowser::use (int slot, const t3k::ToneWithModels& t, int modelId)
{
    if (t.tone.format != (isAmp (slot) ? t3k::format::nam : t3k::format::ir)) return done (slot, isAmp (slot) ? "That is not a NAM capture" : "That is not a cabinet IR");
    if (t.models.isEmpty()) return done (slot, "No files this plugin can load in that pack");
    int k = 0; for (int i = 0; i < t.models.size(); ++i) if (t.models[i].id == modelId) k = i;
    const auto m = t.models[k];
    ToneInfo info;
    info.toneId = t.tone.id; info.modelId = m.id; info.index = k + 1; info.count = t.models.size();
    info.title = t.tone.title; info.model = m.name; info.creator = t.tone.user.creatorName();
    info.gear = t.tone.gear; info.format = t.tone.format;
    info.url = t.tone.url.startsWith ("https://") ? t.tone.url : "https://www.tone3000.com/tones/" + String (t.tone.id);

    if (! t.tone.images.isEmpty() && ! info.image().existsAsFile())
        client().fetch (URL (t.tone.images[0]), [f = info.image()] (t3k::HttpResponse r)
        {
            if (! r.ok()) return;
            auto img = ImageFileFormat::loadFrom (r.body.getData(), r.body.getSize());
            if (! img.isValid()) return;
            const int side = jmin (img.getWidth(), img.getHeight());
            img = img.getClippedImage ({ (img.getWidth() - side) / 2, (img.getHeight() - side) / 2, side, side }).rescaled (128, 128, Graphics::highResamplingQuality);
            f.getParentDirectory().createDirectory();
            TemporaryFile tmp (f);
            { FileOutputStream o (tmp.getFile()); if (! o.openedOk() || ! PNGImageFormat().writeImageToStream (img, o)) return; }
            tmp.overwriteTargetFileWithTemporary();
        });

    client().downloadModelFile (m, scope.wrap ([=, this] (t3k::Result<File> r)
    {
        if (! r.ok()) return done (slot, r.error.userMessage ("Download"));
        if (isAmp (slot))
        {
            proc.load (slot, *r, info);
            // A capture made with a cabinet must not go through a second one.
            if (auto* c = proc.state.getParameter (DronewallProcessor::cabId (slot / 2))) c->setValueNotifyingHost (info.gear == "amp-cab" || info.gear == "full-rig" ? 0.0f : 1.0f);
        }
        else proc.load (slot, *r, info);
        if (proc.slot (slot).error.isNotEmpty()) r->deleteFile(); // a broken download must not stay in the cache
        done (slot);
    }));
}

void ToneBrowser::listModels (int slot, std::function<void (Array<t3k::Model>)> cb)
{
    client().listModels (proc.slot (slot).tone.toneId, scope.wrap ([this, slot, cb] (t3k::Result<Array<t3k::Model>> r)
    {
        if (r.ok()) cb (*r); else text[slot] = r.error.userMessage ("Listing the pack");
    }));
}
