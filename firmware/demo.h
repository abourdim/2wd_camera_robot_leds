// demo.h - helpers for the ESP32-CAM plugin demo modes (included by 2wd_camera_robot_leds.yaml)
//
//   picture    : JPEG frame -> 128x64 grey -> dithered 1-bit (viewfinder, photo)
//   tracking   : where something moved in the picture (eyes follow, Follow mode)
//   light      : OV2640 exposure x gain -> light level (moth mode)
//   motion     : JPEG frame size jumps -> motion score (guard dog)
//   eyes       : animated robot eyes for the OLED (blink, look around, moods)
//   turtle     : tiny drive language, F50 R90 REPEAT 4 [ ... ]
//   morse      : Morse tables, key decoder, sender
#pragma once

#include <string>
#include <vector>

#include <cmath>
#include <cstdint>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "esp_camera.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "img_converters.h"
#include "esphome/components/display/display.h"
#include "esphome/core/hal.h"

namespace demo {

// ------------------------------------------------------------------ camera picture
// One JPEG decode feeds three users:
//   gray[]      128x64 auto-contrast grey picture (viewfinder, photo booth)
//   track_*     where something moved, from a 32x16 grid of brightness averages
static const int VF_W = 128, VF_H = 64;          // OLED size
static const int SRC_W = 160, SRC_H = 120;       // 320x240 JPEG decoded at 1/2 scale (picture)
                                                 // or 80x60 at 1/4 scale (tracking only, ~4x faster)
static const int GRID_W = 32, GRID_H = 16;       // motion grid: 4x4 OLED pixels per cell

static uint16_t *vf_rgb = nullptr;               // 160x120 RGB565, in PSRAM
static int16_t gray[VF_W * VF_H];                // last picture, 0..255 after auto contrast
static uint8_t vf_bits[VF_W * VF_H / 8];         // viewfinder, 1 bit per OLED pixel
static uint8_t photo_bits[VF_W * VF_H / 8];      // photo booth picture
static bool vf_valid = false, photo_valid = false;
static uint32_t frames_decoded = 0;

// motion tracking
static uint8_t grid_prev[GRID_W * GRID_H];
static bool grid_valid = false;
static float track_x = 0, track_y = 0;           // -1 .. 1, image left/top = -1
static float track_strength = 0;                 // part of the picture that changed, 0 .. 1
static uint32_t track_ms = 0;                    // millis() of the last valid detection
static bool track_reset = false;                 // set when the robot moved: drop the old grid
static uint32_t decode_ms = 0;                   // how long the last decode took

// Decode a frame into gray[] and update the motion tracking.
// still = false while the robot drives / the camera is covered: the whole
// picture changes then, so the frame only becomes the new reference.
// full = false: 1/4 scale decode, enough for the motion grid (the grey
// picture is then blocky, so only use it for tracking).
inline bool decode_gray(const uint8_t *jpg, size_t len, bool still, uint32_t now, bool full = true) {
  if (jpg == nullptr || len < 100) return false;
  const uint32_t t0 = millis();
  const int sw = full ? SRC_W : SRC_W / 2, sh = full ? SRC_H : SRC_H / 2;
  if (vf_rgb == nullptr) {
    vf_rgb = (uint16_t *) heap_caps_malloc(SRC_W * SRC_H * 2, MALLOC_CAP_SPIRAM);
    if (vf_rgb == nullptr) return false;
  }
  if (!jpg2rgb565(jpg, len, (uint8_t *) vf_rgb, full ? JPG_SCALE_2X : JPG_SCALE_4X)) return false;

  static uint16_t grid_sum[GRID_W * GRID_H];
  memset(grid_sum, 0, sizeof(grid_sum));
  int lo = 255, hi = 0;
  for (int y = 0; y < VF_H; y++) {
    const int sy = y * sh / VF_H;
    for (int x = 0; x < VF_W; x++) {
      const int sx = x * sw / VF_W;
      const uint16_t p = vf_rgb[sy * sw + sx];      // native-endian RGB565 (swap_color_bytes = 0)
      const int r = (p >> 11) << 3, g = ((p >> 5) & 0x3F) << 2, b = (p & 0x1F) << 3;
      const int v = (r * 77 + g * 150 + b * 29) >> 8;
      gray[y * VF_W + x] = (int16_t) v;
      grid_sum[(y / 4) * GRID_W + x / 4] += v;
      if (v < lo) lo = v;
      if (v > hi) hi = v;
    }
  }

  // ---- motion: compare the grid with the previous frame
  uint8_t grid[GRID_W * GRID_H];
  for (int i = 0; i < GRID_W * GRID_H; i++) grid[i] = (uint8_t) (grid_sum[i] / 16);
  if (grid_valid && still && !track_reset) {
    int n = 0;
    float sx = 0, sy = 0, sw = 0;
    for (int gy = 0; gy < GRID_H; gy++)
      for (int gx = 0; gx < GRID_W; gx++) {
        const int i = gy * GRID_W + gx;
        const int d = abs((int) grid[i] - (int) grid_prev[i]);
        if (d < 18) continue;                      // ignore noise and slow light changes
        n++;
        sx += gx * d; sy += gy * d; sw += d;
      }
    track_strength = (float) n / (GRID_W * GRID_H);
    // a few cells = a hand; almost everything = a light change or the robot moved
    if (n >= 3 && track_strength < 0.5f && sw > 0) {
      track_x = (sx / sw) / (GRID_W - 1) * 2 - 1;
      track_y = (sy / sw) / (GRID_H - 1) * 2 - 1;
      track_ms = now;
    }
  }
  memcpy(grid_prev, grid, sizeof(grid));
  grid_valid = true;
  track_reset = false;

  // ---- auto contrast: stretch [lo, hi] to [0, 255]
  const int span = hi - lo < 24 ? 24 : hi - lo;
  for (int i = 0; i < VF_W * VF_H; i++) gray[i] = (int16_t) ((gray[i] - lo) * 255 / span);
  frames_decoded++;
  decode_ms = millis() - t0;
  return true;
}

// Floyd-Steinberg dithering of gray[] into a 1-bit picture (works on a copy)
inline void dither(uint8_t *bits) {
  static int16_t g[VF_W * VF_H];
  memcpy(g, gray, sizeof(g));
  memset(bits, 0, VF_W * VF_H / 8);
  for (int y = 0; y < VF_H; y++) {
    for (int x = 0; x < VF_W; x++) {
      const int i = y * VF_W + x;
      const int old = g[i];
      const int on = old >= 128;
      if (on) bits[i >> 3] |= (uint8_t) (1 << (i & 7));
      const int err = old - (on ? 255 : 0);
      if (x + 1 < VF_W) g[i + 1] += err * 7 / 16;
      if (y + 1 < VF_H) {
        if (x > 0) g[i + VF_W - 1] += err * 3 / 16;
        g[i + VF_W] += err * 5 / 16;
        if (x + 1 < VF_W) g[i + VF_W + 1] += err / 16;
      }
    }
  }
}

inline bool bit_at(const uint8_t *bits, int x, int y) {
  const int i = y * VF_W + x;
  return (bits[i >> 3] >> (i & 7)) & 1;
}
inline bool viewfinder_pixel(int x, int y) { return bit_at(vf_bits, x, y); }

// ------------------------------------------------------------------ background decoder
// Decoding + dithering takes 60-200 ms. Doing it in on_image stalls the main
// loop (OLED, motors, web page), so frames are copied and decoded by a task
// on core 0. The main loop only picks up the results.
enum JobKind : uint8_t { JOB_TRACK = 0, JOB_VIEWFINDER, JOB_PHOTO };
static uint8_t *job_buf = nullptr;
static size_t job_cap = 0, job_len = 0;
static bool job_still = false;
static JobKind job_kind = JOB_TRACK;
static volatile bool job_busy = false;
static volatile bool vf_new = false;           // a new viewfinder picture is ready to show
static volatile bool photo_done = false;       // the photo booth picture is ready
static TaskHandle_t job_task = nullptr;

inline void job_loop(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const JobKind kind = job_kind;
    const bool ok = decode_gray(job_buf, job_len, job_still && kind != JOB_PHOTO, millis(), kind != JOB_TRACK);
    if (ok && kind == JOB_VIEWFINDER) { dither(vf_bits); vf_valid = true; vf_new = true; }
    if (ok && kind == JOB_PHOTO) { dither(photo_bits); photo_valid = true; }
    if (kind == JOB_PHOTO) photo_done = true;    // also on failure, so the booth goes on
    job_busy = false;
  }
}

// Queue a frame. Returns false (frame skipped) while the previous one is still decoding.
inline bool submit(const uint8_t *jpg, size_t len, JobKind kind, bool still) {
  if (job_busy || jpg == nullptr || len < 100) return false;
  if (job_task == nullptr) {
    xTaskCreatePinnedToCore(job_loop, "cam_decode", 6144, nullptr, 1, &job_task, 0);
    if (job_task == nullptr) return false;
  }
  if (len > job_cap) {
    if (job_buf != nullptr) heap_caps_free(job_buf);
    job_cap = len + 4096;
    job_buf = (uint8_t *) heap_caps_malloc(job_cap, MALLOC_CAP_SPIRAM);
    if (job_buf == nullptr) { job_cap = 0; return false; }
  }
  memcpy(job_buf, jpg, len);
  job_len = len;
  job_kind = kind;
  job_still = still;
  job_busy = true;
  xTaskNotifyGive(job_task);
  return true;
}

// ------------------------------------------------------------------ light meter
// The OV2640 auto-exposure picks a longer exposure and more gain in the dark.
// Brightness ~ 1 / (exposure * gain). Returned on a log scale, 0 (dark) .. ~100.
// Returns -1 if the camera is not running.
inline float light_level() {
  sensor_t *s = esp_camera_sensor_get();
  if (s == nullptr || s->get_reg == nullptr) return -1;
  // bank 1 (sensor) registers: 0x100 | reg
  const int aec_hi = s->get_reg(s, 0x145, 0x3F);   // AEC[15:10]
  const int aec_mid = s->get_reg(s, 0x110, 0xFF);  // AEC[9:2]
  const int aec_lo = s->get_reg(s, 0x104, 0x03);   // AEC[1:0]
  const int gain = s->get_reg(s, 0x100, 0xFF);     // AGC gain
  if (aec_hi < 0 || aec_mid < 0 || aec_lo < 0 || gain < 0) return -1;
  const float exposure = (float) ((aec_hi << 10) | (aec_mid << 2) | aec_lo) + 1.0f;
  // OV2640 gain = (bit7+1)(bit6+1)(bit5+1)(bit4+1)(1 + low nibble / 16)
  const float g = (1 + ((gain >> 7) & 1)) * (1 + ((gain >> 6) & 1)) * (1 + ((gain >> 5) & 1)) *
                  (1 + ((gain >> 4) & 1)) * (1.0f + (gain & 0x0F) / 16.0f);
  const float lvl = 100.0f - 10.0f * log2f(exposure * g);   // ~0 at max exposure x gain
  return lvl < 0 ? 0 : lvl;
}

// ------------------------------------------------------------------ motion
// Compressed JPEG size changes when the scene changes. Keep a slow average and
// return how far this frame is from it, in percent.
static float motion_avg = 0;
static float motion_score = 0;

inline float motion_update(size_t len) {
  if (len == 0) return motion_score;
  if (motion_avg <= 0) motion_avg = (float) len;
  const float diff = fabsf((float) len - motion_avg) * 100.0f / motion_avg;
  motion_avg = motion_avg * 0.9f + (float) len * 0.1f;       // adapts to slow light changes
  motion_score = motion_score * 0.5f + diff * 0.5f;          // smooth single-frame noise
  return motion_score;
}

// ------------------------------------------------------------------ robot eyes
// Two rounded eyes that blink, glance around and show a mood. Drawn fresh on
// every OLED frame; all animation is time based, so any frame rate works.
namespace eyes {

using esphome::Color;
using esphome::display::COLOR_OFF;
using esphome::display::COLOR_ON;
using esphome::display::Display;

enum Mood : int { NORMAL = 0, HAPPY, ANGRY, TIRED, SURPRISED, LOVE, SLEEPY, MOOD_COUNT };
static const char *const MOOD_NAMES[MOOD_COUNT] = {"Normal", "Happy", "Angry", "Tired",
                                                   "Surprised", "Love", "Sleepy"};

static float look_x = 0, look_y = 0;          // where the eyes point now, -1 .. 1
static float target_x = 0, target_y = 0;      // where they are going
static uint32_t next_glance = 0, next_blink = 0, blink_start = 0;
static bool wink = false;

inline uint32_t rnd(uint32_t lo, uint32_t hi) { return lo + esp_random() % (hi - lo); }
inline float frnd() { return (float) (esp_random() % 2001) / 1000.0f - 1.0f; }   // -1 .. 1

inline void rrect(Display &it, int x, int y, int w, int h, int r, Color c) {
  if (w <= 0 || h <= 0) return;
  if (r * 2 > h) r = h / 2;
  if (r * 2 > w) r = w / 2;
  if (r < 1) { it.filled_rectangle(x, y, w, h, c); return; }
  it.filled_rectangle(x + r, y, w - 2 * r, h, c);
  it.filled_rectangle(x, y + r, w, h - 2 * r, c);
  it.filled_circle(x + r, y + r, r, c);
  it.filled_circle(x + w - r - 1, y + r, r, c);
  it.filled_circle(x + r, y + h - r - 1, r, c);
  it.filled_circle(x + w - r - 1, y + h - r - 1, r, c);
}

inline void heart(Display &it, int cx, int cy, int s) {
  const int r = s / 4;
  it.filled_circle(cx - r, cy - r / 2, r);
  it.filled_circle(cx + r, cy - r / 2, r);
  it.filled_triangle(cx - 2 * r - 1, cy - r / 4, cx + 2 * r + 1, cy - r / 4, cx, cy + s / 2);
}

// 0 = open .. 1 = closed, for a blink that takes 220 ms
inline float blink_amount(uint32_t now) {
  const uint32_t t = now - blink_start;
  if (t >= 220) return 0;
  const float k = t / 220.0f;
  return k < 0.5f ? k * 2 : (1 - k) * 2;
}

// steer: true when the caller gives a direction (driving); otherwise the eyes
// glance around on their own.
inline void draw(Display &it, int mood, bool steer, float sx, float sy, uint32_t now) {
  const int W = it.get_width(), H = it.get_height();

  // ---- where to look
  if (steer) {
    target_x = sx; target_y = sy;
    next_glance = now + 1500;
  } else if ((int32_t) (now - next_glance) >= 0) {
    const bool centre = (esp_random() % 3) == 0;                // often look back at you
    target_x = centre ? 0 : frnd();
    target_y = centre ? 0 : frnd() * 0.6f;
    next_glance = now + (mood == SLEEPY ? rnd(3000, 6000) : rnd(800, 3500));
  }
  look_x += (target_x - look_x) * 0.45f;
  look_y += (target_y - look_y) * 0.45f;

  // ---- blinking (sleepy eyes stay shut, angry eyes blink less)
  if ((int32_t) (now - next_blink) >= 0) {
    blink_start = now;
    wink = mood == HAPPY && (esp_random() % 6) == 0;             // sometimes a wink
    const bool twice = (esp_random() % 5) == 0;
    next_blink = now + (twice ? 300 : rnd(mood == ANGRY ? 4000 : 1800, 6000));
  }
  const float blink = blink_amount(now);

  // ---- geometry
  int ew = W * 30 / 128, eh = H * 36 / 64, gap = W * 18 / 128;
  if (mood == SURPRISED) { ew += 6; eh += 6; }
  if (mood == ANGRY) eh -= H / 16;
  const int cx = W / 2 + (int) (look_x * W * 14 / 128);
  const int cy = H / 2 + (int) (look_y * H * 10 / 64);
  const int r = (mood == SURPRISED || mood == HAPPY) ? ew / 2 : ew / 4;

  if (mood == SLEEPY) {                                          // closed eyes + Zz
    for (int side = -1; side <= 1; side += 2) {
      const int x = cx + side * (gap / 2 + ew / 2) - ew / 2;
      it.filled_rectangle(x, cy + eh / 4, ew, 3);
    }
    const int z = (now / 600) % 3;                               // floating z's
    it.line(W - 26 + z * 2, 6 + z, W - 20 + z * 2, 6 + z);
    it.line(W - 20 + z * 2, 6 + z, W - 26 + z * 2, 12 + z);
    it.line(W - 26 + z * 2, 12 + z, W - 20 + z * 2, 12 + z);
    return;
  }

  for (int side = -1; side <= 1; side += 2) {                    // -1 = left eye, 1 = right eye
    const int ex = cx + side * (gap / 2 + ew / 2) - ew / 2;
    int h = eh;
    // when looking sideways the far eye gets a little smaller (perspective)
    h -= (int) (fabsf(look_x) * 4) * ((look_x > 0) == (side < 0) ? 1 : 0);
    float b = blink;
    if (wink && side == 1) b = 0;                                // wink: only the left eye closes
    h = (int) (h * (1.0f - 0.9f * b));
    if (h < 2) h = 2;
    const int ey = cy - h / 2;

    if (mood == LOVE) {
      heart(it, ex + ew / 2, cy, (int) ((ew + 8) * (1.0f - 0.6f * b)));
      continue;
    }
    rrect(it, ex, ey, ew, h, r, COLOR_ON);

    switch (mood) {
      case HAPPY:                                                // round cheek cuts the bottom: ^ ^
        it.filled_circle(ex + ew / 2, ey + h + ew / 4, ew * 3 / 4 + 2, COLOR_OFF);
        break;
      case ANGRY: {                                              // brows slanting down to the nose
        const int inner = side < 0 ? ex + ew : ex;
        const int outer = side < 0 ? ex - 1 : ex + ew + 1;
        it.filled_triangle(outer, ey - 1, inner, ey - 1, inner, ey + h / 2, COLOR_OFF);
        break;
      }
      case TIRED: {                                              // heavy lids, drooping outwards
        const int outer = side < 0 ? ex - 1 : ex + ew + 1;
        const int inner = side < 0 ? ex + ew + 1 : ex - 1;
        it.filled_rectangle(ex - 1, ey - 1, ew + 2, h * 2 / 5 + 1, COLOR_OFF);
        it.filled_triangle(outer, ey + h * 2 / 5, inner, ey + h * 2 / 5, outer, ey + h * 3 / 5, COLOR_OFF);
        break;
      }
      case SURPRISED:                                            // small pupil in a big round eye
        it.filled_circle(ex + ew / 2 + (int) (look_x * 3), ey + h / 2 + (int) (look_y * 3),
                         ew / 6, COLOR_OFF);
        break;
      default:
        break;
    }
  }
}

}  // namespace eyes

// ------------------------------------------------------------------ turtle
// Program: commands separated by spaces, commas or new lines, case does not matter.
//   F n / B n   forward / back n cm        L n / R n   turn left / right n degrees
//   W n         wait n ms                  BEEP        short beep
//   SPEED n     set the Speed slider (20..100 %)
//   REPEAT n [ ... ]   repeat the block n times (blocks can be nested)
// The number may be glued to the command (F50) or separate (F 50).
namespace turtle {

enum Op : uint8_t { FWD, BACK, LEFT, RIGHT, WAIT, BEEP, SPEED };
struct Step { Op op; float value; };
static const char *const OP_NAMES[] = {"F", "B", "L", "R", "W", "BEEP", "SPEED"};

static std::vector<Step> steps;
static size_t pc = 0;
static std::string error;

inline std::vector<std::string> tokenize(const std::string &src) {
  std::vector<std::string> out;
  std::string cur;
  auto flush = [&]() { if (!cur.empty()) { out.push_back(cur); cur.clear(); } };
  for (char c : src) {
    if (c == '[' || c == ']') { flush(); out.push_back(std::string(1, c)); }
    else if (c == ' ' || c == ',' || c == ';' || c == '\n' || c == '\r' || c == '\t') flush();
    else cur += (char) toupper((unsigned char) c);
  }
  flush();
  return out;
}

inline bool is_number(const std::string &t) {
  if (t.empty()) return false;
  for (char c : t) if (!isdigit((unsigned char) c) && c != '.') return false;
  return true;
}

// parse tokens[i..] until "]" (depth > 0) or the end; append to out
inline bool parse(const std::vector<std::string> &tk, size_t &i, std::vector<Step> &out, int depth) {
  while (i < tk.size()) {
    const std::string t = tk[i++];
    if (t == "]") {
      if (depth > 0) return true;
      error = "']' without '['";
      return false;
    }
    if (t == "REPEAT" || t == "RP") {
      if (i >= tk.size() || !is_number(tk[i])) { error = "REPEAT needs a number"; return false; }
      const int n = atoi(tk[i++].c_str());
      if (i >= tk.size() || tk[i] != "[") { error = "REPEAT n needs [ ... ]"; return false; }
      i++;
      std::vector<Step> block;
      if (!parse(tk, i, block, depth + 1)) return false;
      for (int k = 0; k < n; k++) {
        if (out.size() + block.size() > 400) { error = "program too long (400 steps max)"; return false; }
        out.insert(out.end(), block.begin(), block.end());
      }
      continue;
    }
    // split "F50" into "F" + "50"
    size_t cut = 0;
    while (cut < t.size() && isalpha((unsigned char) t[cut])) cut++;
    const std::string cmd = t.substr(0, cut);
    std::string num = t.substr(cut);
    Op op;
    if (cmd == "F" || cmd == "FD" || cmd == "FORWARD") op = FWD;
    else if (cmd == "B" || cmd == "BK" || cmd == "BACK") op = BACK;
    else if (cmd == "L" || cmd == "LT" || cmd == "LEFT") op = LEFT;
    else if (cmd == "R" || cmd == "RT" || cmd == "RIGHT") op = RIGHT;
    else if (cmd == "W" || cmd == "WAIT") op = WAIT;
    else if (cmd == "BEEP") op = BEEP;
    else if (cmd == "SPEED") op = SPEED;
    else { error = "unknown command '" + t + "'"; return false; }
    if (op != BEEP && num.empty()) {
      if (i < tk.size() && is_number(tk[i])) num = tk[i++];
      else { error = "'" + cmd + "' needs a number"; return false; }
    }
    if (!num.empty() && !is_number(num)) { error = "bad number in '" + t + "'"; return false; }
    if (out.size() >= 400) { error = "program too long (400 steps max)"; return false; }
    out.push_back({op, num.empty() ? 0.0f : (float) atof(num.c_str())});
  }
  if (depth > 0) { error = "missing ']'"; return false; }
  return true;
}

inline bool compile(const std::string &src) {
  steps.clear();
  error.clear();
  pc = 0;
  const auto tk = tokenize(src);
  size_t i = 0;
  if (!parse(tk, i, steps, 0)) { steps.clear(); return false; }
  if (steps.empty()) { error = "empty program"; return false; }
  return true;
}

inline std::string describe(const Step &st) {
  char b[24];
  if (st.op == BEEP) return "BEEP";
  snprintf(b, sizeof(b), "%s %g", OP_NAMES[st.op], st.value);
  return b;
}

}  // namespace turtle

// ------------------------------------------------------------------ morse
namespace morse {

static const char *const LETTERS[26] = {".-",   "-...", "-.-.", "-..",  ".",   "..-.", "--.",  "....", "..",
                                        ".---", "-.-",  ".-..", "--",   "-.",  "---",  ".--.", "--.-", ".-.",
                                        "...",  "-",    "..-",  "...-", ".--", "-..-", "-.--", "--.."};
static const char *const DIGITS[10] = {"-----", ".----", "..---", "...--", "....-",
                                       ".....", "-....", "--...", "---..", "----."};

inline const char *encode(char c) {
  c = (char) toupper((unsigned char) c);
  if (c >= 'A' && c <= 'Z') return LETTERS[c - 'A'];
  if (c >= '0' && c <= '9') return DIGITS[c - '0'];
  if (c == '?') return "..--..";
  if (c == '.') return ".-.-.-";
  if (c == '!') return "-.-.--";
  return nullptr;
}

inline char decode(const std::string &sym) {
  for (int i = 0; i < 26; i++) if (sym == LETTERS[i]) return (char) ('A' + i);
  for (int i = 0; i < 10; i++) if (sym == DIGITS[i]) return (char) ('0' + i);
  if (sym == "..--..") return '?';
  if (sym == ".-.-.-") return '.';
  if (sym == "-.-.--") return '!';
  return '#';                                     // unknown pattern
}

// ---- receiver (the switch is the key)
static std::string symbol;                        // dots and dashes of the letter being keyed
static std::string received;                      // decoded text
static uint32_t down_ms = 0, up_ms = 0;
static bool space_done = true;

inline void key_down(uint32_t now) { down_ms = now; }
inline void key_up(uint32_t now, uint32_t unit) {
  const uint32_t len = now - down_ms;
  symbol += len < unit * 2 ? '.' : '-';           // a dash is 3 units, split at 2
  if (symbol.size() > 7) symbol.erase(0, symbol.size() - 7);
  up_ms = now;
  space_done = false;
}
// call often: closes a letter after 3 silent units, a word after 7.
// Returns true when the received text changed.
inline bool tick(uint32_t now, uint32_t unit, bool key_is_down) {
  if (key_is_down || up_ms == 0) return false;
  const uint32_t gap = now - up_ms;
  if (!symbol.empty() && gap > unit * 3) {
    received += decode(symbol);
    symbol.clear();
    if (received.size() > 60) received.erase(0, received.size() - 60);
    return true;
  }
  if (symbol.empty() && !space_done && gap > unit * 7) {
    received += ' ';
    space_done = true;
    return true;
  }
  return false;
}

// ---- sender: text -> on/off durations in units
struct Beat { bool on; uint8_t units; int16_t char_index; };
static std::vector<Beat> beats;
static size_t beat = 0;
static uint32_t beat_end = 0;
static std::string sending;
static int sending_index = -1;                    // character being sent, for the OLED

inline void prepare(const std::string &text) {
  beats.clear();
  beat = 0;
  beat_end = 0;
  sending = text;
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] == ' ') { beats.push_back({false, 7, (int16_t) i}); continue; }
    const char *code = encode(text[i]);
    if (code == nullptr) continue;
    for (const char *c = code; *c; c++) {
      beats.push_back({true, (uint8_t) (*c == '.' ? 1 : 3), (int16_t) i});
      beats.push_back({false, 1, (int16_t) i});    // gap inside a letter
    }
    beats.back().units = 3;                        // gap between letters
  }
}

}  // namespace morse
}  // namespace demo
