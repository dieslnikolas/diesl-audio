#include "NamAmp.h"

#include <cmath>
#include <iostream>

#include <NAM/dsp.h>
#include <NAM/get_dsp.h>

// The resampler comes from iPlug2 and expects two of its definitions.
namespace iplug
{
static constexpr double PI = 3.14159265358979323846;
}
#ifndef DEFAULT_BLOCK_SIZE
    #define DEFAULT_BLOCK_SIZE 512
#endif
#include <ResamplingContainer.h>

namespace ampstack
{

struct NamAmp::Resampler
{
    explicit Resampler (double modelRate) : container (modelRate) {}
    dsp::ResamplingContainer<float, 1, 12> container;
};

NamAmp::~NamAmp() = default;

std::unique_ptr<NamAmp> NamAmp::load (const std::string& path, double sampleRate, int maxBlock, std::string& error,
                                     bool allowResampling)
{
    std::unique_ptr<NamAmp> amp (new NamAmp());
    amp->path = path;
    amp->maxBlock = maxBlock;

    try
    {
        amp->model = nam::get_dsp (std::filesystem::path (path));
    }
    catch (const std::exception& e)
    {
        error = e.what();
        return nullptr;
    }

    if (amp->model == nullptr)
    {
        error = "Unsupported model";
        return nullptr;
    }
    if (amp->model->NumInputChannels() != 1 || amp->model->NumOutputChannels() != 1)
    {
        error = "Only mono models are supported";
        return nullptr;
    }

    // Captures without a rate in the file were trained at 48 kHz, the NAM standard.
    const double stated = amp->model->GetExpectedSampleRate();
    const double expected = stated > 0.0 ? stated : 48000.0;
    amp->trainedRate = expected;
    const bool needsResampling = allowResampling && ! amp->model->SupportsArbitrarySampleRate() && std::abs (expected - sampleRate) > 0.5;
    amp->modelRate = needsResampling ? expected : sampleRate;

    if (needsResampling)
    {
        amp->resampler = std::make_unique<Resampler> (expected);
        amp->resampler->container.Reset (sampleRate, maxBlock);
        const int innerBlock = (int) std::ceil (maxBlock * expected / sampleRate) + 16;
        amp->model->Reset (expected, innerBlock);
    }
    else
    {
        amp->model->Reset (sampleRate, maxBlock);
    }

    if (amp->model->HasLoudness())
    {
        amp->loudness = amp->model->GetLoudness();
        amp->normalisation = (float) std::pow (10.0, (-18.0 - amp->loudness) / 20.0);
    }
    if (amp->model->HasInputLevel())
        amp->inputLevel = amp->model->GetInputLevel();

    amp->scratch.assign ((size_t) maxBlock, 0.0f);
    return amp;
}

int NamAmp::getLatency() const
{
    return resampler != nullptr ? resampler->container.GetLatency() : 0;
}

void NamAmp::runModel (float* in, float* out, int numSamples)
{
    float* ins[] = { in };
    float* outs[] = { out };
    model->process (ins, outs, numSamples);
}

void NamAmp::process (float* data, int numSamples)
{
    // Hosts may hand over a bigger block than announced; split it rather than overrun the model.
    for (int offset = 0; offset < numSamples; offset += maxBlock)
    {
        const int n = std::min (maxBlock, numSamples - offset);
        float* block = data + offset;
        std::copy (block, block + n, scratch.begin());

        if (resampler != nullptr)
        {
            float* ins[] = { scratch.data() };
            float* outs[] = { block };
            resampler->container.ProcessBlock (ins, outs, n, [this] (float** i, float** o, int len) { runModel (i[0], o[0], len); });
        }
        else
        {
            runModel (scratch.data(), block, n);
        }
    }
}

} // namespace ampstack
