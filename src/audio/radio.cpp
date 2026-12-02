#include "audio/radio.h"

#include <cmath>

#include "game/math.h"

namespace g6 {

namespace {

struct Station {
  const char* name;
  float beat;
  int wave;      // 0 sine, 1 triangle, 2 square
  float root;
  float vol;
  int notes[8];
  int noteCount;
};

// Mirrors the browser game's procedural stations (RADIO array in 3d.html).
const Station STATIONS[4] = {
    {"OFF", 0.30f, 1, 220.00f, 0.000f, {0}, 1},
    {"SYNTH", 0.22f, 1, 220.00f, 0.075f, {0, 3, 7, 10, 12, 10, 7, 3}, 8},
    {"ROCK", 0.28f, 2, 110.00f, 0.045f, {0, 0, 7, 5, 3, 3, 7, 5}, 8},
    {"CHILL", 0.52f, 0, 174.61f, 0.085f, {0, 4, 7, 4, 0, -3, 4, 7}, 8},
};

float semitone(float root, int notes) {
  return root * std::pow(2.0f, (float)notes / 12.0f);
}

}  // namespace

Radio::Radio() = default;

Radio::~Radio() { shutdown(); }

void Radio::init() {
  if (ready_) return;
  if (!IsAudioDeviceReady()) InitAudioDevice();
  if (!IsAudioDeviceReady()) return;

  SetAudioStreamBufferSizeDefault(1024);
  stream_ = LoadAudioStream(44100, 32, 1);
  if (!IsAudioStreamValid(stream_)) {
    stream_ = AudioStream{};
    return;
  }
  PlayAudioStream(stream_);
  ready_ = true;
  station_ = -1;
  accum_ = 0.0f;
  seq_ = 0;
  for (Voice& v : voices_) v = Voice{};
}

void Radio::shutdown() {
  if (!ready_) return;
  if (IsAudioStreamValid(stream_)) {
    StopAudioStream(stream_);
    UnloadAudioStream(stream_);
  }
  stream_ = AudioStream{};
  ready_ = false;
  station_ = -1;
}

float Radio::waveSample(int wave, float phase) const {
  // phase is 0..1
  switch (wave) {
    case 0:
      return std::sin(phase * TAU);
    case 1:
      return 1.0f - 4.0f * std::fabs(phase - 0.5f);
    case 2:
      return phase < 0.5f ? 1.0f : -1.0f;
    default:
      return 0.0f;
  }
}

void Radio::note(float freq, float dur, int wave, float vol) {
  if (!(vol > 0.0f) || !std::isfinite(freq) || freq <= 0.0f || freq > 12000.0f) return;
  int slot = -1;
  for (int i = 0; i < 40; i++) {
    if (!voices_[i].active) {
      slot = i;
      break;
    }
  }
  if (slot < 0) {
    float oldest = -1.0f;
    for (int i = 0; i < 40; i++) {
      if (voices_[i].age > oldest) {
        oldest = voices_[i].age;
        slot = i;
      }
    }
  }
  if (slot < 0) return;

  Voice& v = voices_[slot];
  v.phase = 0.0f;
  v.inc = freq / 44100.0f;
  v.age = 0.0f;
  v.dur = dur > 0.02f ? dur : 0.02f;
  v.vol = vol;
  v.wave = wave;
  v.active = true;
}

void Radio::stepSeq() {
  int st = clampi(station_, 0, 3);
  const Station& s = STATIONS[st];
  if (st == 0 || s.noteCount <= 0) return;

  int noteIndex = s.notes[seq_ % s.noteCount];
  float f = semitone(s.root, noteIndex);
  note(f, s.beat * 0.92f, s.wave, s.vol);
  if (seq_ % 4 == 0) note(f * 0.5f, s.beat * 2.6f, 0, s.vol * 0.6f);
  if (seq_ % 2 == 1) note(f * 2.0f, s.beat * 0.4f, 1, s.vol * 0.25f);
  seq_++;
}

void Radio::fill(float* out, int frames) {
  int count = frames;
  if (count > (int)(sizeof(scratch_) / sizeof(scratch_[0]))) count = (int)(sizeof(scratch_) / sizeof(scratch_[0]));

  int st = clampi(station_, 0, 3);
  const Station& s = STATIONS[st];

  for (int i = 0; i < count; i++) {
    if (st != 0) {
      accum_ += 1.0f / 44100.0f;
      int guard = 0;
      while (accum_ >= s.beat && guard++ < 4) {
        accum_ -= s.beat;
        stepSeq();
      }
    }

    float mix = 0.0f;
    for (Voice& v : voices_) {
      if (!v.active) continue;
      float t = v.age;
      if (t >= v.dur) {
        v.active = false;
        continue;
      }
      float env;
      float attack = 0.012f;
      if (t < attack) env = t / attack;
      else env = std::pow(1.0f - (t - attack) / std::max(0.02f, v.dur - attack), 1.6f);
      // Slight decay for plucked feel.
      if (env < 0.0f) env = 0.0f;
      mix += waveSample(v.wave, v.phase) * v.vol * env;
      v.phase += v.inc;
      if (v.phase >= 1.0f) v.phase -= 1.0f;
      v.age += 1.0f / 44100.0f;
    }

    // Master gain ~0.9 and gentle limiter.
    float sample = mix * 0.9f;
    if (sample > 0.95f) sample = 0.95f;
    if (sample < -0.95f) sample = -0.95f;
    out[i] = sample;
  }
}

void Radio::ensureBuffered() {
  if (!ready_) return;
  int guard = 0;
  while (IsAudioStreamProcessed(stream_) && guard++ < 4) {
    int frames = 1024;
    fill(scratch_, frames);
    UpdateAudioStream(stream_, scratch_, frames);
  }
}

void Radio::setStation(int station) {
  int s = clampi(station, 0, 3);
  if (s == station_) return;
  station_ = s;
  accum_ = 0.0f;
  seq_ = 0;
  for (Voice& v : voices_) v = Voice{};
}

void Radio::update(float dt, int station) {
  if (!ready_) return;
  if (station != station_) setStation(station);
  (void)dt;
  if (!IsAudioStreamPlaying(stream_)) PlayAudioStream(stream_);
  ensureBuffered();
}

}  // namespace g6
