#pragma once

#include "../IrData.h"
#include "../PhaseAlignmentAnalyzer.h"
#include <condition_variable>
#include <optional>
#include <thread>

namespace cabmicir
{
/** Runs the response curve and phase search on a background thread. Only the newest
    request is kept; the editor polls for the result. */
class AnalysisWorker
{
public:
    struct Job
    {
        BlendControls controls;
        std::array<IrPtr, RadialMixer::maximumIRs> impulses;
        double sampleRate = 48000.0;
        double toleranceDegrees = 35.0;
        int selectedSlot = -1;
    };

    struct Result
    {
        std::vector<float> magnitudeDb, selectedDb;   // the whole blend, one IR alone
        int selectedSlot = -1;
        std::array<PhaseAlignmentAnalyzer::Point, PhaseAlignmentAnalyzer::maximumPoints> points {};
        std::size_t pointCount = 0;
    };

    AnalysisWorker() : thread ([this] { run(); }) {}

    ~AnalysisWorker()
    {
        { const std::lock_guard lock (mutex); quit = true; }
        wake.notify_one();
        thread.join();
    }

    void submit (Job job)
    {
        { const std::lock_guard lock (mutex); pending = std::move (job); }
        wake.notify_one();
    }

    bool fetch (Result& result)
    {
        const std::lock_guard lock (mutex);
        if (! finished) return false;
        result = std::move (*finished);
        finished.reset();
        return true;
    }

private:
    void run()
    {
        // The search does not depend on where the microphone is now, so its result
        // is reused while only the microphone moves.
        std::optional<Job> searched;
        Result result;

        for (;;)
        {
            Job job;
            {
                std::unique_lock lock (mutex);
                wake.wait (lock, [this] { return quit || pending.has_value(); });
                if (quit) return;
                job = std::move (*pending);
                pending.reset();
            }

            SlotSpectra spectra {};
            for (std::size_t i = 0; i < spectra.size(); ++i)
                if (job.impulses[i] != nullptr)
                    spectra[i] = &job.impulses[i]->spectrum();

            result.magnitudeDb = blendMagnitudeDb (job.controls, spectra, job.sampleRate);

            // The selected IR with its own volume and filters, without blend share or distance.
            result.selectedSlot = -1;
            result.selectedDb.clear();
            if (job.selectedSlot >= 0 && spectra[static_cast<std::size_t> (job.selectedSlot)] != nullptr)
            {
                auto alone = job.controls;
                alone.distanceControlsGain = alone.distanceControlsDelay = alone.alignOnsets = false;
                for (std::size_t i = 0; i < alone.slots.size(); ++i)
                {
                    alone.slots[i].occupied = static_cast<int> (i) == job.selectedSlot;
                    alone.slots[i].mute = alone.slots[i].solo = false;
                }
                result.selectedDb = blendMagnitudeDb (alone, spectra, job.sampleRate);
                result.selectedSlot = job.selectedSlot;
            }

            auto key = job;
            key.controls.micX = key.controls.micY = 0.0;
            if (! searched || searched->controls != key.controls || searched->impulses != key.impulses
                || ! juce::exactlyEqual (searched->sampleRate, key.sampleRate)
                || ! juce::exactlyEqual (searched->toleranceDegrees, key.toleranceDegrees))
            {
                result.points = {};
                result.pointCount = 0;
                if (key.controls.distanceControlsDelay)
                    result.points = PhaseAlignmentAnalyzer::findBestPoints (
                        key.controls, spectra, key.sampleRate, key.toleranceDegrees, result.pointCount);
                searched = std::move (key);
            }

            const std::lock_guard lock (mutex);
            finished = result;
        }
    }

    std::mutex mutex;
    std::condition_variable wake;
    std::optional<Job> pending;
    std::optional<Result> finished;
    bool quit = false;
    std::thread thread;          // last member: the others must exist before it starts
};
} // namespace cabmicir
