#include "SpaceReverb.h"

namespace diesl
{

namespace
{
    // Scales every channel to an average energy of 1: white noise in comes out at the same level.
    void normaliseEnergy (juce::AudioBuffer<float>& b)
    {
        double energy = 0.0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                energy += (double) b.getSample (ch, i) * b.getSample (ch, i);
        energy /= std::max (1, b.getNumChannels());
        if (energy > 1.0e-12)
            b.applyGain ((float) (1.0 / std::sqrt (energy)));
    }

    // Raised-cosine fade over the last n samples.
    void fadeOut (juce::AudioBuffer<float>& b, int n)
    {
        const int len = b.getNumSamples();
        n = std::min (n, len);
        for (int i = 0; i < n; ++i)
        {
            const float g = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (i + 1) / (float) n);
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                b.setSample (ch, len - n + i, b.getSample (ch, len - n + i) * g);
        }
    }
} // namespace

std::shared_ptr<const SpaceIr> SpaceReverb::read (const juce::File& file, juce::String& error)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        error = "Cannot read " + file.getFileName();
        return nullptr;
    }
    if (reader->numChannels > 2)
    {
        error = file.getFileName() + " has " + juce::String (reader->numChannels) + " channels: use the space's stereo file";
        return nullptr;
    }
    const double rate = reader->sampleRate > 0.0 ? reader->sampleRate : 48000.0;
    // Room for a late onset on top of the longest IR that plays.
    const int length = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (rate * (maxSeconds + 1.0)));
    if (length < 64)
    {
        error = file.getFileName() + " is too short for a space";
        return nullptr;
    }
    juce::AudioBuffer<float> raw ((int) reader->numChannels, length);
    reader->read (&raw, 0, length, 0, true, true);

    // Start at the direct sound: the file's own silence would add to the pre-delay.
    float peak = 0.0f;
    for (int ch = 0; ch < raw.getNumChannels(); ++ch)
        peak = std::max (peak, raw.getMagnitude (ch, 0, length));
    if (peak <= 1.0e-6f)
    {
        error = file.getFileName() + " is silent";
        return nullptr;
    }
    int onset = length;
    for (int ch = 0; ch < raw.getNumChannels(); ++ch)
        for (int i = 0; i < onset; ++i)
            if (std::abs (raw.getSample (ch, i)) >= 0.1f * peak)
            {
                onset = i;
                break;
            }
    const int start = std::max (0, onset - (int) (0.001 * rate));
    const int keep = std::min (length - start, (int) (rate * maxSeconds));

    auto ir = std::make_shared<SpaceIr>();
    ir->rate = rate;
    ir->buffer.setSize (2, keep);
    for (int ch = 0; ch < 2; ++ch)
        ir->buffer.copyFrom (ch, 0, raw, std::min (ch, raw.getNumChannels() - 1), start, keep);
    if (start + keep < reader->lengthInSamples)
        fadeOut (ir->buffer, (int) (0.1 * rate)); // cut at maxSeconds
    normaliseEnergy (ir->buffer);
    ir->rt60 = measureRt60 (ir->buffer, rate);
    return ir;
}

float SpaceReverb::measureRt60 (const juce::AudioBuffer<float>& ir, double rate)
{
    const int len = ir.getNumSamples();
    if (len < 2)
        return 0.05f;
    // Schroeder backward integration, then the time between -5 and -25 dB, times three.
    std::vector<double> edc ((size_t) len);
    double sum = 0.0;
    for (int i = len - 1; i >= 0; --i)
    {
        for (int ch = 0; ch < ir.getNumChannels(); ++ch)
            sum += (double) ir.getSample (ch, i) * ir.getSample (ch, i);
        edc[(size_t) i] = sum;
    }
    if (sum <= 0.0)
        return 0.05f;
    int t5 = -1, t25 = -1, t15 = -1;
    for (int i = 0; i < len; ++i)
    {
        const double db = 10.0 * std::log10 (std::max (1.0e-30, edc[(size_t) i] / sum));
        if (t5 < 0 && db <= -5.0)
            t5 = i;
        if (t15 < 0 && db <= -15.0)
            t15 = i;
        if (t25 < 0 && db <= -25.0)
        {
            t25 = i;
            break;
        }
    }
    double rt = 0.0;
    if (t5 >= 0 && t25 > t5)
        rt = 3.0 * (t25 - t5) / rate;
    else if (t5 >= 0 && t15 > t5)
        rt = 6.0 * (t15 - t5) / rate;
    else
        rt = len / rate;
    return (float) juce::jlimit (0.05, 30.0, rt);
}

SpaceReverb::Shaped SpaceReverb::shape (const SpaceIr& ir, double hostRate, float size, float decaySeconds, float toneHz)
{
    Shaped out;
    const float stretch = stretchFor (size);
    // Input samples per output sample: the rate change and the stretch in one resampling pass.
    const double ratio = ir.rate / (hostRate * stretch);
    const int inLen = ir.buffer.getNumSamples();
    int outLen = std::min ((int) std::floor ((inLen - 4) / ratio), (int) (hostRate * maxSeconds));
    outLen = std::max (outLen, 16);

    out.naturalRt60 = ir.rt60 * stretch;
    const float decay = std::max (0.05f, decaySeconds);
    const bool shorten = decay < out.naturalRt60;
    // A shortened space ends where the faded tail is about 90 dB down.
    if (shorten)
        outLen = std::min (outLen, (int) (hostRate * (decay * 1.5f + 0.05f)));

    out.buffer.setSize (2, outLen);
    juce::AudioBuffer<float> source (ir.buffer);
    if (ratio > 1.0)
    {
        // Going down in rate (or shrinking the space): keep what would alias out of the band first.
        const double cutoff = 0.45 * ir.rate / ratio;
        for (int ch = 0; ch < 2; ++ch)
        {
            Biquad lp[2];
            for (auto& f : lp)
                f.set (Biquad::Type::lowPass, ir.rate, cutoff, 0.707);
            auto* d = source.getWritePointer (ch);
            for (int i = 0; i < inLen; ++i)
                d[i] = lp[1].processSample (lp[0].processSample (d[i]));
        }
    }
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::LagrangeInterpolator interpolator;
        interpolator.process (ratio, source.getReadPointer (ch), out.buffer.getWritePointer (ch), outLen, inLen, 0);
    }
    normaliseEnergy (out.buffer);

    // Decay: an exponential fade on top of the space's own decay brings the RT60 down to the knob.
    const double extraDbPerSecond = shorten ? 60.0 / decay - 60.0 / out.naturalRt60 : 0.0;
    // Tone: a low-pass that closes in over the first 80 ms, so the early reflections stay as they were
    // and the tail darkens, as in a real room where the air and the walls eat the highs.
    const float lpCoeff = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * std::min ((double) toneHz, 0.45 * hostRate) / hostRate);
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* d = out.buffer.getWritePointer (ch);
        float lp = 0.0f;
        for (int i = 0; i < outLen; ++i)
        {
            const double t = i / hostRate;
            lp = d[i] + lpCoeff * (lp - d[i]);
            const float w = 1.0f - (float) std::exp (-t / 0.08);
            const float g = extraDbPerSecond > 0.0 ? (float) std::pow (10.0, -extraDbPerSecond * t / 20.0) : 1.0f;
            d[i] = g * (d[i] + w * (lp - d[i]));
        }
    }
    fadeOut (out.buffer, std::min ((int) (0.08 * hostRate), outLen / 5));

    out.seconds = (float) (outLen / hostRate);
    out.rt60 = shorten ? decay : out.naturalRt60;

    // Envelope for the picture: the peak of each step, in dB below the IR's peak.
    const float peak = std::max (out.buffer.getMagnitude (0, 0, outLen), out.buffer.getMagnitude (1, 0, outLen));
    out.envelopeDb.resize ((size_t) envelopePoints);
    for (int k = 0; k < envelopePoints; ++k)
    {
        const int a = (int) ((juce::int64) outLen * k / envelopePoints);
        const int b = std::max (a + 1, (int) ((juce::int64) outLen * (k + 1) / envelopePoints));
        const float m = std::max (out.buffer.getMagnitude (0, a, b - a), out.buffer.getMagnitude (1, a, b - a));
        out.envelopeDb[(size_t) k] = juce::Decibels::gainToDecibels (m / std::max (peak, 1.0e-9f), -90.0f);
    }
    return out;
}

void SpaceReverb::prepare (double sr, int maxBlock)
{
    sampleRate = sr;
    blockSize = std::max (1, maxBlock);
    convolution.prepare ({ sr, (juce::uint32) blockSize, 2 });
    predelay.resize ((int) (sr * 0.16) + 4);
    wet.setSize (2, blockSize);
    lastLowCut = lastHighCut = -1.0f;
    reset();
}

void SpaceReverb::reset()
{
    convolution.reset();
    predelay.clear();
    for (auto& f : wetLow)
        f.reset();
    for (auto& f : wetHigh)
        f.reset();
}

void SpaceReverb::load (juce::AudioBuffer<float>&& ir, double rate)
{
    convolution.loadImpulseResponse (std::move (ir), rate, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no,
                                     juce::dsp::Convolution::Normalise::no);
}

void SpaceReverb::setCuts (float lowCutHz, float highCutHz)
{
    if (lowCutHz == lastLowCut && highCutHz == lastHighCut)
        return;
    for (auto& f : wetLow)
        f.set (Biquad::Type::highPass, sampleRate, lowCutHz, 0.707);
    for (auto& f : wetHigh)
        f.set (Biquad::Type::lowPass, sampleRate, highCutHz, 0.707);
    lastLowCut = lowCutHz;
    lastHighCut = highCutHz;
}

void SpaceReverb::process (float* left, float* right, int n, float predelayMs, float mix, const float* wetGains)
{
    if (lastLowCut < 0.0f)
        setCuts (20.0f, 20000.0f);
    const float pre = std::max (1.0f, predelayMs * 0.001f * (float) sampleRate);
    // Same dry / wet law as the algorithmic reverb, so Mix means the same in both modes.
    const float dry = 1.0f - 0.5f * mix;
    const float wetLevel = mix * wetGain;

    for (int start = 0; start < n; start += blockSize)
    {
        const int len = std::min (blockSize, n - start);
        float* wl = wet.getWritePointer (0);
        float* wr = wet.getWritePointer (1);
        for (int i = 0; i < len; ++i)
        {
            predelay.push (0.5f * (left[start + i] + right[start + i]));
            wl[i] = wr[i] = predelay.read (pre);
        }
        juce::dsp::AudioBlock<float> block (wet.getArrayOfWritePointers(), 2, (size_t) len);
        convolution.process (juce::dsp::ProcessContextReplacing<float> (block));
        for (int i = 0; i < len; ++i)
        {
            const float l = wetLow[0].processSample (wetHigh[0].processSample (wl[i]));
            const float r = wetLow[1].processSample (wetHigh[1].processSample (wr[i]));
            const float w = wetGains != nullptr ? wetLevel * wetGains[start + i] : wetLevel;
            left[start + i] = dry * left[start + i] + w * l;
            right[start + i] = dry * right[start + i] + w * r;
        }
    }
}

} // namespace diesl
