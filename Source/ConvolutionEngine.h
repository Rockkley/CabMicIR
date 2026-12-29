#pragma once

#include <juce_dsp/juce_dsp.h>
#include "BlendModel.h"
#include "FractionalDelay.h"
#include "IrData.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace cabmicir
{
/** Eight fixed IR slots, each with its own convolver.

    Threading: the audio thread never locks, waits, allocates or frees. A new IR is
    turned into a fully prepared "voice" on the calling thread, handed over through
    an atomic pointer, crossfaded in, and handed back through another one to be
    deleted off the audio thread.

    prepare(), setImpulse() and collectGarbage() must be serialised by the caller;
    prepare() additionally requires that process() is not running. */
class ConvolutionEngine
{
public:
    static constexpr std::size_t maximumSlots = RadialMixer::maximumIRs;

    ConvolutionEngine();
    ~ConvolutionEngine();
    ConvolutionEngine (const ConvolutionEngine&) = delete;
    ConvolutionEngine& operator= (const ConvolutionEngine&) = delete;

    // Control side
    void prepare (double sampleRate, int maximumBlockSize, int channels);
    void setImpulse (std::size_t slot, IrPtr impulse);   // nullptr empties the slot
    void collectGarbage() noexcept;

    /** Any thread: clear all tails at the start of the next block. */
    void requestReset() noexcept { resetRequested.store (true); }

    // Audio side
    /** Accepts pending voices; returns a bit mask of the occupied slots. */
    std::uint8_t beginBlock() noexcept;
    double onsetSeconds (std::size_t slot) const noexcept;
    bool isFadingOut() const noexcept;
    /** Overwrites wet with the sum of all slots. numSamples <= maximumBlockSize. */
    void process (const juce::AudioBuffer<float>& input, int startSample, int numSamples,
                  const BlendMix& mix, juce::AudioBuffer<float>& wet) noexcept;

    float getSlotLevel (std::size_t slot) const noexcept;

    /** Stereo balance gains; centre leaves both channels unchanged. */
    static std::array<float, 2> stereoBalanceGains (float pan) noexcept;

private:
    struct Voice;
    struct Slot;

    std::unique_ptr<Voice> makeVoice (IrPtr impulse);
    void processSlot (Slot&, const juce::AudioBuffer<float>&, int, int, const SlotMix&,
                      juce::AudioBuffer<float>&) noexcept;
    void applyReset() noexcept;

    // All convolvers share one JUCE loader queue, which allows a single producer at a
    // time. The control side holds queueBusy while loading; the audio side only tries.
    juce::dsp::ConvolutionMessageQueue queue;
    std::atomic_flag queueBusy = ATOMIC_FLAG_INIT;

    std::array<std::unique_ptr<Slot>, maximumSlots> slots;
    std::array<IrPtr, maximumSlots> impulses;            // control side
    juce::AudioBuffer<float> currentScratch, previousScratch;
    std::atomic<bool> resetRequested { false };
    double currentSampleRate = 44100.0;
    int preparedChannels = 2, preparedBlockSize = 512;
    double smoothing = 1.0;
    float voiceFadeStep = 1.0f;
    bool prepared = false;
    bool primed = false;                                 // false until the first block after prepare
};
} // namespace cabmicir
