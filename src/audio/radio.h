#pragma once

#include <cstdint>

#include <raylib.h>

namespace g6 {

class Radio {
 public:
  Radio();
  ~Radio();

  void init();
  void shutdown();
  void update(float dt, int station);
  void setStation(int station);

  bool available() const { return ready_; }

 private:
  struct Voice {
    float phase = 0.0f;
    float inc = 0.0f;
    float age = 0.0f;
    float dur = 0.2f;
    float vol = 0.0f;
    int wave = 0;
    bool active = false;
  };

  void ensureBuffered();
  void fill(float* out, int frames);
  void note(float freq, float dur, int wave, float vol);
  void stepSeq();
  float waveSample(int wave, float phase) const;

  AudioStream stream_{};
  bool ready_ = false;
  int station_ = -1;
  float accum_ = 0.0f;
  int seq_ = 0;
  Voice voices_[40];
  float scratch_[2048];
};

}  // namespace g6
