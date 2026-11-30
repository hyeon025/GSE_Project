#include "stdafx.h"
#include "AudioEngine.h"
#include "IsometricView.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <objbase.h>
#include <xaudio2.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <vector>

namespace GameAudio
{
    namespace
    {
        constexpr unsigned SampleRate = 24000;
        constexpr unsigned EffectVoices = 20;
        constexpr unsigned AmbientLoops = 3;
        constexpr unsigned VillageMusic = AmbientLoops;
        constexpr unsigned WildernessMusic = VillageMusic + 1;
        constexpr unsigned BattleMusic = WildernessMusic + 1;
        constexpr unsigned LoopVoices = BattleMusic + 1;
        constexpr unsigned PlayerVoice = EffectVoices - 1;
        constexpr unsigned AffinityVoice = PlayerVoice - 1;
        constexpr unsigned AffinityClip = 6;
        constexpr unsigned EffectClips = AffinityClip + 1;
        constexpr unsigned EighthNote = SampleRate / 4;
        constexpr double Pi = 3.14159265358979323846;
        constexpr double Reach = 650.0;

        float Unit(float value)
        {
            return std::isfinite(value) ? (std::max)(0.0f, (std::min)(1.0f, value)) : 0.0f;
        }

        float Approach(float value, float target, float step)
        {
            return value + (std::max)(-step, (std::min)(step, target - value));
        }

        void LogFailure(const char* operation, HRESULT result)
        {
            char message[256] = {};
            std::snprintf(
                message,
                sizeof(message),
                "[Audio] %s failed: HRESULT=0x%08lX\n",
                operation,
                static_cast<unsigned long>(result)
            );
            std::fputs(message, stderr);
            OutputDebugStringA(message);
        }

        struct Noise
        {
            std::uint32_t state = 0x67AB91D3u;

            float Next()
            {
                state ^= state << 13;
                state ^= state >> 17;
                state ^= state << 5;
                return static_cast<float>(state & 0x00FFFFFFu) / 8388607.5f - 1.0f;
            }
        };

        using Pcm = std::vector<std::int16_t>;

        std::int16_t Sample(double value)
        {
            value = (std::max)(-0.95, (std::min)(0.95, value));
            return static_cast<std::int16_t>(value * 32767.0);
        }

        double Bell(double t, double frequency, double decay)
        {
            if (t < 0.0)
            {
                return 0.0;
            }
            const double phase = 2.0 * Pi * frequency * t;
            const double attack = (std::min)(1.0, t / 0.006);
            return attack * (0.72 * std::sin(phase) * std::exp(-decay * t) +
                             0.20 * std::sin(2.01 * phase) * std::exp(-26.0 * t) +
                             0.08 * std::sin(2.76 * phase) * std::exp(-40.0 * t));
        }

        Pcm MakeEffect(unsigned kind)
        {
            const double durations[EffectClips] = {0.16, 0.26, 0.44, 0.35, 1.65, 0.34, 0.38};
            const double duration = durations[kind];
            Pcm pcm(static_cast<std::size_t>(duration * SampleRate));
            Noise noise;
            double low = 0.0;
            double phase = 0.0;
            for (std::size_t i = 0; i < pcm.size(); ++i)
            {
                const double t = static_cast<double>(i) / SampleRate;
                const double n = noise.Next();
                low += 0.12 * (n - low);
                const double attack = (std::min)(1.0, t / 0.003);
                const double tail = (std::min)(1.0, (duration - t) / 0.025);
                double value = 0.0;
                switch (kind)
                {
                    case 0:
                        // Bowstring snap, a brief woody body, then air leaving the bow.
                        phase += 2.0 * Pi * (410.0 + 800.0 * std::exp(-t * 55.0)) / SampleRate;
                        value = 0.34 * n * std::exp(-t * 65.0) + 0.31 * std::sin(phase) * std::exp(-t * 38.0) +
                                0.22 * (n - low) * std::exp(-t * 23.0);
                        break;
                    case 1:
                        value = 0.48 * std::sin(2.0 * Pi * 116.0 * t) * std::exp(-t * 24.0) +
                                0.35 * low * std::exp(-t * 17.0) +
                                0.13 * std::sin(2.0 * Pi * 1373.0 * t) * std::exp(-t * 36.0) +
                                0.11 * n * std::exp(-t * 60.0);
                        break;
                    case 2:
                        // Non-vocal low, rough impact; deliberately distinct from metal.
                        phase += 2.0 * Pi * (68.0 + 68.0 * std::exp(-t * 13.0)) / SampleRate;
                        value = 0.56 * std::sin(phase) * std::exp(-t * 10.0) + 0.47 * low * std::exp(-t * 8.0) +
                                0.09 * n * std::exp(-t * 35.0);
                        break;
                    case 3:
                        phase += 2.0 * Pi * (104.0 + 82.0 * std::exp(-t * 18.0)) / SampleRate;
                        value = 0.40 * std::sin(phase) * std::exp(-t * 13.0) + 0.40 * low * std::exp(-t * 11.0) +
                                0.10 * std::sin(2.0 * Pi * 287.0 * t) * std::exp(-t * 19.0);
                        break;
                    case 4:
                        value = 0.36 * std::sin(2.0 * Pi * 660.0 * t) * std::exp(-t * 3.4) +
                                0.15 * std::sin(2.0 * Pi * 1327.0 * t) * std::exp(-t * 5.2) +
                                0.08 * std::sin(2.0 * Pi * 1811.0 * t) * std::exp(-t * 6.5);
                        break;
                    case 5:
                        value = 0.42 * std::sin(2.0 * Pi * 192.0 * t) * std::exp(-t * 28.0) +
                                0.24 * low * std::exp(-t * 22.0) +
                                0.11 * std::sin(2.0 * Pi * 873.0 * t) * std::exp(-t * 40.0);
                        break;
                    case AffinityClip:
                        // E5 to A5, with a short overlap and a softer first strike.
                        value = 0.48 * Bell(t, 659.255, 16.0) + 0.63 * Bell(t - 0.095, 880.0, 12.0);
                        break;
                }
                pcm[i] = Sample(value * attack * tail);
            }
            pcm.front() = 0;
            pcm.back() = 0;
            return pcm;
        }

        Pcm MakeAmbientLoop(unsigned kind)
        {
            // Every oscillator and noise lookup has an integral number of cycles
            // in eight seconds. The wrap is part of the waveform, without a gap.
            constexpr double seconds = 8.0;
            Pcm pcm(static_cast<std::size_t>(seconds * SampleRate));
            std::array<float, 1024> noiseTable;
            Noise noise;
            for (float& sample : noiseTable)
            {
                sample = noise.Next();
            }
            auto periodicNoise = [&noiseTable](double position)
            {
                const double index = position * noiseTable.size();
                const std::size_t base = static_cast<std::size_t>(index);
                double blend = index - static_cast<double>(base);
                blend = blend * blend * (3.0 - 2.0 * blend);
                return noiseTable[base % noiseTable.size()] * (1.0 - blend) +
                       noiseTable[(base + 1) % noiseTable.size()] * blend;
            };
            for (std::size_t i = 0; i < pcm.size(); ++i)
            {
                const double u = static_cast<double>(i) / pcm.size();
                const double t = u * seconds;
                double value;
                if (kind == 0)
                {
                    const double breath = 0.84 + 0.16 * std::sin(2.0 * Pi * u);
                    value = breath * (0.30 * std::sin(2.0 * Pi * 110.0 * t) + 0.17 * std::sin(2.0 * Pi * 165.0 * t) +
                                      0.10 * std::sin(2.0 * Pi * 220.0 * t) + 0.05 * std::sin(2.0 * Pi * 261.625 * t));
                }
                else if (kind == 1)
                {
                    const double gust = 0.65 + 0.25 * std::sin(2.0 * Pi * 2.0 * u);
                    const double grain = periodicNoise(u * 23.0);
                    const double ember = (std::max)(0.0, std::abs(grain) - 0.70);
                    value = 0.29 * gust * periodicNoise(u * 3.0) + 0.09 * periodicNoise(u * 37.0) +
                            0.33 * ember * periodicNoise(u * 47.0);
                }
                else
                {
                    value = (0.85 + 0.15 * std::sin(2.0 * Pi * 3.0 * u)) *
                                (0.38 * std::sin(2.0 * Pi * 48.0 * t) + 0.16 * std::sin(2.0 * Pi * 49.5 * t) +
                                 0.11 * std::sin(2.0 * Pi * 72.0 * t)) +
                            0.10 * periodicNoise(u * 2.0);
                }
                pcm[i] = Sample(value);
            }
            return pcm;
        }

        double NoteFrequency(int midiNote)
        {
            return 440.0 * std::exp2((midiNote - 69) / 12.0);
        }

        template <typename Waveform>
        void MixNote(std::vector<float>& mix, std::size_t start, std::size_t length, int pitch,
                     double gain, double attack, double release, Waveform waveform)
        {
            const double radiansPerSample = 2.0 * Pi * NoteFrequency(pitch) / SampleRate;
            const double attackSamples = attack * SampleRate;
            const double releaseSamples = release * SampleRate;
            for (std::size_t i = 0; i < length; ++i)
            {
                // Both endpoints are zero, including notes ending at the loop boundary.
                const double envelope = (std::min)(1.0, i / attackSamples) *
                                        (std::min)(1.0, (length - 1 - i) / releaseSamples);
                const double t = static_cast<double>(i) / SampleRate;
                mix[start + i] += static_cast<float>(gain * envelope * waveform(radiansPerSample * i, t));
            }
        }

        Pcm ToPcm(const std::vector<float>& mix)
        {
            Pcm pcm(mix.size());
            std::transform(mix.begin(), mix.end(), pcm.begin(), Sample);
            return pcm;
        }

        Pcm MakeVillageMusic()
        {
            // Six eighth notes per bar, with a D Dorian melody over open lute arpeggios.
            constexpr int Hold = -1;
            constexpr int Rest = 0;
            constexpr unsigned Slots = 6;
            struct Bar
            {
                int lute[3];
                int melody[Slots];
            };
            constexpr Bar score[] = {
                {{50, 53, 57}, {62, Hold, 65, 67, Hold, 64}},
                {{48, 52, 55}, {67, Hold, 64, 62, Hold, Rest}},
                {{55, 59, 62}, {67, Hold, 69, 71, Hold, 69}},
                {{50, 53, 57}, {65, Hold, 64, 62, Hold, Rest}},
                {{50, 53, 57}, {69, Hold, 65, 69, Hold, 67}},
                {{53, 57, 60}, {72, Hold, 69, 67, Hold, 65}},
                {{55, 59, 62}, {67, 69, 71, 74, Hold, 71}},
                {{57, 60, 64}, {69, Hold, 67, 64, Hold, Rest}},
                {{48, 52, 55}, {64, Hold, 67, 72, Hold, 69}},
                {{55, 59, 62}, {71, Hold, 67, 69, Hold, 71}},
                {{50, 53, 57}, {74, Hold, 72, 69, Hold, 65}},
                {{53, 57, 60}, {65, Hold, 67, 69, Hold, Rest}},
                {{55, 59, 62}, {71, Hold, 69, 67, Hold, 64}},
                {{48, 52, 55}, {67, 64, 62, 60, Hold, 64}},
                {{57, 60, 64}, {69, Hold, 67, 64, Hold, 60}},
                {{50, 53, 57}, {62, Hold, 65, 62, Hold, Rest}},
            };
            constexpr unsigned arpeggio[Slots] = {0, 2, 1, 2, 0, 2};
            constexpr std::size_t barSamples = Slots * EighthNote;
            std::vector<float> mix((sizeof(score) / sizeof(score[0])) * barSamples);

            const double seconds = static_cast<double>(mix.size()) / SampleRate;
            const double rootCycles = std::round(NoteFrequency(50) * seconds);
            const double fifthCycles = std::round(NoteFrequency(57) * seconds);
            for (std::size_t i = 0; i < mix.size(); ++i)
            {
                // Whole cycles keep the continuous drone in phase at the wrap.
                const double phase = 2.0 * Pi * i / mix.size();
                const double breath = 0.88 + 0.12 * std::sin(4.0 * phase);
                mix[i] = static_cast<float>(breath * (0.065 * std::sin(rootCycles * phase) +
                                                     0.035 * std::sin(fifthCycles * phase)));
            }

            const auto lute = [](double phase, double t)
            {
                return std::exp(-7.0 * t) * (0.70 * std::sin(phase) +
                                            0.22 * std::sin(2.0 * phase) * std::exp(-7.0 * t) +
                                            0.08 * std::sin(3.0 * phase) * std::exp(-15.0 * t));
            };
            const auto woodwind = [](double phase, double t)
            {
                phase += 0.14 * std::sin(2.0 * Pi * 4.6 * t);
                return 0.83 * std::sin(phase) + 0.12 * std::sin(2.0 * phase) + 0.05 * std::sin(3.0 * phase);
            };
            std::size_t start = 0;
            for (const Bar& bar : score)
            {
                for (unsigned slot = 0; slot < Slots; ++slot)
                {
                    const std::size_t offset = start + slot * EighthNote;
                    MixNote(mix, offset, EighthNote, bar.lute[arpeggio[slot]], slot % 3 == 0 ? 0.28 : 0.19,
                            0.005, 0.045, lute);
                    if (bar.melody[slot] > Rest)
                    {
                        unsigned end = slot + 1;
                        while (end < Slots && bar.melody[end] == Hold)
                        {
                            ++end;
                        }
                        MixNote(mix, offset, (end - slot) * EighthNote, bar.melody[slot], 0.25,
                                0.032, 0.058, woodwind);
                    }
                }
                start += barSamples;
            }
            return ToPcm(mix);
        }

        Pcm MakeWildernessMusic()
        {
            // Leave space between flute phrases over four slow bowed bass notes.
            constexpr unsigned Slots = 24;
            constexpr int bass[] = {38, 36, 43, 38};
            struct Note
            {
                unsigned slot, length;
                int pitch;
            };
            constexpr Note melody[] = {
                { 0, 6, 74}, { 8, 4, 77}, {15, 6, 81}, {22, 2, 79},
                {26, 6, 79}, {34, 5, 84}, {42, 5, 81},
                {48, 4, 77}, {54, 7, 79}, {63, 6, 86}, {70, 2, 84},
                {74, 7, 81}, {83, 4, 77}, {89, 5, 74},
            };
            constexpr std::size_t phraseSamples = Slots * EighthNote;
            std::vector<float> mix((sizeof(bass) / sizeof(bass[0])) * phraseSamples);
            const auto flute = [](double phase, double t)
            {
                phase += 0.12 * std::sin(2.0 * Pi * 4.2 * t);
                const double breath = 0.94 + 0.06 * std::sin(2.0 * Pi * 2.7 * t);
                return breath * (0.89 * std::sin(phase) + 0.08 * std::sin(2.0 * phase) +
                                 0.03 * std::sin(3.0 * phase));
            };
            const auto strings = [](double phase, double t)
            {
                phase += 0.10 * std::sin(2.0 * Pi * 3.8 * t);
                return 0.68 * std::sin(phase) + 0.22 * std::sin(2.0 * phase) + 0.10 * std::sin(3.0 * phase);
            };
            std::size_t start = 0;
            for (int pitch : bass)
            {
                MixNote(mix, start, phraseSamples, pitch, 0.12, 0.30, 0.48, strings);
                start += phraseSamples;
            }
            for (const Note& note : melody)
            {
                MixNote(mix, note.slot * EighthNote, note.length * EighthNote, note.pitch, 0.28, 0.11, 0.22, flute);
            }
            return ToPcm(mix);
        }

        Pcm MakeBattleMusic()
        {
            // Eight eighth notes per bar. Rests leave room for the syncopated drums.
            constexpr unsigned Slots = 8;
            struct Bar
            {
                int bass;
                int pulse[Slots];
            };
            constexpr Bar score[] = {
                {38, {50,  0, 50, 57,  0, 50, 53,  0}},
                {38, {50,  0, 53, 57,  0, 53, 51,  0}},
                {39, {51,  0, 51, 58,  0, 51, 55,  0}},
                {36, {48,  0, 55,  0, 51, 48,  0, 49}},
                {38, {50,  0, 57,  0, 50, 53, 57,  0}},
                {41, {53,  0, 60,  0, 57, 53, 55,  0}},
                {39, {51,  0, 58,  0, 55, 51, 54,  0}},
                {33, {45,  0, 52,  0, 48, 45, 49,  0}},
                {38, {50,  0, 53, 57,  0, 57, 60,  0}},
                {39, {51,  0, 55, 58,  0, 58, 55,  0}},
                {43, {55,  0, 58,  0, 55, 54, 51,  0}},
                {33, {45,  0, 52,  0, 49,  0,  0, 49}},
            };
            constexpr std::size_t barSamples = Slots * EighthNote;
            std::vector<float> mix((sizeof(score) / sizeof(score[0])) * barSamples);
            const auto strings = [](double phase, double t)
            {
                phase += 0.16 * std::sin(2.0 * Pi * 5.1 * t);
                return 0.46 * std::sin(phase) + 0.30 * std::sin(2.0 * phase) +
                       0.16 * std::sin(3.0 * phase) + 0.08 * std::sin(5.0 * phase);
            };
            const auto pulse = [](double phase, double t)
            {
                return std::exp(-8.5 * t) * (0.57 * std::sin(phase) + 0.30 * std::sin(2.0 * phase) +
                                           0.13 * std::sin(4.0 * phase));
            };
            Noise noise;
            std::size_t start = 0;
            for (const Bar& bar : score)
            {
                MixNote(mix, start, barSamples, bar.bass, 0.27, 0.042, 0.065, strings);
                for (unsigned slot = 0; slot < Slots; ++slot)
                {
                    const std::size_t offset = start + slot * EighthNote;
                    if (bar.pulse[slot] != 0)
                    {
                        MixNote(mix, offset, EighthNote, bar.pulse[slot], slot == 0 ? 0.25 : 0.19,
                                0.007, 0.036, pulse);
                    }
                    if (slot == 0 || slot == 3 || slot == 6)
                    {
                        double low = 0.0;
                        const auto drum = [&noise, &low](double phase, double t)
                        {
                            low += 0.12 * (noise.Next() - low);
                            phase += 7.0 * (1.0 - std::exp(-32.0 * t));
                            return 0.76 * std::sin(phase) * std::exp(-17.0 * t) +
                                   0.24 * low * std::exp(-30.0 * t);
                        };
                        MixNote(mix, offset, EighthNote, 33, slot == 0 ? 0.23 : 0.17, 0.004, 0.035, drum);
                    }
                }
                start += barSamples;
            }
            return ToPcm(mix);
        }
    }

    struct Engine::Impl
    {
        struct EngineEvents : IXAudio2EngineCallback
        {
            std::atomic<HRESULT> critical{S_OK};

            void STDMETHODCALLTYPE OnProcessingPassStart() override
            {
            }

            void STDMETHODCALLTYPE OnProcessingPassEnd() override
            {
            }

            void STDMETHODCALLTYPE OnCriticalError(HRESULT error) override
            {
                critical.store(error, std::memory_order_release);
            }
        } events;

        struct Voice
        {
            IXAudio2SourceVoice* source = nullptr;
            bool busy = false;
            bool spatial = false;
            double x = 0;
            double y = 0;
            float gain = 0;
        };

        IXAudio2* backend = nullptr;
        IXAudio2MasteringVoice* master = nullptr;
        std::array<Voice, EffectVoices> voices;
        std::array<IXAudio2SourceVoice*, LoopVoices> loops = {};
        std::array<Pcm, EffectClips> effects;
        std::array<Pcm, LoopVoices> beds;
        std::array<float, LoopVoices> levels = {};
        std::array<float, EffectClips> cooldown = {};
        Context context;
        Noise random;
        float activityTimer = 7.0f;
        bool comOwned = false;
        bool callbackRegistered = false;
        bool cached = false;
        bool initialized = false;
        bool failed = false;
        bool muted = false;

        bool Check(HRESULT result, const char* operation)
        {
            if (FAILED(result))
            {
                LogFailure(operation, result);
                failed = true;
                return false;
            }
            return true;
        }

        bool Healthy()
        {
            const HRESULT critical = events.critical.exchange(S_OK, std::memory_order_acq_rel);
            if (FAILED(critical))
            {
                LogFailure("XAudio2 critical device error; audio disabled", critical);
                failed = true;
            }
            if (failed)
            {
                Shutdown();
            }
            return initialized;
        }

        bool CanHear() const
        {
            return context.audible && !muted;
        }

        bool StopVoice(Voice& voice)
        {
            const bool stopped = Check(voice.source->Stop(0), "SourceVoice::Stop");
            const bool flushed = Check(voice.source->FlushSourceBuffers(), "SourceVoice::FlushSourceBuffers");
            voice.busy = false;
            return stopped && flushed;
        }

        void StopEffects()
        {
            for (Voice& voice : voices)
            {
                if (voice.busy)
                {
                    StopVoice(voice);
                }
            }
        }

        void Silence()
        {
            // Independent of dt: minimization calls Update(0, audible=false).
            Check(master->SetVolume(0.0f), "MasteringVoice::SetVolume(silence)");
            StopEffects();
            for (unsigned i = 0; i < LoopVoices; ++i)
            {
                levels[i] = 0.0f;
                Check(loops[i]->SetVolume(0.0f), "LoopVoice::SetVolume(silence)");
            }
        }

        void Shutdown()
        {
            initialized = false;
            if (backend)
            {
                backend->StopEngine();
            }
            // Destroy voices before their immutable PCM caches, callbacks or engine.
            for (Voice& voice : voices)
            {
                if (voice.source)
                {
                    Check(voice.source->Stop(0), "SourceVoice::Stop(shutdown)");
                    Check(voice.source->FlushSourceBuffers(), "SourceVoice::FlushSourceBuffers(shutdown)");
                    voice.source->DestroyVoice();
                    voice = Voice{};
                }
            }
            for (IXAudio2SourceVoice*& loop : loops)
            {
                if (loop)
                {
                    Check(loop->Stop(0), "LoopVoice::Stop(shutdown)");
                    Check(loop->FlushSourceBuffers(), "LoopVoice::FlushSourceBuffers(shutdown)");
                    loop->DestroyVoice();
                    loop = nullptr;
                }
            }
            if (master)
            {
                master->DestroyVoice();
                master = nullptr;
            }
            if (backend)
            {
                if (callbackRegistered)
                {
                    backend->UnregisterForCallbacks(&events);
                }
                backend->Release();
                backend = nullptr;
            }
            callbackRegistered = false;
            if (comOwned)
            {
                CoUninitialize();
                comOwned = false;
            }
            levels.fill(0.0f);
            cooldown.fill(0.0f);
        }

        bool Initialize()
        {
            if (initialized)
            {
                return Healthy();
            }
            Shutdown();
            failed = false;
            events.critical.store(S_OK, std::memory_order_release);
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            comOwned = com == S_OK || com == S_FALSE;
            if (com == RPC_E_CHANGED_MODE)
            {
                std::fputs("[Audio] COM apartment already initialized; using existing apartment.\n", stdout);
            }
            else if (!Check(com, "CoInitializeEx"))
            {
                Shutdown();
                return false;
            }
            if (!Check(XAudio2Create(&backend, 0, XAUDIO2_DEFAULT_PROCESSOR), "XAudio2Create") ||
                !Check(backend->RegisterForCallbacks(&events), "RegisterForCallbacks"))
            {
                Shutdown();
                return false;
            }
            callbackRegistered = true;
            if (!Check(backend->CreateMasteringVoice(&master, 2, SampleRate), "CreateMasteringVoice(stereo)") ||
                !Check(master->SetVolume(0.0f), "MasteringVoice::SetVolume(initial)"))
            {
                Shutdown();
                return false;
            }
            try
            {
                if (!cached)
                {
                    for (unsigned i = 0; i < EffectClips; ++i)
                    {
                        effects[i] = MakeEffect(i);
                    }
                    for (unsigned i = 0; i < AmbientLoops; ++i)
                    {
                        beds[i] = MakeAmbientLoop(i);
                    }
                    beds[VillageMusic] = MakeVillageMusic();
                    beds[WildernessMusic] = MakeWildernessMusic();
                    beds[BattleMusic] = MakeBattleMusic();
                    cached = true;
                }
            }
            catch (const std::exception& error)
            {
                std::fprintf(stderr, "[Audio] Procedural PCM initialization failed: %s\n", error.what());
                Shutdown();
                return false;
            }
            WAVEFORMATEX format = {};
            format.wFormatTag = WAVE_FORMAT_PCM;
            format.nChannels = 1;
            format.nSamplesPerSec = SampleRate;
            format.wBitsPerSample = 16;
            format.nBlockAlign = 2;
            format.nAvgBytesPerSec = SampleRate * format.nBlockAlign;
            for (Voice& voice : voices)
            {
                if (!Check(backend->CreateSourceVoice(&voice.source, &format, 0, 1.0f), "CreateSourceVoice(effect)"))
                {
                    Shutdown();
                    return false;
                }
            }
            const float center[2] = {0.70710678f, 0.70710678f};
            for (unsigned i = 0; i < LoopVoices; ++i)
            {
                if (!Check(backend->CreateSourceVoice(&loops[i], &format, 0, 1.0f), "CreateSourceVoice(loop)"))
                {
                    Shutdown();
                    return false;
                }
                XAUDIO2_BUFFER buffer = {};
                buffer.AudioBytes = static_cast<UINT32>(beds[i].size() * sizeof(std::int16_t));
                buffer.pAudioData = reinterpret_cast<const BYTE*>(beds[i].data());
                buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
                if (!Check(loops[i]->SetVolume(0.0f), "LoopVoice::SetVolume(initial)") ||
                    !Check(loops[i]->SetOutputMatrix(master, 1, 2, center), "LoopVoice::SetOutputMatrix") ||
                    !Check(loops[i]->SubmitSourceBuffer(&buffer), "LoopVoice::SubmitSourceBuffer") ||
                    !Check(loops[i]->Start(0), "LoopVoice::Start"))
                {
                    Shutdown();
                    return false;
                }
            }
            activityTimer = 7.0f;
            initialized = true;
            Check(master->SetVolume(CanHear() ? 0.75f : 0.0f), "MasteringVoice::SetVolume(ready)");
            if (!Healthy())
            {
                return false;
            }
            std::fprintf(
                stdout,
                "[Audio] Windows SDK XAudio2 native; 24kHz mono PCM -> stereo master; %u effect voices (%u reserved for player hit and affinity) + %u loops; procedural cache ready.\n",
                EffectVoices,
                2u,
                LoopVoices
            );
            return true;
        }

        void Reclaim()
        {
            for (Voice& voice : voices)
            {
                if (voice.busy)
                {
                    XAUDIO2_VOICE_STATE state = {};
                    voice.source->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
                    if (state.BuffersQueued == 0)
                    {
                        Check(voice.source->Stop(0), "SourceVoice::Stop(reclaim)");
                        voice.busy = false;
                    }
                }
            }
        }

        bool Position(Voice& voice)
        {
            float pan = 0.0f;
            float attenuation = 1.0f;
            if (voice.spatial)
            {
                const double dx = voice.x - context.listenerX;
                const double dy = voice.y - context.listenerY;
                const double distance = std::hypot(dx, dy);
                if (!std::isfinite(distance))
                {
                    return StopVoice(voice);
                }
                const float remaining = Unit(static_cast<float>(1.0 - distance / Reach));
                attenuation = remaining * remaining;
                const double screenX = dx * IsometricView::AxisX - dy * IsometricView::AxisY;
                pan = static_cast<float>((std::max)(-1.0, (std::min)(1.0, screenX / (Reach * 0.85))));
            }
            const double angle = (pan + 1.0) * Pi * 0.25;
            const float matrix[2] = {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
            return Check(voice.source->SetOutputMatrix(master, 1, 2, matrix), "SourceVoice::SetOutputMatrix") &&
                   Check(voice.source->SetVolume(voice.gain * attenuation), "SourceVoice::SetVolume");
        }

        bool StartEffect(unsigned clip, bool player, bool spatial, double x, double y, float gain)
        {
            Reclaim();
            if (failed)
            {
                return false;
            }
            Voice* selected = nullptr;
            if (player && !voices[PlayerVoice].busy)
            {
                selected = &voices[PlayerVoice];
            }
            if (clip == AffinityClip && !voices[AffinityVoice].busy)
            {
                selected = &voices[AffinityVoice];
            }
            for (unsigned i = 0; !selected && i < AffinityVoice; ++i)
            {
                if (!voices[i].busy)
                {
                    selected = &voices[i];
                }
            }
            if (!selected)
            {
                return false;
            }
            Voice& voice = *selected;
            voice.spatial = spatial;
            voice.x = x;
            voice.y = y;
            voice.gain = gain;
            XAUDIO2_BUFFER buffer = {};
            buffer.Flags = XAUDIO2_END_OF_STREAM;
            buffer.AudioBytes = static_cast<UINT32>(effects[clip].size() * sizeof(std::int16_t));
            buffer.pAudioData = reinterpret_cast<const BYTE*>(effects[clip].data());
            if (!Position(voice) ||
                !Check(voice.source->SubmitSourceBuffer(&buffer), "SourceVoice::SubmitSourceBuffer") ||
                !Check(voice.source->Start(0), "SourceVoice::Start"))
            {
                return false;
            }
            voice.busy = true;
            return true;
        }

        void Update(float dt, const Context& next)
        {
            const bool sceneChanged = context.scene != next.scene;
            context = next;
            context.village = Unit(next.village);
            context.danger = Unit(next.danger);
            context.activity = Unit(next.activity);
            if (!Healthy())
            {
                return;
            }
            if (sceneChanged)
            {
                StopEffects();
                cooldown.fill(0.0f);
                activityTimer = 7.0f;
                if (!Healthy())
                {
                    return;
                }
            }
            const float elapsed = std::isfinite(dt) ? (std::max)(0.0f, (std::min)(dt, 30.0f)) : 0.0f;
            for (float& remaining : cooldown)
            {
                remaining = (std::max)(0.0f, remaining - elapsed);
            }
            if (!CanHear())
            {
                Silence();
                Healthy();
                return;
            }
            Check(master->SetVolume(0.75f), "MasteringVoice::SetVolume");
            Reclaim();
            for (Voice& voice : voices)
            {
                if (voice.busy)
                {
                    Position(voice);
                }
            }
            const float village = context.village;
            const float danger = context.danger;
            const bool battle = context.scene != 0;

            const struct
            {
                float level, gain;
            } mix[LoopVoices] = {
                {village * (1.0f - danger), 0.115f},
                {0.28f + 0.72f * village, 0.085f},
                {village * danger, 0.125f},
                {battle ? 0.0f : village, 0.48f},
                {battle ? 0.0f : 1.0f - village, 0.46f},
                {battle ? 1.0f : 0.0f, 0.50f}
            };

            const float ambientStep = elapsed / 2.0f;
            // A long frame still leaves time for the music transition to be audible.
            const float musicStep = (std::min)(elapsed, 0.1f) / 1.6f;
            for (unsigned i = 0; i < LoopVoices; ++i)
            {
                levels[i] = Approach(levels[i], mix[i].level, i < AmbientLoops ? ambientStep : musicStep);
                Check(loops[i]->SetVolume(levels[i] * mix[i].gain), "LoopVoice::SetVolume(fade)");
            }
            activityTimer -= elapsed;
            if (activityTimer <= 0.0f)
            {
                activityTimer = 5.0f + 7.0f * (random.Next() * 0.5f + 0.5f);
                const float chance = context.activity * village * (1.0f - 0.65f * danger);
                if (random.Next() * 0.5f + 0.5f < chance)
                {
                    const unsigned clip = random.Next() > 0.35f ? 4u : 5u;
                    if (std::isfinite(context.listenerX) && std::isfinite(context.listenerY))
                    {
                        StartEffect(
                            clip,
                            false,
                            true,
                            context.listenerX + random.Next() * 190.0,
                            context.listenerY + random.Next() * 190.0,
                            clip == 4 ? 0.13f : 0.19f
                        );
                    }
                }
            }
            Healthy();
        }

        void Play(Cue cue, double x, double y)
        {
            if (!Healthy() || !CanHear())
            {
                return;
            }
            struct Effect
            {
                unsigned clip;
                float gain;
                float delay;
            };
            Effect effect;
            switch (cue)
            {
                case Cue::Attack:
                    effect = {0, 0.55f, 0.04f};
                    break;
                case Cue::MonsterHit:
                    effect = {1, 0.62f, 0.055f};
                    break;
                case Cue::PlayerHurt:
                    effect = {2, 0.78f, 0.10f};
                    break;
                case Cue::ResidentHurt:
                    effect = {3, 0.64f, 0.085f};
                    break;
                case Cue::AffinityGain:
                    effect = {AffinityClip, 0.83f, 0.22f};
                    break;
                default:
                    return;
            }
            const bool player = cue == Cue::PlayerHurt;
            const bool centered = player || cue == Cue::AffinityGain;
            if (!centered)
            {
                if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(context.listenerX) ||
                    !std::isfinite(context.listenerY) ||
                    std::hypot(x - context.listenerX, y - context.listenerY) >= Reach)
                {
                    return;
                }
            }
            if (cooldown[effect.clip] > 0.0f)
            {
                return;
            }
            if (StartEffect(effect.clip, player, !centered, x, y, effect.gain))
            {
                cooldown[effect.clip] = effect.delay;
            }
            Healthy();
        }
    };

    Engine::Engine()
        : impl_(new Impl)
    {
    }

    Engine::~Engine()
    {
        Shutdown();
    }

    bool Engine::Initialize()
    {
        return impl_->Initialize();
    }

    void Engine::Shutdown()
    {
        impl_->Shutdown();
    }

    void Engine::Update(float dt, const Context& context)
    {
        impl_->Update(dt, context);
    }

    void Engine::Play(Cue cue, double x, double y)
    {
        impl_->Play(cue, x, y);
    }

    void Engine::ToggleMute()
    {
        if (!impl_->Healthy())
        {
            impl_->muted = false;
            if (!Initialize())
            {
                std::fputs(
                    "[Audio] Output is unavailable. Check the Windows output device, then press F9 to retry.\n",
                    stderr
                );
            }
            return;
        }
        impl_->muted = !impl_->muted;
        std::fprintf(stdout, "[Audio] %s\n", impl_->muted ? "Muted" : "Unmuted");
        if (!impl_->CanHear())
        {
            impl_->Silence();
        }
        else
        {
            impl_->Check(impl_->master->SetVolume(0.75f), "MasteringVoice::SetVolume(unmute)");
        }
        impl_->Healthy();
    }
}
