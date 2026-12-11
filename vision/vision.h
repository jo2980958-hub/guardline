// guardline vision: frames in, "is anyone in the danger zone, and can I see" out.
// Portable C++17; ONNX Runtime for inference. No OpenCV dependency, so the same
// code builds against the QNX onnxruntime apk without anything else.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gl {

struct Frame {
    int w = 0, h = 0;
    std::vector<uint8_t> rgb; // w*h*3, RGB
    uint64_t t_ns = 0;        // CLOCK_MONOTONIC when the frame became available
    uint32_t index = 0;
};

struct Box {
    float x1, y1, x2, y2, score;
};

// ---- frame sources ------------------------------------------------------
class FrameSource {
public:
    virtual ~FrameSource() = default;
    virtual bool next(Frame &f) = 0; // false at end of stream or on error
};

// Decodes any file ffmpeg reads into raw RGB through a pipe. realtime=true
// paces delivery to the clip's frame rate, like a camera.
std::unique_ptr<FrameSource> open_ffmpeg(const std::string &path, int w, int h, double fps,
                                         bool realtime, bool loop);
#if defined(__QNX__)
// A Sensor Framework camera unit through libcamapi (vision/qnx/source_camapi.cpp).
// Frames are downscaled to at most max_w wide. Throws on failure.
std::unique_ptr<FrameSource> open_camera(int unit, int max_w);
#endif

// ---- detector -------------------------------------------------------------
class Detector {
public:
    virtual ~Detector() = default;
    virtual std::vector<Box> people(const Frame &f) = 0;
    virtual double last_ms() const = 0;
};
std::unique_ptr<Detector> open_yolox(const std::string &model, int threads, float score_min);

// pure functions, unit-tested without a model
struct Letterbox {
    float ratio;
    int size;
};
Letterbox letterbox_bgr_chw(const Frame &f, int size, std::vector<float> &out);
std::vector<Box> decode_yolox(const float *raw, int anchors, int stride_elems, int size,
                              float ratio, float score_min, float nms_iou);
float iou(const Box &a, const Box &b);

// ---- zone -----------------------------------------------------------------
struct Zone {
    int ref_w = 0, ref_h = 0;
    std::vector<std::pair<float, float>> pts; // reference pixels
    bool load(const std::string &json_path, std::string &err);
    bool contains(float x, float y, int fw, int fh) const;
    // fraction of the box (sampled on a grid) that lies inside the polygon
    float overlap(const Box &b, int fw, int fh) const;
};

// Conservative occupancy: a person counts as in the zone if their feet are
// inside, or if 10% or more of their box overlaps it (a reach over the line).
// Once occupied, the zone stays occupied for hold_ms after the last sighting,
// so a detector flicker cannot clear it.
class Occupancy {
public:
    explicit Occupancy(uint32_t hold_ms = 1000, float overlap_min = 0.10f)
        : hold_ns_(uint64_t(hold_ms) * 1000000ull), overlap_min_(overlap_min) {}
    // returns the number of people judged inside this frame; marks inside[i]
    int update(const Zone &z, const std::vector<Box> &people, int fw, int fh, uint64_t t_ns,
               std::vector<bool> &inside);
    bool occupied(uint64_t t_ns) const { return last_inside_ns_ && t_ns - last_inside_ns_ < hold_ns_; }
    void reset() { last_inside_ns_ = 0; }

private:
    uint64_t hold_ns_;
    float overlap_min_;
    uint64_t last_inside_ns_ = 0;
};

// ---- frozen feed, fast path ------------------------------------------------
// A live sensor never delivers two byte-identical frames, and its frame
// timestamps always advance. A stuck driver or a looping buffer does one or
// the other. This flags it within `repeats` frames (200 ms at 10 fps with
// the default 2), long before the pixel-statistics test in ViewCheck, which
// is there for feeds that are frozen but re-encoded (not byte-identical).
class FeedGuard {
public:
    explicit FeedGuard(int repeats = 2) : repeats_(repeats) {}
    int check(const Frame &f); // GL_BLIND_FROZEN or 0
private:
    int repeats_;
    uint64_t last_hash_ = 0, last_t_ = 0;
    int same_ = 0;
    bool have_ = false;
};

// ---- view check: can the camera actually see? ----------------------------
struct ViewStats {
    float median_luma = 0, luma_range = 0, edge_fraction = 0, mean_absdiff = 0;
    int shift_px = 0;    // at analysis resolution
    float residual = 0;  // mean gradient difference at the best shift
    int frozen_run = 0;
};

class ViewCheck {
public:
    struct Config {
        int work_w = 160;
        float min_median_luma = 22, min_luma_range = 24; // dark = both below
        float min_edge_fraction = 0.004f;                 // blocked
        float frozen_mean_absdiff = 0.05f;
        int frozen_frames = 12;
        float max_shift_fraction = 0.04f; // of the width
        int reference_after = 5;          // usable frames before the reference is taken
    };
    ViewCheck() : ViewCheck(Config()) {}
    explicit ViewCheck(Config c) : c_(c) {}
    // returns GL_BLIND_* (0 = usable)
    int check(const Frame &f, ViewStats *stats = nullptr);
    void rebase() { have_ref_ = false; good_ = 0; baseline_ = 0; } // operator re-drew the zone

private:
    Config c_;
    std::vector<uint8_t> prev_, ref_grad_;
    int ww_ = 0, wh_ = 0, frozen_run_ = 0, good_ = 0;
    bool have_ref_ = false;
    float baseline_ = 0;
};

} // namespace gl
