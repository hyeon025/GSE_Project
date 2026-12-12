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
        constexpr unsigned EffectVoices = 21;
        constexpr unsigned AmbientLoops = 3;
        constexpr unsigned VillageMusic = AmbientLoops;
        constexpr unsigned WildernessMusic = VillageMusic + 1;
        constexpr unsigned BattleMusic = WildernessMusic + 1;
        constexpr unsigned RaidCaptainMusic = BattleMusic + 1;
        constexpr unsigned AbelonMusic = RaidCaptainMusic + 1;
        constexpr unsigned EnochMusic = AbelonMusic + 1;
        constexpr unsigned LoopVoices = EnochMusic + 1;
        constexpr unsigned PlayerVoice = EffectVoices - 1;
        constexpr unsigned AffinityVoice = PlayerVoice - 1;
        constexpr unsigned BossVoice = AffinityVoice - 1;
        constexpr unsigned AffinityClip = 6;
        constexpr unsigned BossAreaImpactClip = AffinityClip + 1;
        constexpr unsigned BossProjectileAttackClip = BossAreaImpactClip + 1;
        constexpr unsigned PickupClip = BossProjectileAttackClip + 1;
        constexpr unsigned TradeClip = PickupClip + 1;
        constexpr unsigned ConsumeClip = TradeClip + 1;
        constexpr unsigned EquipClip = ConsumeClip + 1;
        constexpr unsigned GrowthClip = EquipClip + 1;
        constexpr unsigned EffectClips = GrowthClip + 1;
        constexpr unsigned EighthNote = SampleRate / 4;
        constexpr double Pi = 3.14159265358979323846;
        constexpr double Reach = 650.0;
        constexpr double BossReach = 1100.0;
        // Calibrated against the full village loop, before stereo panning.
        constexpr float MusicGains[] = {0.49f, 0.54f, 0.65f, 0.60f, 0.64f, 0.64f};
        static_assert(sizeof(MusicGains) / sizeof(float) == LoopVoices - VillageMusic, "Missing music gain");

        float MusicVolume(unsigned track, float power, float duck)
        {
            const float gain = MusicGains[track - VillageMusic];
            return std::sqrt(power) * gain * (track >= BattleMusic ? duck : 1.f);
        }

        bool IsBossEffect(unsigned clip)
        {
            return clip == BossAreaImpactClip || clip == BossProjectileAttackClip;
        }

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

        void AddRockfall(std::vector<double>& mix)
        {
            Noise debris;
            debris.state = 0x8ED71A35u;
            // A few large slabs break first, then smaller stones scatter.
            for (int rock = 0; rock < 42; ++rock)
            {
                const double progress = rock / 41.0;
                const double start = .024 + .93 * progress * progress + .012 * debris.Next();
                const double mass = (1.0 - progress) * (.72 + .28 * debris.Next());
                const double pitch = 92.0 + 440.0 * (1.0 - mass) + 44.0 * debris.Next();
                const double decay = .018 + .058 * mass;
                const double gain = (.035 + .12 * mass) * (1.0 + 1.8 * progress) *
                                    (rock % 7 == 0 ? 1.9 : 1.0);
                const auto first = static_cast<std::size_t>(start * SampleRate);
                double body = 0;
                for (std::size_t i = first; i < mix.size(); ++i)
                {
                    const double t = static_cast<double>(i - first) / SampleRate;
                    if (t > decay * 6) break;
                    const double grain = debris.Next();
                    body += .28 * (grain - body);
                    const double phase = 2 * Pi * pitch * t;
                    const double snap = (grain - body) * std::exp(-145 * t);
                    const double resonance = .46 * std::sin(phase) + .21 * std::sin(2.37 * phase);
                    mix[i] += gain * (std::min)(1.0, t / .0007) * std::exp(-t / decay) *
                              (snap + 1.5 * body + resonance);
                }
            }
        }

        Pcm MakeBossAreaImpact(double duration)
        {
            struct Reflection
            {
                std::size_t delay;
                double gain;
            };
            constexpr Reflection reflections[] = {
                {SampleRate * 29 / 1000, 0.19},
                {SampleRate * 67 / 1000, 0.11},
                {SampleRate * 121 / 1000, 0.07},
            };
            const auto samples = static_cast<std::size_t>(duration * SampleRate);
            std::vector<double> mix(samples);
            AddRockfall(mix);
            std::vector<double> room(samples);
            Noise noise;
            double crackHigh = 0.0;
            double crackLow = 0.0;
            double groundNoise = 0.0;
            double hammerPhase = 0.0;
            double rollPhase = 0.0;
            double reflection = 0.0;
            double peak = 0.0;
            for (std::size_t i = 0; i < samples; ++i)
            {
                const double t = static_cast<double>(i) / SampleRate;
                const double n = noise.Next();
                crackHigh += 0.68 * (n - crackHigh);
                crackLow += 0.24 * (n - crackLow);
                groundNoise += 0.055 * (n - groundNoise);

                const double crack = (crackHigh - crackLow) * 1.35 * std::exp(-65.0 * t);

                hammerPhase += 2.0 * Pi * (51.0 + 86.0 * std::exp(-43.0 * t)) / SampleRate;
                const double hammer = 0.69 * std::sin(hammerPhase) * std::exp(-12.0 * t) +
                    0.29 * std::sin(2.0 * Pi * 168.0 * t) * std::exp(-18.0 * t) +
                    0.21 * std::sin(2.0 * Pi * 276.0 * t) * std::exp(-30.0 * t);

                rollPhase += 2.0 * Pi * (38.0 + 26.0 * std::exp(-9.0 * t)) / SampleRate;
                const double rollEnvelope = (1.0 - std::exp(-42.0 * t)) * std::exp(-3.1 * t) *
                    (0.72 + 0.28 * std::sin(2.0 * Pi * 12.0 * t));
                const double roll = rollEnvelope * (0.26 * std::sin(rollPhase) +
                    0.15 * std::sin(2.05 * rollPhase) + 0.09 * std::sin(3.12 * rollPhase) + 0.95 * groundNoise);

                const double attack = (std::min)(1.0, t / 0.0004);
                // A second, lower collapse follows the initial fracture.
                const double delay = (std::max)(0.0, t - .16);
                const double settling = (1.0 - std::exp(-60.0 * delay)) * std::exp(-5.0 * delay);
                const double collapse = settling * (1.1 * groundNoise + .21 * std::sin(rollPhase) +
                                                    .13 * std::sin(2.63 * rollPhase));
                const double ground = attack * (hammer + roll) + collapse + mix[i];
                reflection += 0.12 * (ground + attack * 0.30 * crack - reflection);
                room[i] = reflection;
                double value = ground + attack * crack;
                for (const Reflection& tap : reflections)
                {
                    if (i >= tap.delay)
                    {
                        value += tap.gain * room[i - tap.delay];
                    }
                }

                const double tail = (std::min)(1.0, (duration - t) / 0.045);
                mix[i] = value * tail;
                peak = (std::max)(peak, std::abs(mix[i]));
            }

            constexpr double peakCeiling = 0.80;
            const double gain = peakCeiling / (std::max)(peakCeiling, peak);
            Pcm pcm(samples);
            std::transform(mix.begin(), mix.end(), pcm.begin(), [gain](double sample) { return Sample(gain * sample); });
            pcm.back() = 0;
            return pcm;
        }

        Pcm MakeEffect(unsigned kind)
        {
            constexpr double durations[] = {
                0.16, 0.26, 0.44, 0.35, 1.65, 0.34, 0.38, 1.18, 0.29,
                0.20, 0.28, 0.24, 0.23, 0.68
            };
            static_assert(sizeof(durations) / sizeof(double) == EffectClips, "Missing effect duration");
            const double duration = durations[kind];
            if (kind == BossAreaImpactClip)
            {
                return MakeBossAreaImpact(duration);
            }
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
                        // A distant D4 bell, below the two-note affinity chime.
                        value = 0.36 * std::sin(2.0 * Pi * 293.66 * t) * std::exp(-t * 2.7) +
                                0.15 * std::sin(2.0 * Pi * 589.0 * t) * std::exp(-t * 4.2) +
                                0.08 * std::sin(2.0 * Pi * 806.0 * t) * std::exp(-t * 6.5);
                        break;
                    case 5:
                        // A light wooden mallet with a hollow, short-lived resonance.
                        value = 0.36 * std::sin(2.0 * Pi * 238.0 * t) * std::exp(-t * 23.0) +
                                0.32 * low * std::exp(-t * 25.0) +
                                0.19 * std::sin(2.0 * Pi * 542.0 * t) * std::exp(-t * 32.0);
                        break;
                    case AffinityClip:
                        // E5 to A5, with a short overlap and a softer first strike.
                        value = 0.48 * Bell(t, 659.255, 16.0) + 0.63 * Bell(t - 0.095, 880.0, 12.0);
                        break;
                    case BossProjectileAttackClip:
                        // A hard descending launch accent over a short bass and air tail.
                        phase += 2.0 * Pi * (190.0 + 550.0 * std::exp(-41.0 * t)) / SampleRate;
                        value = (0.41 * std::sin(phase) + 0.15 * std::sin(2.03 * phase)) * std::exp(-22.0 * t) +
                                0.19 * std::sin(2.0 * Pi * 148.0 * t) * std::exp(-14.0 * t) +
                                0.18 * (n - low) * std::exp(-25.0 * t);
                        break;
                    case PickupClip:
                        // A quick plucked D5-A5 fifth.
                        value = 0.36 * Bell(t, 587.33, 33.0) + 0.44 * Bell(t - 0.053, 880.0, 25.0);
                        break;
                    case TradeClip:
                        // Two coins strike, then one bounces.
                        value = 0.34 * Bell(t, 1568.0, 32.0) + 0.31 * Bell(t - 0.061, 2093.0, 28.0) +
                                0.22 * Bell(t - 0.108, 1583.0, 24.0) + 0.19 * (n - low) * std::exp(-95.0 * t);
                        break;
                    case ConsumeClip:
                        // A soft rustle and a hollow gulp.
                        phase += 2.0 * Pi * (155.0 + 245.0 * std::exp(-18.0 * t)) / SampleRate;
                        value = 0.36 * low * std::exp(-18.0 * t) +
                                0.42 * std::sin(phase) * (1.0 - std::exp(-42.0 * t)) * std::exp(-15.0 * t);
                        break;
                    case EquipClip:
                        // A buckle slides, then clicks shut.
                        value = 0.24 * (n - low) * std::exp(-32.0 * t) + 0.23 * Bell(t, 1140.0, 49.0) +
                                0.46 * Bell(t - 0.062, 335.0, 31.0) + 0.32 * Bell(t - 0.062, 1820.0, 39.0);
                        break;
                    case GrowthClip:
                        // Let the open fifth ring under the upper D major chord.
                        value = 0.32 * Bell(t, 293.66, 6.5) + 0.31 * Bell(t - 0.068, 440.0, 7.0) +
                                0.32 * Bell(t - 0.136, 587.33, 7.5) + 0.26 * Bell(t - 0.204, 739.99, 8.0) +
                                0.30 * Bell(t - 0.204, 880.0, 8.5);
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

        double LowStrings(double phase, double t)
        {
            const double bow = 0.90 + 0.10 * std::sin(2.0 * Pi * 3.2 * t);
            phase += 0.10 * std::sin(2.0 * Pi * 4.7 * t);
            return bow * (0.53 * std::sin(phase) + 0.24 * std::sin(2.0 * phase) +
                          0.14 * std::sin(3.0 * phase) + 0.09 * std::sin(5.0 * phase));
        }

        double ShortStrings(double phase, double t)
        {
            const double scrape = std::exp(-24.0 * t);
            return std::exp(-4.4 * t) * (0.55 * std::sin(phase) + 0.25 * std::sin(2.0 * phase) +
                                         0.13 * std::sin(3.0 * phase)) +
                   0.07 * scrape * std::sin(7.0 * phase);
        }

        double FeltPiano(double phase, double t)
        {
            // Soft felt leaves the detuned strings ringing after a muted strike.
            const double body = 0.61 * std::sin(phase) + 0.25 * std::sin(1.0024 * phase);
            const double hammer = 0.11 * std::sin(2.003 * phase) + 0.03 * std::sin(3.012 * phase);
            return body * std::exp(-2.8 * t) + hammer * std::exp(-22.0 * t);
        }

        double Brass(double phase, double t)
        {
            const double bloom = 1.0 - std::exp(-7.0 * t);
            phase += 0.075 * bloom * std::sin(2.0 * Pi * 4.1 * t);
            return 0.59 * std::sin(phase) + 0.24 * std::sin(2.0 * phase) +
                   bloom * (0.12 * std::sin(3.0 * phase) + 0.04 * std::sin(4.0 * phase) +
                            0.01 * std::sin(6.0 * phase));
        }

        double ConcertDrum(double phase, double t)
        {
            phase += 5.3 * (1.0 - std::exp(-38.0 * t));
            return 0.67 * std::sin(phase) * std::exp(-5.4 * t) +
                   0.20 * std::sin(1.67 * phase) * std::exp(-10.0 * t) +
                   0.13 * std::sin(3.23 * phase) * std::exp(-22.0 * t);
        }

        Pcm MakeBossMusicPcm(std::vector<float>& mix)
        {
            struct Reflection
            {
                std::size_t delay;
                float gain;
            };
            constexpr Reflection reflections[] = {
                {SampleRate * 29 / 1000, 0.067f}, {SampleRate * 53 / 1000, 0.059f},
                {SampleRate * 89 / 1000, 0.050f}, {SampleRate * 137 / 1000, 0.042f},
                {SampleRate * 211 / 1000, 0.033f}, {SampleRate * 313 / 1000, 0.024f},
                {SampleRate * 461 / 1000, 0.016f},
            };
            std::vector<float> damped(mix.size());
            float filtered = 0.0f;
            // Prime the room filter from the end so reflections carry across the loop seam.
            for (std::size_t i = mix.size() - SampleRate / 100; i < mix.size(); ++i)
            {
                filtered += 0.18f * (mix[i] - filtered);
            }
            for (std::size_t i = 0; i < mix.size(); ++i)
            {
                filtered += 0.18f * (mix[i] - filtered);
                damped[i] = filtered;
            }
            for (const Reflection& reflection : reflections)
            {
                const std::size_t wrap = mix.size() - reflection.delay;
                for (std::size_t i = 0; i < reflection.delay; ++i)
                {
                    mix[i] += reflection.gain * damped[wrap + i];
                }
                for (std::size_t i = reflection.delay; i < mix.size(); ++i)
                {
                    mix[i] += reflection.gain * damped[i - reflection.delay];
                }
            }
            float peak = 0.0f;
            for (float sample : mix)
            {
                peak = (std::max)(peak, std::abs(sample));
            }
            constexpr float peakCeiling = 0.70f;
            const float gain = peakCeiling / (std::max)(peakCeiling, peak);
            Pcm pcm(mix.size());
            std::transform(mix.begin(), mix.end(), pcm.begin(), [gain](float sample) { return Sample(gain * sample); });
            return pcm;
        }

        struct BossBar
        {
            int bass;
            int colorInterval;
            int piano[3];
        };

        struct BossRhythm
        {
            unsigned slots;
            unsigned bassAccents[3];
            unsigned pianoEntries[3];
            unsigned stringEntries[3];
        };

        template <std::size_t Bars>
        Pcm MakeBossMusic(unsigned bpm, const BossRhythm& rhythm, int pedalPitch, const BossBar (&score)[Bars])
        {
            constexpr std::size_t samplesPerMinute = SampleRate * 60;
            const std::size_t slotSamples = (samplesPerMinute + bpm) / (2 * bpm);
            const std::size_t barSamples = rhythm.slots * slotSamples;
            std::vector<float> mix(Bars * barSamples);
            Noise noise;

            for (std::size_t i = 0; i < Bars; ++i)
            {
                const BossBar& bar = score[i];
                const std::size_t start = i * barSamples;
                const bool turnaround = i + 1 == Bars;
                const bool build = i >= 4 && !turnaround;
                const bool rise = i >= 7 && !turnaround;
                const bool climax = i >= Bars - 4 && !turnaround;

                for (unsigned accent = 0; accent < 3; ++accent)
                {
                    const unsigned slot = rhythm.bassAccents[accent];
                    const unsigned next = accent == 2 ? rhythm.slots : rhythm.bassAccents[accent + 1];
                    if (!turnaround || accent < 2)
                    {
                        const int pitch = accent == 2 ? bar.bass + 12 : bar.bass;
                        MixNote(mix, start + slot * slotSamples, (next - slot) * slotSamples * 4 / 5,
                                pitch, accent == 0 ? 0.24 : 0.16, 0.024, 0.085, LowStrings);
                    }

                    const unsigned pianoSlot = rhythm.pianoEntries[accent];
                    if (bar.piano[accent] != 0)
                    {
                        const unsigned length = (std::min)(3u, rhythm.slots - pianoSlot);
                        MixNote(mix, start + pianoSlot * slotSamples, length * slotSamples,
                                bar.piano[accent] - 12, accent == 0 ? 0.15 : 0.11, 0.007, 0.14, FeltPiano);
                    }

                    if (build && (rise || accent < 2))
                    {
                        const unsigned stringSlot = rhythm.stringEntries[accent];
                        const int interval = accent == 1 ? bar.colorInterval : 0;
                        MixNote(mix, start + stringSlot * slotSamples, slotSamples / 2,
                                bar.bass + 12 + interval, accent == 1 ? 0.15 : 0.11,
                                0.011, 0.045, ShortStrings);
                    }

                    const bool drumHit = (accent == 0 && (rise || (build && i % 2 == 0))) ||
                                         (climax && accent != 0);
                    if (drumHit)
                    {
                        const unsigned length = (std::min)(2u, rhythm.slots - slot);
                        double membrane = 0.0;
                        const auto drum = [&noise, &membrane](double phase, double t)
                        {
                            membrane += 0.16 * (noise.Next() - membrane);
                            return ConcertDrum(phase, t) + 0.30 * membrane * std::exp(-15.0 * t);
                        };
                        MixNote(mix, start + slot * slotSamples, length * slotSamples,
                                30 + 3 * static_cast<int>(accent), accent == 0 ? 0.33 : 0.23, 0.005, 0.11, drum);
                    }
                }

                if (i >= 2 && !turnaround)
                {
                    // Hold each boss's dissonance against the changing bass line.
                    MixNote(mix, start, barSamples, pedalPitch, build ? 0.10 : 0.065, 0.27, 0.25, LowStrings);
                }
                if (rise)
                {
                    MixNote(mix, start, barSamples, bar.bass, 0.19, 0.26, 0.24, Brass);
                }
                if (climax)
                {
                    const std::size_t answer = rhythm.bassAccents[1] * slotSamples;
                    MixNote(mix, start, barSamples, bar.bass + 12, 0.15, 0.16, 0.23, Brass);
                    MixNote(mix, start + answer, barSamples - answer, bar.bass + 12 + bar.colorInterval,
                            0.12, 0.19, 0.21, Brass);
                }
            }
            return MakeBossMusicPcm(mix);
        }

        Pcm MakeRaidCaptainMusic()
        {
            // 4/4 march. A D-flat piano jab over C returns above heavier, staggered downbeats.
            constexpr BossRhythm rhythm = {8, {0, 4, 6}, {1, 4, 7}, {2, 3, 6}};
            constexpr BossBar score[] = {
                {36,  1, {72, 73,  0}},
                {36,  3, {72, 67, 73}},
                {37,  6, {73, 67,  0}},
                {31,  6, {70, 73, 71}},

                {36,  1, {72, 73, 67}},
                {36,  3, {75, 73, 72}},
                {32,  7, {68, 75, 73}},
                {37,  6, {73, 79, 76}},

                {36,  3, {84, 79, 85}},
                {32,  7, {80, 75, 73}},
                {37,  6, {85, 79, 76}},
                {31,  6, {73, 71,  0}},
            };
            return MakeBossMusic(84, rhythm, 49, score); // D-flat pedal
        }

        Pcm MakeAbelonMusic()
        {
            // 3/4 lament. An exposed A to B-flat sigh widens into falling piano phrases and brass.
            constexpr BossRhythm rhythm = {6, {0, 2, 4}, {0, 3, 5}, {1, 3, 4}};
            constexpr BossBar score[] = {
                {33,  1, {69, 70,  0}},
                {33,  3, {76, 72,  0}},
                {29,  7, {77, 76, 69}},
                {28,  4, {71, 68,  0}},

                {33,  1, {81, 82, 76}},
                {34,  6, {77, 76, 70}},
                {29,  7, {81, 77, 72}},
                {28,  4, {76, 71, 68}},

                {33,  3, {84, 83, 76}},
                {31,  3, {82, 79, 74}},
                {29,  7, {81, 77, 76}},
                {34,  6, {82, 76, 73}},

                {33,  3, {88, 84, 81}},
                {29,  7, {89, 88, 84}},
                {34,  6, {82, 76, 73}},
                {28,  4, {71, 68,  0}},
            };
            return MakeBossMusic(80, rhythm, 46, score); // B-flat pedal
        }

        Pcm MakeEnochMusic()
        {
            // 7/8 in 3+2+2. The clipped F to B piano figure becomes a descending tritone sequence.
            constexpr BossRhythm rhythm = {7, {0, 3, 5}, {1, 2, 5}, {2, 4, 6}};
            constexpr BossBar score[] = {
                {29,  6, {65, 71,  0}},
                {29,  6, {65, 71, 64}},
                {30,  6, {66, 72,  0}},
                {29,  1, {65, 66, 60}},

                {29,  6, {65, 71, 77}},
                {35,  6, {71, 77, 70}},
                {30,  6, {66, 72, 78}},
                {28,  1, {64, 65, 71}},

                {29,  6, {77, 83, 76}},
                {32,  6, {80, 86, 77}},

                {30,  6, {84, 78, 72}},
                {35,  6, {83, 77, 71}},
                {29,  6, {82, 76, 70}},
                {28,  1, {64, 65,  0}},
            };
            return MakeBossMusic(88, rhythm, 47, score); // B tritone pedal
        }

        unsigned BattleTrack(BattleScore score)
        {
            switch (score)
            {
                case BattleScore::RaidCaptain: return RaidCaptainMusic;
                case BattleScore::Abelon: return AbelonMusic;
                case BattleScore::Enoch: return EnochMusic;
                case BattleScore::Interlude: return LoopVoices;
                case BattleScore::Regular: return BattleMusic;
            }
            return BattleMusic;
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
            bool bossEffect = false;
            double x = 0;
            double y = 0;
            float gain = 0;
            double reach = Reach;
        };

        IXAudio2* backend = nullptr;
        IXAudio2MasteringVoice* master = nullptr;
        std::array<Voice, EffectVoices> voices;
        std::array<IXAudio2SourceVoice*, LoopVoices> loops = {};
        std::array<Pcm, EffectClips> effects;
        std::array<Pcm, LoopVoices> beds;
        std::array<float, LoopVoices> levels = {};
        std::array<float, EffectClips> cooldown = {};
        std::array<bool, 2> bossCueReported = {};
        Context context;
        Noise random;
        float activityTimer = 7.0f;
        float bossDuckTime = 0.f;
        unsigned selectedBossTrack = LoopVoices;
        bool comOwned = false;
        bool callbackRegistered = false;
        bool cached = false;
        bool initialized = false;
        bool failed = false;
        bool muted = false;
        int volumePercent = 75;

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

        float MasterGain() const
        {
            return CanHear() ? volumePercent / 100.0f : 0.0f;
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
            bossDuckTime = 0.f;
            for (unsigned i = 0; i < LoopVoices; ++i)
            {
                levels[i] = 0.0f;
                Check(loops[i]->SetVolume(0.0f), "LoopVoice::SetVolume(silence)");
            }
        }

        void Shutdown()
        {
            initialized = false;
            selectedBossTrack = LoopVoices;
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

        bool StartLoop(unsigned index)
        {
            XAUDIO2_BUFFER buffer = {};
            buffer.AudioBytes = static_cast<UINT32>(beds[index].size() * sizeof(std::int16_t));
            buffer.pAudioData = reinterpret_cast<const BYTE*>(beds[index].data());
            buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
            return Check(loops[index]->SubmitSourceBuffer(&buffer), "LoopVoice::SubmitSourceBuffer") &&
                   Check(loops[index]->Start(0), "LoopVoice::Start");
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
                    beds[RaidCaptainMusic] = MakeRaidCaptainMusic();
                    beds[AbelonMusic] = MakeAbelonMusic();
                    beds[EnochMusic] = MakeEnochMusic();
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
                if (!Check(loops[i]->SetVolume(0.0f), "LoopVoice::SetVolume(initial)") ||
                    !Check(loops[i]->SetOutputMatrix(master, 1, 2, center), "LoopVoice::SetOutputMatrix") ||
                    (i < RaidCaptainMusic && !StartLoop(i)))
                {
                    Shutdown();
                    return false;
                }
            }
            activityTimer = 7.0f;
            initialized = true;
            Check(master->SetVolume(MasterGain()), "MasteringVoice::SetVolume(ready)");
            if (!Healthy())
            {
                return false;
            }
            std::fprintf(
                stdout,
                "[Audio] Windows SDK XAudio2 native; 24kHz mono PCM -> stereo master; %u effect voices (%u reserved for player hit, affinity and boss attacks) + %u loops; procedural cache ready.\n",
                EffectVoices,
                3u,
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
                const float remaining = Unit(static_cast<float>(1.0 - distance / voice.reach));
                if (voice.bossEffect)
                {
                    attenuation = .68f + .32f * remaining * remaining;
                }
                else
                {
                    attenuation = remaining * remaining * (3.f - 2.f * remaining);
                }
                const double screenX = dx * IsometricView::AxisX - dy * IsometricView::AxisY;
                pan = static_cast<float>((std::max)(-1.0, (std::min)(1.0, screenX / (voice.reach * 0.85))));
            }
            const double angle = (pan + 1.0) * Pi * 0.25;
            const float matrix[2] = {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
            return Check(voice.source->SetOutputMatrix(master, 1, 2, matrix), "SourceVoice::SetOutputMatrix") &&
                   Check(voice.source->SetVolume(voice.gain * attenuation), "SourceVoice::SetVolume");
        }

        bool StartEffect(unsigned clip, bool player, bool spatial, double x, double y, float gain,
                         double reach = Reach)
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
            if (IsBossEffect(clip) && !voices[BossVoice].busy)
            {
                selected = &voices[BossVoice];
            }
            for (unsigned i = 0; !selected && i < BossVoice; ++i)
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
            voice.bossEffect = IsBossEffect(clip);
            voice.x = x;
            voice.y = y;
            voice.gain = gain;
            voice.reach = reach;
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

        float BossMusicDuckGain() const
        {
            return 1.f - .12f * Unit(bossDuckTime / .29f);
        }

        void DuckForBossEffect()
        {
            bossDuckTime = .38f;
            const float duck = BossMusicDuckGain();
            for (unsigned i = BattleMusic; i < LoopVoices; ++i)
            {
                if (levels[i] > 0)
                {
                    Check(loops[i]->SetVolume(MusicVolume(i, levels[i], duck)), "LoopVoice::SetVolume(boss effect)");
                }
            }
        }

        void Update(float dt, const Context& next)
        {
            const bool sceneChanged = context.scene != next.scene;
            const float previousDuck = BossMusicDuckGain();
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
                bossDuckTime = 0.f;
                selectedBossTrack = LoopVoices;
                cooldown.fill(0.0f);
                activityTimer = 7.0f;
                if (!Healthy())
                {
                    return;
                }
            }
            const float elapsed = std::isfinite(dt) ? (std::max)(0.0f, (std::min)(dt, 30.0f)) : 0.0f;
            bossDuckTime = (std::max)(0.f, bossDuckTime - elapsed);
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
            Check(master->SetVolume(MasterGain()), "MasteringVoice::SetVolume");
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
            const unsigned battleTrack = battle ? BattleTrack(context.battleScore) : LoopVoices;
            if (battleTrack != selectedBossTrack)
            {
                selectedBossTrack = battleTrack;
                if (battleTrack >= RaidCaptainMusic && battleTrack < LoopVoices)
                {
                    auto* voice = loops[battleTrack];
                    levels[battleTrack] = 0.f;
                    if (!Check(voice->SetVolume(0.f), "LoopVoice::SetVolume(boss intro)") ||
                        !Check(voice->Stop(0), "LoopVoice::Stop(boss intro)") ||
                        !Check(voice->FlushSourceBuffers(), "LoopVoice::FlushSourceBuffers(boss intro)") ||
                        !StartLoop(battleTrack))
                    {
                        Healthy();
                        return;
                    }
                }
            }

            const float ambience[AmbientLoops] = {
                village * (1.f - danger) * .085f,
                (context.indoors ? .22f : .45f + .55f * village) * .125f,
                village * danger * .095f
            };
            for (unsigned i = 0; i < AmbientLoops; ++i)
            {
                const float level = Approach(levels[i], battle ? 0.f : ambience[i], elapsed * .0625f);
                if (level != levels[i])
                {
                    levels[i] = level;
                    Check(loops[i]->SetVolume(level), "LoopVoice::SetVolume(ambient)");
                }
            }

            // Move all music tracks by the same fraction, even when entering
            // battle midway through a village/wilderness crossfade.
            std::array<float, LoopVoices> target = {};
            if (!battle)
            {
                target[VillageMusic] = village;
                target[WildernessMusic] = 1.f - village;
            }
            else if (battleTrack < LoopVoices)
            {
                target[battleTrack] = 1.f;
            }
            float largestChange = 0.f;
            for (unsigned i = VillageMusic; i < LoopVoices; ++i)
            {
                largestChange = (std::max)(largestChange, std::abs(target[i] - levels[i]));
            }
            const float duration = battle && battleTrack != BattleMusic ? .25f : 1.6f;
            const float step = (std::min)(elapsed, .1f) / duration;
            const float blend = largestChange > step ? step / largestChange : 1.f;
            const float duck = BossMusicDuckGain();
            for (unsigned i = VillageMusic; i < LoopVoices; ++i)
            {
                const float level = blend == 1.f ? target[i] : levels[i] + (target[i] - levels[i]) * blend;
                if (level != levels[i] || (i >= BattleMusic && level > 0.f && duck != previousDuck))
                {
                    levels[i] = level;
                    Check(loops[i]->SetVolume(MusicVolume(i, level, duck)), "LoopVoice::SetVolume(fade)");
                }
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
                            clip == 4 ? 0.22f : 0.37f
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
                double reach = Reach;
            };
            Effect effect;
            switch (cue)
            {
                case Cue::Attack:
                    effect = {0, 0.59f, 0.04f};
                    break;
                case Cue::MonsterHit:
                    effect = {1, 0.52f, 0.055f};
                    break;
                case Cue::PlayerHurt:
                    effect = {2, 0.44f, 0.10f};
                    break;
                case Cue::ResidentHurt:
                    effect = {3, 0.56f, 0.085f};
                    break;
                case Cue::AffinityGain:
                    effect = {AffinityClip, 0.48f, 0.22f};
                    break;
                case Cue::BossAreaImpact:
                    effect = {BossAreaImpactClip, 0.74f, 0.08f, BossReach};
                    break;
                case Cue::BossProjectileAttack:
                    effect = {BossProjectileAttackClip, 0.62f, 0.06f, BossReach};
                    break;
                case Cue::Pickup:
                    effect = {PickupClip, 0.36f, 0.15f};
                    break;
                case Cue::Trade:
                    effect = {TradeClip, 0.35f, 0.20f};
                    break;
                case Cue::Consume:
                    effect = {ConsumeClip, 0.43f, 0.22f};
                    break;
                case Cue::Equip:
                    effect = {EquipClip, 0.40f, 0.19f};
                    break;
                case Cue::Growth:
                    effect = {GrowthClip, 0.44f, 0.68f};
                    break;
                default:
                    return;
            }
            const bool player = cue == Cue::PlayerHurt;
            const bool centered = player || cue == Cue::AffinityGain || (cue >= Cue::Pickup && cue <= Cue::Growth);
            if (!centered)
            {
                if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(context.listenerX) ||
                    !std::isfinite(context.listenerY) ||
                    std::hypot(x - context.listenerX, y - context.listenerY) >= effect.reach)
                {
                    return;
                }
            }
            if (cooldown[effect.clip] > 0.0f)
            {
                return;
            }
            if (StartEffect(effect.clip, player, !centered, x, y, effect.gain, effect.reach))
            {
                cooldown[effect.clip] = effect.delay;
                if (IsBossEffect(effect.clip))
                {
                    DuckForBossEffect();
                    auto& reported = bossCueReported[effect.clip - BossAreaImpactClip];
                    if (!reported)
                    {
                        std::fprintf(stdout, "[Audio] First boss %s queued.\n",
                                     effect.clip == BossAreaImpactClip ? "impact" : "projectile attack");
                        reported = true;
                    }
                }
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

    bool Engine::IsMuted() const
    {
        return impl_->muted;
    }

    void Engine::SetVolumePercent(int percent)
    {
        impl_->volumePercent = (std::max)(0, (std::min)(100, percent));
        if (impl_->volumePercent > 0)
        {
            impl_->muted = false;
        }
        if (impl_->Healthy())
        {
            impl_->Check(impl_->master->SetVolume(impl_->MasterGain()), "MasteringVoice::SetVolume(setting)");
        }
    }

    int Engine::VolumePercent() const
    {
        return impl_->volumePercent;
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
            impl_->Check(impl_->master->SetVolume(impl_->MasterGain()), "MasteringVoice::SetVolume(unmute)");
        }
        impl_->Healthy();
    }
}
