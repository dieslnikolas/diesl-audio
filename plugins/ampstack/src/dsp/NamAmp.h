#pragma once

#include <memory>
#include <string>
#include <vector>

namespace nam
{
class DSP;
}

namespace ampstack
{

// One loaded NAM capture, ready to run at the host sample rate.
//
// Created and prepared off the audio thread (load() allocates and prewarms), then handed to the
// processor. Models trained at another rate run through a Lanczos resampling container.
class NamAmp
{
public:
    ~NamAmp();

    // Returns nullptr and fills error when the file cannot be used. allowResampling false (low latency mode)
    // runs a capture at the host rate even when it was trained at another one: no resampler latency, but
    // its tone shifts a little (44.1 kHz host, 48 kHz capture: about 9 % lower).
    static std::unique_ptr<NamAmp> load (const std::string& path, double sampleRate, int maxBlock, std::string& error,
                                         bool allowResampling = true);

    void process (float* data, int numSamples);

    int getLatency() const;
    // Gain that brings the capture to about -18 dB loudness, like the reference NAM plugin.
    float getNormalisationGain() const { return normalisation; }
    double getModelSampleRate() const { return modelRate; }
    // The rate the capture was trained at (it may run at another one, see load).
    double getTrainedSampleRate() const { return trainedRate; }
    const std::string& getPath() const { return path; }

private:
    NamAmp() = default;
    void runModel (float* in, float* out, int numSamples);

    struct Resampler;
    std::unique_ptr<nam::DSP> model;
    std::unique_ptr<Resampler> resampler;
    std::vector<float> scratch;
    std::string path;
    double modelRate = 48000.0, trainedRate = 48000.0;
    int maxBlock = 0;
    float normalisation = 1.0f;
};

} // namespace ampstack
