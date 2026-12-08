# The shared modules as plugins of their own, built from the same code as AmpStack's blocks.
diesl_add_module_plugin(DieslGate NAME "Diesl Gate" MODULE diesl::GateModule HEADER modules/gate/GateModule.h
                        CODE Dgat CATEGORIES Fx Dynamics)
diesl_add_module_plugin(DieslComp NAME "Diesl Comp" MODULE diesl::CompModule HEADER modules/comp/CompModule.h
                        CODE Dcmp CATEGORIES Fx Dynamics)
diesl_add_module_plugin(DieslEQ NAME "Diesl EQ" MODULE diesl::EqModule HEADER modules/eq/EqModule.h
                        CODE Deqz CATEGORIES Fx EQ)
diesl_add_module_plugin(DieslDoubler NAME "Diesl Doubler" MODULE diesl::DoublerModule HEADER modules/doubler/DoublerModule.h
                        CODE Ddbl CATEGORIES Fx Spatial)
diesl_add_module_plugin(DieslDelay NAME "Diesl Delay" MODULE diesl::DelayModule HEADER modules/delay/DelayModule.h
                        CODE Ddly CATEGORIES Fx Delay)
diesl_add_module_plugin(DieslReverb NAME "Diesl Reverb" MODULE diesl::ReverbModule HEADER modules/reverb/ReverbModule.h
                        CODE Drev CATEGORIES Fx Reverb NETWORK)
diesl_add_module_plugin(DieslPitch NAME "Diesl Pitch" MODULE diesl::PitchModule HEADER modules/pitch/PitchModule.h
                        CODE Dpit CATEGORIES Fx "Pitch Shift")
diesl_add_module_plugin(DieslDeesser NAME "Diesl De-esser" MODULE diesl::DeesserModule HEADER modules/deesser/DeesserModule.h
                        CODE Ddes CATEGORIES Fx Dynamics)
diesl_add_module_plugin(DieslTune NAME "Diesl Tune" MODULE diesl::TuneModule HEADER modules/tune/TuneModule.h
                        CODE Dtun CATEGORIES Fx "Pitch Shift")
diesl_add_module_plugin(DieslVocoder NAME "Diesl Vocoder" MODULE diesl::VocoderModule HEADER modules/vocoder/VocoderModule.h
                        CODE Dvoc CATEGORIES Fx Modulation)
diesl_add_module_plugin(DieslSaturation NAME "Diesl Saturation" MODULE diesl::SaturationModule HEADER modules/saturation/SaturationModule.h
                        CODE Dsat CATEGORIES Fx Distortion)
diesl_add_module_plugin(DieslTuner NAME "Diesl Tuner" MODULE diesl::TunerModule HEADER modules/tuner/TunerModule.h
                        CODE Dtnr CATEGORIES Fx Analyzer)
diesl_add_module_plugin(DieslKey NAME "Diesl Key" MODULE diesl::KeyModule HEADER modules/key/KeyModule.h
                        CODE Dkey CATEGORIES Fx Analyzer)
diesl_add_module_plugin(DieslLimiter NAME "Diesl Limiter" MODULE diesl::LimiterModule HEADER modules/limiter/LimiterModule.h
                        CODE Dlim CATEGORIES Fx Dynamics)
# Effects of their own, not in the stacks (#38).
diesl_add_module_plugin(DieslChorus NAME "Diesl Chorus" MODULE diesl::ChorusModule HEADER modules/chorus/ChorusModule.h
                        CODE Dchr CATEGORIES Fx Modulation)
diesl_add_module_plugin(DieslBitcrush NAME "Diesl Bitcrush" MODULE diesl::BitcrushModule HEADER modules/bitcrush/BitcrushModule.h
                        CODE Dbit CATEGORIES Fx Distortion)
diesl_add_module_plugin(DieslTape NAME "Diesl Tape" MODULE diesl::TapeModule HEADER modules/tape/TapeModule.h
                        CODE Dtap CATEGORIES Fx Distortion)
# The whole mix on the master (#25): group buses on 3-10, their levels, spectra and clashes, gains, limiter.
diesl_add_module_plugin(DieslMix NAME "Diesl Mix" MODULE diesl::MixModule HEADER modules/mix/MixModule.h
                        CODE Dmix CATEGORIES Fx Analyzer)
# Makes room for another track (#24): ducks this one where the sidechain source plays.
diesl_add_module_plugin(DieslSpace NAME "Diesl Space" MODULE diesl::SpaceModule HEADER modules/space/SpaceModule.h
                        CODE Dspc CATEGORIES Fx EQ)
# The drum bus: also the kit bus of Diesl Drums.
diesl_add_module_plugin(DieslDrumBus NAME "Diesl Drum Bus" MODULE diesl::DrumBusModule HEADER modules/drumbus/DrumBusModule.h
                        CODE Ddbs CATEGORIES Fx Dynamics)
# The one instrument: pads, leads and bass, with the shared Chorus, Delay and Reverb after the voices.
diesl_add_module_plugin(DieslSynth NAME "Diesl Synth" MODULE diesl::SynthModule HEADER modules/synth/SynthModule.h
                        CODE Dsyn CATEGORIES Instrument Synth INSTRUMENT SOURCES ${DIESL_SYNTH_SOURCES})
# Drums instead of EZdrummer: one free real kit (downloaded into the library), the GM drum map, the kit bus.
diesl_add_module_plugin(DieslDrums NAME "Diesl Drums" MODULE diesl::DrumsModule HEADER modules/drums/DrumsModule.h
                        CODE Ddrm CATEGORIES Instrument Drum INSTRUMENT NETWORK SOURCES ${DIESL_DRUMS_SOURCES})
