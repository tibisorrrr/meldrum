#include "PluginProcessor.h"

#include "MidiExporter.h"
#include "PluginEditor.h"

ForgeProcessor::ForgeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    outScratch.resize ((size_t) mdf::PlaybackEngine::kMaxBlockEvents);
    mdf::resetProject (project);
    mdf::generateAll (project);
    publishLocked();
}

bool ForgeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out.isDisabled();
}

void ForgeProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
}

void ForgeProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    audio.clear(); // this plugin makes no sound: it only sends MIDI
    midi.clear();

    mdf::HostInfo host;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            host.playing = pos->getIsPlaying();
            if (auto p = pos->getPpqPosition()) { host.hasPpq = true; host.ppq = *p; }
            if (auto b = pos->getBpm()) { host.hasBpm = true; host.bpm = *b; hostBpm.store (*b, std::memory_order_relaxed); }
            hostHasPosition.store (true, std::memory_order_relaxed);
        }
        else
            hostHasPosition.store (false, std::memory_order_relaxed);
    }

    const int n = engine.process (host, audio.getNumSamples(), outScratch.data(), (int) outScratch.size());
    for (int i = 0; i < n; ++i)
    {
        const auto& e = outScratch[(size_t) i];
        midi.addEvent (juce::MidiMessage ((int) e.status, (int) e.d1, (int) e.d2), juce::jlimit (0, juce::jmax (0, audio.getNumSamples() - 1), e.sample));
    }
}

juce::AudioProcessorEditor* ForgeProcessor::createEditor() { return new ForgeEditor (*this); }

// ------------------------------------------------------------------------------------------
void ForgeProcessor::publishLocked()
{
    // called with the lock held (or from the constructor)
    mdf::FlattenWhat what = mdf::FlattenWhat::Both;
    if (project.mode == 0) what = mdf::FlattenWhat::MelodyOnly;
    else if (project.mode == 1) what = mdf::FlattenWhat::DrumsOnly;
    engine.publish (mdf::flattenPattern (project.pattern, project.settings, mdf::effectiveDrumSeed (project), what));
    revision.fetch_add (1);
}

void ForgeProcessor::edit (const std::function<void (mdf::Project&)>& fn, bool undoable)
{
    const juce::ScopedLock sl (lock);
    if (undoable)
    {
        undoStack.push_back (project);
        if (undoStack.size() > 60) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
    fn (project);
    publishLocked();
}

mdf::Project ForgeProcessor::snapshot() const
{
    const juce::ScopedLock sl (lock);
    return project;
}

void ForgeProcessor::replaceProject (const mdf::Project& p)
{
    edit ([&] (mdf::Project& q) { q = p; }, true);
}

bool ForgeProcessor::undo()
{
    const juce::ScopedLock sl (lock);
    if (undoStack.empty()) return false;
    redoStack.push_back (project);
    project = undoStack.back();
    undoStack.pop_back();
    publishLocked();
    return true;
}

bool ForgeProcessor::redo()
{
    const juce::ScopedLock sl (lock);
    if (redoStack.empty()) return false;
    undoStack.push_back (project);
    project = redoStack.back();
    redoStack.pop_back();
    publishLocked();
    return true;
}

bool ForgeProcessor::canUndo() const { const juce::ScopedLock sl (lock); return ! undoStack.empty(); }
bool ForgeProcessor::canRedo() const { const juce::ScopedLock sl (lock); return ! redoStack.empty(); }

double ForgeProcessor::currentBpm() const
{
    const double b = hostBpm.load();
    if (b > 20.0 && b < 400.0) return b;
    const juce::ScopedLock sl (lock);
    return (double) project.settings.tempoFallback;
}

uint32_t ForgeProcessor::newEntropy()
{
    return (uint32_t) juce::Random::getSystemRandom().nextInt64();
}

juce::String ForgeProcessor::exportToFile (const juce::File& f, int kind)
{
    const auto p = snapshot();
    const auto k = kind == 0 ? mdf::ExportKind::Melody : kind == 1 ? mdf::ExportKind::Drums : mdf::ExportKind::Combined;
    if (kind == 0 && p.pattern.melody.empty())
        return "The melody is empty. Generate a melody first.";
    const auto bytes = mdf::buildMidiFile (p, k, currentBpm());
    if (bytes.empty())
        return "Could not build the MIDI file.";
    if (! f.getParentDirectory().createDirectory())
        return "Could not create the folder " + f.getParentDirectory().getFullPathName();
    if (! f.replaceWithData (bytes.data(), bytes.size()))
        return "Could not write " + f.getFullPathName() + ". Check that the folder is writable.";
    return {};
}

// ------------------------------------------------------------------------------------------
void ForgeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    const auto text = mdf::serializeProject (snapshot());
    dest.append (text.data(), text.size());
}

void ForgeProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size <= 0) return;
    const std::string text ((const char*) data, (size_t) size);
    mdf::Project p;
    std::string err;
    if (! mdf::deserializeProject (text, p, err))
        return; // damaged state: keep what we have
    edit ([&] (mdf::Project& q) { q = p; }, false);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ForgeProcessor(); }
