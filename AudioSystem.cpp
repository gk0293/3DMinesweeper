#include "AudioSystem.h"

#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <thread>
#include <vector>

#pragma comment(lib, "winmm.lib")

namespace Minesweeper3D
{
    namespace
    {
        struct Voice
        {
            const std::vector<float>* sample = nullptr;
            size_t position = 0;
            float volume = 1.0f;
            bool loop = false;
        };

        const int kSampleRate = 44100;
        const int kBufferSamples = 2048;
        const int kBufferCount = 3;

        HWAVEOUT g_waveOut = nullptr;
        WAVEHDR g_headers[kBufferCount] = {};
        short* g_buffers[kBufferCount] = {};
        std::thread g_audioThread;
        std::atomic<bool> g_running(false);
        std::mutex g_mutex;
        std::vector<Voice> g_voices;

        std::vector<float> g_bgm;
        std::vector<float> g_ui;
        std::vector<float> g_reveal;
        std::vector<float> g_explosion;
        std::vector<float> g_boss;

        std::vector<float> MakeTone(double frequency, double seconds, float volume, bool square = false)
        {
            int count = static_cast<int>(seconds * kSampleRate);
            std::vector<float> pcm(count);
            for (int i = 0; i < count; ++i)
            {
                double t = static_cast<double>(i) / static_cast<double>(kSampleRate);
                double s = sin(t * frequency * 6.28318530717958647692);
                if (square)
                {
                    s = s >= 0.0 ? 1.0 : -1.0;
                }
                pcm[i] = static_cast<float>(s * volume);
            }
            return pcm;
        }

        std::vector<float> MakeSweep(double f0, double f1, double seconds, float volume)
        {
            int count = static_cast<int>(seconds * kSampleRate);
            std::vector<float> pcm(count);
            for (int i = 0; i < count; ++i)
            {
                double t = static_cast<double>(i) / static_cast<double>(count == 0 ? 1 : count);
                double freq = f0 + (f1 - f0) * t;
                double time = static_cast<double>(i) / static_cast<double>(kSampleRate);
                double env = 1.0 - t;
                pcm[i] = static_cast<float>(sin(time * freq * 6.28318530717958647692) * volume * env);
            }
            return pcm;
        }

        std::vector<float> MakeChord(double seconds)
        {
            int count = static_cast<int>(seconds * kSampleRate);
            std::vector<float> pcm(count);
            const double notes[] = { 220.0, 261.63, 329.63, 392.0 };
            for (int i = 0; i < count; ++i)
            {
                double t = static_cast<double>(i) / static_cast<double>(kSampleRate);
                int chord = (i / (kSampleRate / 2)) % 4;
                double n1 = notes[chord % 4];
                double n2 = notes[(chord + 1) % 4];
                double n3 = notes[(chord + 2) % 4];
                double v = sin(t * n1 * 6.28318530717958647692) * 0.18
                    + sin(t * n2 * 6.28318530717958647692) * 0.12
                    + sin(t * n3 * 12.56637061435917295384) * 0.05;
                pcm[i] = static_cast<float>(v);
            }
            return pcm;
        }

        void AddVoice(const std::vector<float>& sample, float volume, bool loop)
        {
            if (sample.empty())
            {
                return;
            }
            std::lock_guard<std::mutex> lock(g_mutex);
            Voice voice;
            voice.sample = &sample;
            voice.volume = volume;
            voice.loop = loop;
            g_voices.push_back(voice);
        }

        void RemoveLoopVoice(const std::vector<float>& sample)
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            for (size_t i = 0; i < g_voices.size(); )
            {
                if (g_voices[i].sample == &sample && g_voices[i].loop)
                {
                    g_voices.erase(g_voices.begin() + i);
                }
                else
                {
                    ++i;
                }
            }
        }

        void FillBuffer(short* output, int sampleCount)
        {
            std::vector<float> mix(sampleCount, 0.0f);
            std::lock_guard<std::mutex> lock(g_mutex);
            for (size_t v = 0; v < g_voices.size(); )
            {
                Voice& voice = g_voices[v];
                bool active = true;
                for (int i = 0; i < sampleCount; ++i)
                {
                    if (!voice.sample || voice.sample->empty())
                    {
                        active = false;
                        break;
                    }
                    if (voice.position >= voice.sample->size())
                    {
                        if (voice.loop)
                        {
                            voice.position = 0;
                        }
                        else
                        {
                            active = false;
                            break;
                        }
                    }
                    mix[i] += (*voice.sample)[voice.position++] * voice.volume;
                }

                if (!active)
                {
                    g_voices.erase(g_voices.begin() + v);
                }
                else
                {
                    ++v;
                }
            }

            for (int i = 0; i < sampleCount; ++i)
            {
                float s = mix[i];
                if (s < -1.0f)
                {
                    s = -1.0f;
                }
                else if (s > 1.0f)
                {
                    s = 1.0f;
                }
                output[i] = static_cast<short>(s * 32767.0f);
            }
        }

        void AudioThreadProc()
        {
            while (g_running.load())
            {
                for (int i = 0; i < kBufferCount; ++i)
                {
                    if ((g_headers[i].dwFlags & WHDR_DONE) != 0)
                    {
                        waveOutUnprepareHeader(g_waveOut, &g_headers[i], sizeof(WAVEHDR));
                        FillBuffer(g_buffers[i], kBufferSamples);
                        g_headers[i].dwBufferLength = kBufferSamples * sizeof(short);
                        g_headers[i].dwFlags = 0;
                        waveOutPrepareHeader(g_waveOut, &g_headers[i], sizeof(WAVEHDR));
                        waveOutWrite(g_waveOut, &g_headers[i], sizeof(WAVEHDR));
                    }
                }
                Sleep(8);
            }
        }

        void BuildSamples()
        {
            g_bgm = MakeChord(6.0);
            g_ui = MakeTone(960.0, 0.08, 0.18f, true);
            g_reveal = MakeSweep(520.0, 900.0, 0.12, 0.20f);
            g_explosion = MakeSweep(180.0, 60.0, 0.35, 0.35f);
            g_boss = MakeSweep(180.0, 420.0, 0.28, 0.28f);
        }
    }

    void InitializeAudio()
    {
        if (g_waveOut)
        {
            return;
        }

        BuildSamples();

        WAVEFORMATEX format = {};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 1;
        format.nSamplesPerSec = kSampleRate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = format.nChannels * format.wBitsPerSample / 8;
        format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

        if (waveOutOpen(&g_waveOut, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
        {
            g_waveOut = nullptr;
            return;
        }

        for (int i = 0; i < kBufferCount; ++i)
        {
            g_buffers[i] = new short[kBufferSamples];
            ZeroMemory(&g_headers[i], sizeof(WAVEHDR));
            g_headers[i].lpData = reinterpret_cast<LPSTR>(g_buffers[i]);
            g_headers[i].dwBufferLength = kBufferSamples * sizeof(short);
            FillBuffer(g_buffers[i], kBufferSamples);
            waveOutPrepareHeader(g_waveOut, &g_headers[i], sizeof(WAVEHDR));
            waveOutWrite(g_waveOut, &g_headers[i], sizeof(WAVEHDR));
        }

        g_running = true;
        g_audioThread = std::thread(AudioThreadProc);
    }

    void ShutdownAudio()
    {
        StopBackgroundMusic();
        g_running = false;
        if (g_audioThread.joinable())
        {
            g_audioThread.join();
        }
        if (g_waveOut)
        {
            waveOutReset(g_waveOut);
            for (int i = 0; i < kBufferCount; ++i)
            {
                waveOutUnprepareHeader(g_waveOut, &g_headers[i], sizeof(WAVEHDR));
                delete[] g_buffers[i];
                g_buffers[i] = nullptr;
            }
            waveOutClose(g_waveOut);
            g_waveOut = nullptr;
        }
        std::lock_guard<std::mutex> lock(g_mutex);
        g_voices.clear();
    }

    void StartBackgroundMusic()
    {
        RemoveLoopVoice(g_bgm);
        AddVoice(g_bgm, 0.55f, true);
    }

    void StopBackgroundMusic()
    {
        RemoveLoopVoice(g_bgm);
    }

    void PlayUiSound()
    {
        AddVoice(g_ui, 0.9f, false);
    }

    void PlayRevealSound()
    {
        AddVoice(g_reveal, 1.0f, false);
    }

    void PlayExplosionSound()
    {
        AddVoice(g_explosion, 1.0f, false);
    }

    void PlayBossSound()
    {
        AddVoice(g_boss, 1.0f, false);
    }
}
