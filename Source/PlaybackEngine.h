#pragma once
// Real-time safe MIDI scheduler.
//
// Threading model (documented here because the audio thread must never block):
//  * The UI thread builds a PlayPattern (flattened, sorted events) and calls publish().
//  * publish() copies it into one of three preallocated slots and hands the slot over with a
//    single atomic exchange (classic triple buffer). No locks, no allocation on the audio thread.
//  * The audio thread calls process() once per block. It picks up the newest slot at the start of the
//    block, so a pattern replacement can never leave a dangling reference.
//  * Sounding notes are tracked in a fixed table, so note-offs survive pattern changes, seeks and stops.
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>

#include "PatternData.h"

namespace mdf
{
struct HostInfo
{
    bool playing = false;
    bool hasPpq = false;
    double ppq = 0.0;
    bool hasBpm = false;
    double bpm = 120.0;
};

struct MidiOut
{
    int sample = 0;
    uint8_t status = 0, d1 = 0, d2 = 0;
};

enum class FlattenWhat { Both, MelodyOnly, DrumsOnly };

// Turns the editable pattern into playable events (applies swing, humanize offsets, mute/solo, channels)
PlayPattern flattenPattern (const Pattern& pat, const Settings& settings, uint32_t seed, FlattenWhat what = FlattenWhat::Both);
// true if an event with this probability plays in playback cycle 'cycle'
bool eventPlays (uint32_t seed, uint32_t key, int tick, int64_t cycle, int prob);
int swingTick (int tick, float swing);

class PlaybackEngine
{
public:
    static constexpr int kMaxPending = 512;
    static constexpr int kMaxBlockEvents = 4096;

    PlaybackEngine();
    void prepare (double sampleRate);

    // UI thread (serialised internally)
    void publish (const PlayPattern& pp);

    // audio thread. Writes at most 'capacity' events (sorted by sample, note-offs first). Returns the count.
    int process (const HostInfo& host, int numSamples, MidiOut* out, int capacity);

    // audio thread: note-offs for everything still sounding (call when the plugin is reset)
    int flushAll (MidiOut* out, int capacity);

    // status for the UI (written by the audio thread)
    std::atomic<double> lastPpq { 0.0 };
    std::atomic<bool> usingInternalClock { false };
    std::atomic<bool> transportPlaying { false };
    std::atomic<int> droppedEvents { 0 };
    std::atomic<int> sounding { 0 };

private:
    struct Pending
    {
        double offTick = 0;
        uint8_t channel = 0, note = 0;
        bool used = false;
    };
    struct Cand
    {
        int sample;
        int order; // 0 = note off, 1 = note on
        uint8_t status, d1, d2;
    };

    void addPending (double offTick, uint8_t ch, uint8_t note);
    void releaseNote (uint8_t ch, uint8_t note);

    double sr = 44100.0;
    std::array<PlayPattern, 3> slots;
    std::atomic<int> ready { 1 };
    int writeIdx = 0, readIdx = 2;
    std::mutex publishMutex;

    std::array<Pending, kMaxPending> pending {};
    std::array<Cand, kMaxBlockEvents> cands {};
    std::array<std::array<int, 128>, 16> soundCount {}; // how many note-ons are active per channel/note

    bool wasPlaying = false;
    double expectedPpq = 0.0;
    double internalPpq = 0.0;
    double lastEndTick = 0.0;
};
} // namespace mdf
