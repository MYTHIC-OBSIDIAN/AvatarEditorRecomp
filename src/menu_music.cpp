#include "menu_music.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <thread>

#include <windows.h>
#include <xaudio2.h>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "menu_art.h"

REXCVAR_DECLARE(bool, audio_mute);
REXCVAR_DEFINE_INT32(music_volume, 100, "Audio", "Menu music volume, 0-100").range(0, 100);

namespace ae::menu_music {
namespace {
IXAudio2* g_engine = nullptr;
IXAudio2SourceVoice* g_voice = nullptr;
}  // namespace

void Stop() {
  if (g_engine) g_engine->StopEngine();
}

void FadeOut() {
  static std::atomic<bool> fading{false};
  if (!g_voice || fading.exchange(true)) return;
  std::thread([] {
    float from = 0.0f;
    g_voice->GetVolume(&from);
    for (int step = 15; step >= 0; --step) {
      g_voice->SetVolume(from * float(step) / 16.0f);
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    g_voice->Stop(0);
  }).detach();
}

void Start() {
  const auto* wav = ae::menu_art::PackFile("music.wav");
  if (!wav || REXCVAR_GET(audio_mute) || REXCVAR_GET(music_volume) <= 0) return;
  // RIFF: a 12-byte header, then chunks of a tag, a size and that many bytes, padded to even.
  const uint8_t* data = wav->data();
  const uint8_t *format = nullptr, *samples = nullptr;
  uint32_t format_size = 0, sample_bytes = 0;
  for (size_t at = 12; at + 8 <= wav->size();) {
    uint32_t size;
    std::memcpy(&size, data + at + 4, 4);
    size = uint32_t(std::min<size_t>(size, wav->size() - at - 8));
    if (!std::memcmp(data + at, "fmt ", 4)) format = data + at + 8, format_size = size;
    if (!std::memcmp(data + at, "data", 4)) samples = data + at + 8, sample_bytes = size;
    at += 8 + size_t(size) + (size & 1);
  }
  if (!format || format_size < 16 || !samples || !sample_bytes || sample_bytes > XAUDIO2_MAX_BUFFER_BYTES) {
    REXLOG_WARN("[music] music.wav is not a WAV this can play");
    return;
  }
  WAVEFORMATEX wave{};
  std::memcpy(&wave, format, 16);

  IXAudio2*& engine = g_engine;
  IXAudio2SourceVoice*& voice = g_voice;
  IXAudio2MasteringVoice* master = nullptr;
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  XAUDIO2_BUFFER buffer{};
  buffer.AudioBytes = sample_bytes;
  buffer.pAudioData = samples;
  buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
  HRESULT hr = XAudio2Create(&engine, 0, XAUDIO2_DEFAULT_PROCESSOR);
  if (SUCCEEDED(hr)) hr = engine->CreateMasteringVoice(&master);
  if (SUCCEEDED(hr)) hr = engine->CreateSourceVoice(&voice, &wave);
  if (SUCCEEDED(hr)) hr = voice->SubmitSourceBuffer(&buffer);
  if (SUCCEEDED(hr)) hr = voice->SetVolume(float(REXCVAR_GET(music_volume)) / 100.0f);
  if (SUCCEEDED(hr)) hr = voice->Start(0);
  if (FAILED(hr)) {
    REXLOG_WARN("[music] no menu music ({:08X})", uint32_t(hr));
  } else {
    REXLOG_INFO("[music] looping {} s of menu music", sample_bytes / std::max<uint32_t>(wave.nAvgBytesPerSec, 1));
  }
}

}  // namespace ae::menu_music
