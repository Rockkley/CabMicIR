#include "ConvolutionEngine.h"
#include "SlotFilter.h"
#include <algorithm>
#include <cmath>
#include <thread>

namespace cabmicir
{
struct ConvolutionEngine::Voice
{
    std::unique_ptr<juce::dsp::Convolution> convolver;   // null: an empty slot
    IrPtr impulse;
};

namespace
{
// double: float one-pole smoothers stall short of their target (about 1e-4 relative).
struct MixState
{
    double weight = 0.0, volume = 1.0, phase = 1.0, pan = 0.0;
    double lowPassHz = 20000.0, highPassHz = 0.0;
};

MixState toState (const SlotMix& m) noexcept
{
    return { m.weight, m.volume, m.phase, m.pan,
             juce::jlimit (500.0f, 20000.0f, m.lowPassHz), juce::jlimit (0.0f, 2000.0f, m.highPassHz) };
}

/** One exponential smoothing step. Returns true once the value has arrived. */
bool approach (double& value, double target, double coefficient) noexcept
{
    if (juce::exactlyEqual (value, target)) return true;
    value += (target - value) * coefficient;
    if (std::abs (target - value) <= std::max (1.0e-7, 1.0e-6 * std::abs (target)))
        value = target;
    return juce::exactlyEqual (value, target);
}

struct Coefficients
{
    float lowPass = 1.0f, highPass = 1.0f;
    bool highPassActive = false;
    std::array<float, 2> gain { 1.0f, 1.0f };
};

Coefficients makeCoefficients (const MixState& s, double sampleRate, int channels) noexcept
{
    Coefficients c;
    c.lowPass = lowPassAlpha (static_cast<float> (s.lowPassHz), sampleRate);
    c.highPassActive = s.highPassHz > highPassOffHz;
    if (c.highPassActive) c.highPass = highPassAlpha (static_cast<float> (s.highPassHz), sampleRate);
    const auto pan = channels > 1 ? ConvolutionEngine::stereoBalanceGains (static_cast<float> (s.pan))
                                  : std::array<float, 2> { 1.0f, 1.0f };
    const auto level = static_cast<float> (s.weight * s.phase * s.volume);
    c.gain = { pan[0] * level, pan[1] * level };
    return c;
}
}

struct ConvolutionEngine::Slot
{
    ~Slot() { delete current; delete previous; delete pending.load(); delete retired.load(); }

    std::atomic<Voice*> pending { nullptr }, retired { nullptr };
    Voice* current = nullptr;                            // audio side
    Voice* previous = nullptr;                           // audio side, fading out
    float fade = 1.0f;
    bool snap = true;
    FractionalDelay delay;
    MixState state;
    std::array<float, 2> lowPass {}, highPassIn {}, highPassOut {};
    std::atomic<float> level { 0.0f };

    bool occupied() const noexcept { return current != nullptr && current->convolver != nullptr; }
    bool fadingOut() const noexcept { return previous != nullptr && previous->convolver != nullptr && fade < 1.0f; }

    void clearTails() noexcept
    {
        delay.reset();
        lowPass = {}; highPassIn = {}; highPassOut = {};
    }
};

ConvolutionEngine::ConvolutionEngine()
{
    for (auto& slot : slots) slot = std::make_unique<Slot>();
}

ConvolutionEngine::~ConvolutionEngine() = default;

std::unique_ptr<ConvolutionEngine::Voice> ConvolutionEngine::makeVoice (IrPtr impulse)
{
    auto voice = std::make_unique<Voice>();
    if (impulse == nullptr)
        return voice;

    while (queueBusy.test_and_set (std::memory_order_acquire))
        std::this_thread::yield();

    // Measured: from about a third of a second, a non-uniform partitioning costs far less
    // CPU at small block sizes (same output, still zero latency). Cab IRs stay uniform.
    const auto length = impulse->audio.getNumSamples() * currentSampleRate / impulse->sampleRate;
    voice->convolver = length > 16384.0
        ? std::make_unique<juce::dsp::Convolution> (juce::dsp::Convolution::NonUniform { 2048 }, queue)
        : std::make_unique<juce::dsp::Convolution> (queue);
    juce::AudioBuffer<float> copy (impulse->audio);
    const auto stereo = copy.getNumChannels() == 2 ? juce::dsp::Convolution::Stereo::yes
                                                   : juce::dsp::Convolution::Stereo::no;
    // Loading before prepare() makes the IR active from the very first sample.
    voice->convolver->loadImpulseResponse (std::move (copy), impulse->sampleRate, stereo,
                                           juce::dsp::Convolution::Trim::no,
                                           juce::dsp::Convolution::Normalise::no);
    voice->convolver->prepare ({ currentSampleRate, static_cast<juce::uint32> (preparedBlockSize),
                                 static_cast<juce::uint32> (preparedChannels) });
    voice->impulse = std::move (impulse);

    queueBusy.clear (std::memory_order_release);
    return voice;
}

void ConvolutionEngine::prepare (double sampleRate, int maximumBlockSize, int channels)
{
    currentSampleRate = std::max (1.0, sampleRate);
    preparedBlockSize = std::max (1, maximumBlockSize);
    preparedChannels = juce::jlimit (1, 2, channels);
    smoothing = 1.0 - std::exp (-1.0 / std::max (1.0, currentSampleRate * 0.05));
    voiceFadeStep = static_cast<float> (1.0 / std::max (1.0, currentSampleRate * 0.05));
    currentScratch.setSize (preparedChannels, preparedBlockSize);
    previousScratch.setSize (preparedChannels, preparedBlockSize);
    prepared = true;
    primed = false;
    resetRequested.store (false);

    for (std::size_t i = 0; i < maximumSlots; ++i)
    {
        auto& slot = *slots[i];
        delete slot.previous;                  slot.previous = nullptr;
        delete slot.pending.exchange (nullptr);
        delete slot.retired.exchange (nullptr);
        delete slot.current;                   slot.current = makeVoice (impulses[i]).release();
        slot.fade = 1.0f;
        slot.snap = true;
        slot.delay.prepare (currentSampleRate, preparedChannels,
                            maximumDistanceDelayMs + maximumAlignmentDelayMs, 20.0);
        slot.clearTails();
        slot.level.store (0.0f);
    }
}

void ConvolutionEngine::setImpulse (std::size_t index, IrPtr impulse)
{
    if (index >= maximumSlots) return;
    impulses[index] = impulse;
    if (! prepared) return;

    auto voice = makeVoice (std::move (impulse));
    collectGarbage();
    delete slots[index]->pending.exchange (voice.release());   // replaces a voice never picked up
}

void ConvolutionEngine::collectGarbage() noexcept
{
    for (auto& slot : slots)
        delete slot->retired.exchange (nullptr);
}

void ConvolutionEngine::applyReset() noexcept
{
    if (queueBusy.test_and_set (std::memory_order_acquire))
        return;                                               // try again next block

    resetRequested.store (false);
    for (auto& slot : slots)
    {
        if (slot->occupied()) slot->current->convolver->reset();
        slot->fade = 1.0f;
        slot->snap = true;
        slot->clearTails();
    }
    queueBusy.clear (std::memory_order_release);
}

std::uint8_t ConvolutionEngine::beginBlock() noexcept
{
    if (resetRequested.load())
        applyReset();

    std::uint8_t mask = 0;
    for (std::size_t i = 0; i < maximumSlots; ++i)
    {
        auto& slot = *slots[i];

        if (slot.previous != nullptr && slot.fade >= 1.0f && slot.retired.load() == nullptr)
        {
            slot.retired.store (slot.previous);
            slot.previous = nullptr;
        }

        if (slot.previous == nullptr)
            if (auto* next = slot.pending.exchange (nullptr))
            {
                const auto wasOccupied = slot.occupied();
                slot.previous = slot.current;
                slot.current = next;
                slot.fade = primed ? 0.0f : 1.0f;
                if (! wasOccupied)
                {
                    // Nothing was playing here, so start at the target settings.
                    slot.snap = true;
                    slot.clearTails();
                }
            }

        if (slot.occupied())
            mask = static_cast<std::uint8_t> (mask | (1u << i));
    }
    return mask;
}

double ConvolutionEngine::onsetSeconds (std::size_t index) const noexcept
{
    const auto& slot = *slots[index];
    return slot.occupied() ? slot.current->impulse->onsetSeconds : 0.0;
}

bool ConvolutionEngine::isFadingOut() const noexcept
{
    return std::any_of (slots.begin(), slots.end(), [] (const auto& slot) { return slot->fadingOut(); });
}

void ConvolutionEngine::process (const juce::AudioBuffer<float>& input, int startSample, int numSamples,
                                 const BlendMix& mix, juce::AudioBuffer<float>& wet) noexcept
{
    wet.clear (0, numSamples);
    for (std::size_t i = 0; i < maximumSlots; ++i)
        processSlot (*slots[i], input, startSample, numSamples, mix[i], wet);
    primed = true;
}

void ConvolutionEngine::processSlot (Slot& slot, const juce::AudioBuffer<float>& input, int startSample,
                                     int numSamples, const SlotMix& mix,
                                     juce::AudioBuffer<float>& wet) noexcept
{
    const auto occupied = slot.occupied();
    const auto fadingOut = slot.fadingOut();

    if (! occupied && ! fadingOut)
    {
        slot.fade = 1.0f;
        slot.level.store (0.0f, std::memory_order_relaxed);
        return;
    }

    const auto channels = preparedChannels;
    const auto convolve = [&] (Voice& voice, juce::AudioBuffer<float>& scratch)
    {
        for (int ch = 0; ch < channels; ++ch)
            scratch.copyFrom (ch, 0, input, ch, startSample, numSamples);
        juce::dsp::AudioBlock<float> block (scratch);
        auto active = block.getSubBlock (0, static_cast<std::size_t> (numSamples));
        voice.convolver->process (juce::dsp::ProcessContextReplacing<float> (active));
    };

    if (occupied) convolve (*slot.current, currentScratch);
    else          currentScratch.clear (0, numSamples);

    if (slot.fade < 1.0f)
    {
        if (fadingOut) convolve (*slot.previous, previousScratch);
        else           previousScratch.clear (0, numSamples);

        auto fade = slot.fade;
        for (int s = 0; s < numSamples; ++s)
        {
            fade = std::min (1.0f, fade + voiceFadeStep);
            for (int ch = 0; ch < channels; ++ch)
            {
                const auto from = previousScratch.getSample (ch, s);
                currentScratch.setSample (ch, s, from + (currentScratch.getSample (ch, s) - from) * fade);
            }
        }
        slot.fade = fade;
    }

    // An emptied slot keeps its last settings while the old voice fades away.
    const auto target = occupied ? toState (mix) : slot.state;
    if (occupied)
    {
        slot.delay.setGain (mix.gain);
        slot.delay.setDelayMs (mix.delayMs);
    }
    if (slot.snap)
    {
        slot.state = target;
        slot.delay.snapToTarget();
        slot.snap = false;
    }
    slot.delay.process (currentScratch, numSamples);

    auto coefficients = makeCoefficients (slot.state, currentSampleRate, channels);
    auto settled = false;
    double energy = 0.0;

    for (int s = 0; s < numSamples; ++s)
    {
        if (! settled)
        {
            auto& v = slot.state;
            bool done = approach (v.weight, target.weight, smoothing);
            done &= approach (v.volume, target.volume, smoothing);
            done &= approach (v.phase, target.phase, smoothing);
            done &= approach (v.pan, target.pan, smoothing);
            done &= approach (v.lowPassHz, target.lowPassHz, smoothing);
            done &= approach (v.highPassHz, target.highPassHz, smoothing);
            coefficients = makeCoefficients (v, currentSampleRate, channels);
            settled = done;                  // from here on nothing is recalculated
        }

        for (int ch = 0; ch < channels; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            const auto sample = currentScratch.getSample (ch, s);
            const auto highPassed = coefficients.highPassActive
                ? coefficients.highPass * (slot.highPassOut[c] + sample - slot.highPassIn[c]) : sample;
            slot.highPassIn[c] = sample;
            slot.highPassOut[c] = highPassed;
            slot.lowPass[c] = coefficients.lowPass >= 1.0f
                ? highPassed : slot.lowPass[c] + coefficients.lowPass * (highPassed - slot.lowPass[c]);

            const auto contribution = slot.lowPass[c] * coefficients.gain[c];
            wet.addSample (ch, s, contribution);
            energy += static_cast<double> (contribution) * contribution;
        }
    }

    // Published once per block and never pre-zeroed, so the UI cannot catch a false zero.
    const auto rms = static_cast<float> (std::sqrt (energy / (static_cast<double> (numSamples) * channels)));
    slot.level.store (rms > 1.0e-6f
        ? juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (rms) + 48.0f) / 48.0f) : 0.0f,
        std::memory_order_relaxed);
}

float ConvolutionEngine::getSlotLevel (std::size_t index) const noexcept
{
    return index < maximumSlots ? slots[index]->level.load (std::memory_order_relaxed) : 0.0f;
}

std::array<float, 2> ConvolutionEngine::stereoBalanceGains (float pan) noexcept
{
    const auto position = juce::jlimit (-1.0f, 1.0f, std::isfinite (pan) ? pan : 0.0f);
    const auto left = position > 0.0f
        ? std::cos (position * juce::MathConstants<float>::halfPi) : 1.0f;
    const auto right = position < 0.0f
        ? std::cos (-position * juce::MathConstants<float>::halfPi) : 1.0f;
    return { left, right };
}
} // namespace cabmicir
