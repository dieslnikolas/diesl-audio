#include "SynthEngine.h"

namespace diesl::synth
{

namespace
{
    float semitonesToRatio (float st) { return std::exp2 (st * (1.0f / 12.0f)); }
    float noteToHz (float note) { return 440.0f * semitonesToRatio (note - 69.0f); }
    // An oscillator switched off fades out like a level turned to 0, so the switch does not click.
    float levelOf (const Settings::Osc& o) { return o.on ? o.level : 0.0f; }
} // namespace

void Engine::prepare (double sampleRate)
{
    rate = sampleRate;
    (void) Wavetables::get(); // built here, never on the audio thread
    reset();
}

void Engine::reset()
{
    // The random start phases and noise begin from the same seeds after every reset, so a preset sounds (and
    // measures) the same whatever played before it.
    uint32_t seed = 0x9e3779b9u;
    lfoNoise.state = seed;
    for (auto& v : voices)
    {
        seed = seed * 1664525u + 1013904223u;
        v.noise.state = seed | 1u;
        v.amp.reset();
        v.filterEnv.reset();
        for (auto& f : v.filter)
            f.reset();
        v.note = -1;
        v.held = v.sustained = false;
    }
    numHeld = 0;
    sustainPedal = false;
    bend = bendSmoothed = 0.0f;
    lfoPhase[0] = lfoPhase[1] = 0.0;
    lfoOut[0] = lfoOut[1] = 0.0f;
    firstBlock = true;
}

int Engine::activeVoices() const
{
    int n = 0;
    for (const auto& v : voices)
        n += v.isActive() ? 1 : 0;
    return n;
}

Engine::EnvelopeView Engine::newestEnvelopes() const
{
    EnvelopeView view;
    const Voice* newest = nullptr;
    for (const auto& v : voices)
        if (v.isActive() && (newest == nullptr || v.age > newest->age))
            newest = &v;
    if (newest != nullptr)
        view = { (int) newest->amp.stage, (int) newest->filterEnv.stage, newest->amp.level, newest->filterEnv.level };
    return view;
}

void Engine::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())
        bend = 2.0f * (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
    else if (m.isSustainPedalOn())
        sustainPedal = true;
    else if (m.isSustainPedalOff())
    {
        sustainPedal = false;
        for (auto& v : voices)
            if (v.sustained)
            {
                v.sustained = false;
                v.amp.noteOff();
                v.filterEnv.noteOff();
            }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        numHeld = 0;
        for (auto& v : voices)
        {
            v.held = v.sustained = false;
            v.amp.noteOff();
            v.filterEnv.noteOff();
        }
    }
}

Engine::Voice* Engine::findVoice()
{
    Voice* best = nullptr;
    for (auto& v : voices)
        if (! v.isActive())
            return &v;
    // All busy: the quietest released voice, else the oldest one.
    for (auto& v : voices)
        if (! v.held && ! v.sustained && (best == nullptr || v.amp.level < best->amp.level))
            best = &v;
    if (best != nullptr)
        return best;
    for (auto& v : voices)
        if (best == nullptr || v.age < best->age)
            best = &v;
    return best;
}

void Engine::startVoice (Voice& v, int note, float velocity, bool retrigger)
{
    const bool wasActive = v.isActive();
    v.note = note;
    v.targetPitch = (float) note;
    if (! wasActive)
    {
        v.pitch = (float) note;
        // Free-running oscillators start anywhere, so unison copies do not line up into one loud spike.
        for (auto& osc : v.phase)
            for (auto& p : osc)
                p = 0.5f + 0.5f * v.noise.next();
        v.subPhase = 0.0f;
    }
    v.velocity = velocity;
    v.held = true;
    v.sustained = false;
    v.age = ++ageCounter;
    if (retrigger || ! wasActive)
    {
        v.amp.noteOn();
        v.filterEnv.noteOn();
    }
}

void Engine::noteOn (int note, float velocity)
{
    if (mode == VoiceMode::poly)
    {
        // The same note again takes its own voice back, so repeated notes do not stack up.
        Voice* v = nullptr;
        for (auto& candidate : voices)
            if (candidate.isActive() && candidate.note == note)
                v = &candidate;
        startVoice (v != nullptr ? *v : *findVoice(), note, velocity, true);
        return;
    }

    // Mono and Legato: one voice, the last note held wins; a released key goes back to the one before.
    const bool wasHeld = numHeld > 0;
    int kept = 0;
    for (int i = 0; i < numHeld; ++i)
        if (heldNotes[i] != note)
            heldNotes[kept++] = heldNotes[i];
    numHeld = std::min (kept, 15);
    heldNotes[numHeld++] = note;
    startVoice (voices[0], note, velocity, mode == VoiceMode::mono || ! wasHeld);
}

void Engine::noteOff (int note)
{
    auto release = [this] (Voice& v) {
        v.held = false;
        if (sustainPedal)
            v.sustained = true;
        else
        {
            v.amp.noteOff();
            v.filterEnv.noteOff();
        }
    };

    if (mode == VoiceMode::poly)
    {
        for (auto& v : voices)
            if (v.held && v.note == note)
                release (v);
        return;
    }

    int kept = 0;
    for (int i = 0; i < numHeld; ++i)
        if (heldNotes[i] != note)
            heldNotes[kept++] = heldNotes[i];
    numHeld = kept;
    auto& v = voices[0];
    if (! v.held || v.note != note)
        return;
    if (numHeld > 0)
    {
        v.note = heldNotes[numHeld - 1];
        v.targetPitch = (float) v.note;
    }
    else
        release (v);
}

void Engine::setMode (VoiceMode m)
{
    if (m == mode)
        return;
    mode = m;
    numHeld = 0;
    for (auto& v : voices)
    {
        v.held = v.sustained = false;
        v.amp.noteOff();
        v.filterEnv.noteOff();
    }
}

void Engine::advanceLfos (const Settings& s, double bpm, int numSamples)
{
    const float smoothing = 1.0f - std::exp (-(float) numSamples / (0.002f * (float) rate));
    for (int i = 0; i < 2; ++i)
    {
        const auto& l = s.lfo[i];
        const double hz = l.sync ? std::max (20.0, bpm) / 60.0 / std::max (0.0625f, l.beats) : (double) l.rate;
        lfoPhase[i] += hz * numSamples / rate;
        if (lfoPhase[i] >= 1.0)
        {
            lfoPhase[i] -= std::floor (lfoPhase[i]);
            lfoRandom[i] = lfoNoise.next();
        }
        const float p = (float) lfoPhase[i];
        float raw = 0.0f;
        switch (l.shape)
        {
            case LfoShape::sine: raw = std::sin (twoPi * p); break;
            case LfoShape::triangle: raw = 1.0f - 4.0f * std::abs (p - 0.5f); break;
            case LfoShape::square: raw = p < 0.5f ? 1.0f : -1.0f; break;
            case LfoShape::random: raw = lfoRandom[i]; break;
        }
        // A short glide on every shape: the square and random steps would click on Volume and Pan otherwise.
        lfoOut[i] += smoothing * (raw - lfoOut[i]);
    }
}

void Engine::render (float* left, float* right, int numSamples, const Settings& s, double bpm)
{
    setMode (s.mode);
    if (firstBlock)
    {
        smooth = { s.cutoff, s.resonance, s.drive, { levelOf (s.osc[0]), levelOf (s.osc[1]) }, { s.osc[0].shape, s.osc[1].shape },
                   s.sub, s.noise, s.width, { s.osc[0].detune, s.osc[1].detune }, s.volume };
        firstBlock = false;
    }
    for (auto& v : voices)
    {
        v.amp.setTimes (s.amp.attack, s.amp.decay, s.amp.sustain, s.amp.release, (float) rate);
        v.filterEnv.setTimes (s.filterEnv.attack, s.filterEnv.decay, s.filterEnv.sustain, s.filterEnv.release, (float) rate);
    }

    for (int start = 0; start < numSamples; start += controlRate)
    {
        const int n = std::min (controlRate, numSamples - start);
        const float k = 1.0f - std::exp (-(float) n / (0.005f * (float) rate));
        auto toward = [k] (float& value, float target) { value += k * (target - value); };
        smooth.cutoff *= std::pow (s.cutoff / std::max (1.0f, smooth.cutoff), k);
        toward (smooth.resonance, s.resonance);
        toward (smooth.drive, s.drive);
        for (int o = 0; o < 2; ++o)
        {
            toward (smooth.level[o], levelOf (s.osc[o]));
            toward (smooth.shape[o], s.osc[o].shape);
            toward (smooth.detune[o], s.osc[o].detune);
        }
        toward (smooth.sub, s.sub);
        toward (smooth.noise, s.noise);
        toward (smooth.width, s.width);
        toward (smooth.volume, s.volume);
        toward (bendSmoothed, bend);
        advanceLfos (s, bpm, n);

        for (auto& v : voices)
            if (v.isActive())
                renderVoice (v, left + start, right + start, n, s, lfoOut);
    }
}

void Engine::renderVoice (Voice& v, float* left, float* right, int n, const Settings& s, const float* lfo)
{
    // What the LFOs do this tick.
    float pitchMod = 0.0f, cutoffMod = 0.0f, shapeMod = 0.0f, volumeMod = 1.0f, panMod = 0.0f;
    for (int i = 0; i < 2; ++i)
    {
        const float a = s.lfo[i].amount, x = lfo[i];
        switch (s.lfo[i].target)
        {
            case LfoTarget::pitch: pitchMod += 2.0f * a * x; break;   // 100 %: +-2 semitones
            case LfoTarget::cutoff: cutoffMod += 36.0f * a * x; break; // 100 %: +-3 octaves
            case LfoTarget::shape: shapeMod += 0.5f * a * x; break;
            case LfoTarget::volume: volumeMod *= 1.0f - a * (0.5f - 0.5f * x); break;
            case LfoTarget::pan: panMod += a * x; break;
        }
    }

    // Glide (Mono / Legato only): constant time, whatever the interval.
    if (s.mode != VoiceMode::poly && s.glide > 0.5f)
        v.pitch += (1.0f - std::exp (-4.0f * (float) n * 1000.0f / (s.glide * (float) rate))) * (v.targetPitch - v.pitch);
    else
        v.pitch = v.targetPitch;
    const float note = v.pitch + bendSmoothed + pitchMod;

    // Each oscillator its own unison: copies spread in pitch by its Detune and across the stereo field by Width, at
    // the loudness of one (an off oscillator, faded out, costs nothing).
    float dt[2][maxUnison], gainL[2][maxUnison], gainR[2][maxUnison], shape[2];
    int mip[2][maxUnison], count[2];
    for (int o = 0; o < 2; ++o)
    {
        const auto& osc = s.osc[o];
        count[o] = smooth.level[o] > 1.0e-4f ? juce::jlimit (1, maxUnison, osc.unison) : 0;
        const float gain = smooth.level[o] / std::sqrt ((float) std::max (1, count[o]));
        for (int u = 0; u < count[o]; ++u)
        {
            const float spread = unisonSpread (u, count[o]);
            const float pan = spread * smooth.width;
            gainL[o][u] = gain * std::sqrt (0.5f * (1.0f - pan));
            gainR[o][u] = gain * std::sqrt (0.5f * (1.0f + pan));
            const float pitch = note + 12.0f * osc.octave + osc.semitones + 0.01f * (osc.cents + spread * smooth.detune[o]);
            dt[o][u] = std::min (0.45f, noteToHz (pitch) / (float) rate);
            mip[o][u] = Wavetables::levelFor (dt[o][u]);
        }
        shape[o] = juce::jlimit (0.0f, 1.0f, smooth.shape[o] + shapeMod);
    }
    const float subDt = std::min (0.45f, noteToHz (note + 12.0f * s.osc[0].octave - 12.0f) / (float) rate);

    // The filter follows its envelope, the keyboard and the LFOs; coefficients once per tick.
    float filterEnvLevel = v.filterEnv.level;
    for (int i = 0; i < n; ++i)
        filterEnvLevel = v.filterEnv.next();
    const float cutoff = smooth.cutoff * semitonesToRatio (s.envAmount * filterEnvLevel + cutoffMod + s.keyTrack * (v.pitch - 60.0f));
    for (auto& f : v.filter)
        f.set (cutoff, smooth.resonance, (float) rate);

    const float driveGain = 1.0f + 15.0f * smooth.drive * smooth.drive;
    const float driveNorm = 1.0f / std::sqrt (driveGain);
    const bool driven = smooth.drive > 1.0e-3f;
    const float velocityTarget = 1.0f - s.velocity * (1.0f - v.velocity);
    if (v.amp.level <= 0.0f)
        v.velocityGain = velocityTarget;
    const float velocityCoeff = 1.0f - std::exp (-1.0f / (0.005f * (float) rate));
    const float outL = std::min (1.0f, 1.0f - panMod) * volumeMod * smooth.volume * 0.35f;
    const float outR = std::min (1.0f, 1.0f + panMod) * volumeMod * smooth.volume * 0.35f;
    const auto& tables = Wavetables::get();
    const float subLevel = smooth.sub * 0.707f, noiseLevel = smooth.noise * 0.35f;

    for (int i = 0; i < n; ++i)
    {
        float l = 0.0f, r = 0.0f;
        for (int o = 0; o < 2; ++o)
        {
            const auto& osc = s.osc[o];
            for (int u = 0; u < count[o]; ++u)
            {
                float& p = v.phase[o][u];
                const float x = osc.wave == Wave::table ? tables.sample (osc.table, shape[o], p, mip[o][u]) : basicWave (osc.wave, p, dt[o][u], shape[o]);
                p += dt[o][u];
                if (p >= 1.0f)
                    p -= 1.0f;
                l += x * gainL[o][u];
                r += x * gainR[o][u];
            }
        }
        const float centre = subLevel * std::sin (twoPi * v.subPhase) + noiseLevel * v.noise.next();
        v.subPhase += subDt;
        if (v.subPhase >= 1.0f)
            v.subPhase -= 1.0f;
        l += centre;
        r += centre;
        if (driven)
        {
            l = std::tanh (driveGain * l) * driveNorm;
            r = std::tanh (driveGain * r) * driveNorm;
        }
        l = v.filter[0].process (l, s.filter);
        r = v.filter[1].process (r, s.filter);

        v.velocityGain += velocityCoeff * (velocityTarget - v.velocityGain);
        const float gain = v.amp.next() * v.velocityGain;
        left[i] += l * gain * outL;
        right[i] += r * gain * outR;
    }

    if (! v.isActive())
    {
        // Idle: clear the filter, so nothing decays into denormals while it waits.
        for (auto& f : v.filter)
            f.reset();
        v.note = -1;
        v.held = v.sustained = false;
    }
}

} // namespace diesl::synth
