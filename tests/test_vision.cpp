// Unit tests for the vision pieces that need no model.
#include "gl_test.h"
#include "vision.h"
#include "guardline/view.h"

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

using namespace gl;

static Zone square_zone()
{
    Zone z;
    z.ref_w = 100;
    z.ref_h = 100;
    z.pts = {{40, 40}, {60, 40}, {60, 60}, {40, 60}};
    return z;
}

static void zone_contains_scales_with_frame(void)
{
    Zone z = square_zone();
    CHECK(z.contains(50, 50, 100, 100));
    CHECK(!z.contains(30, 50, 100, 100));
    CHECK(z.contains(100, 100, 200, 200)); // same point at twice the size
    CHECK(!z.contains(70, 70, 100, 100));
}

static void zone_loads_from_json(void)
{
    const char *td = std::getenv("TMPDIR");   // $TMPDIR, else /tmp
    std::string ps = std::string(td && *td ? td : "/tmp") + "/gl-test-zone.json";
    const char *p = ps.c_str();
    std::ofstream(p) << "{\"reference_size\": [768, 576], \"danger\": [[1,2],[30,2],[30,40.5]]}";
    Zone z;
    std::string err;
    CHECK(z.load(p, err));
    CHECK_EQ(z.ref_w, 768);
    CHECK_EQ(z.pts.size(), 3);
    CHECK(std::fabs(z.pts[2].second - 40.5f) < 1e-4);
    std::ofstream(p) << "{\"reference_size\": [768, 576], \"danger\": [[1,2]]}";
    CHECK(!z.load(p, err));
    remove(p);
}

static void feet_inside_counts(void)
{
    Zone z = square_zone();
    Occupancy o;
    std::vector<bool> in;
    // standing with feet at (50, 55); head well outside the zone
    std::vector<Box> people = {{45, 10, 55, 55, 0.9f}};
    CHECK_EQ(o.update(z, people, 100, 100, 1000, in), 1);
    CHECK(in[0]);
}

static void reach_over_the_line_counts(void)
{
    Zone z = square_zone();
    Occupancy o;
    std::vector<bool> in;
    // feet outside (y2 = 80), but the box covers a good part of the zone
    std::vector<Box> people = {{35, 30, 55, 80, 0.9f}};
    CHECK_EQ(o.update(z, people, 100, 100, 1000, in), 1);
    std::vector<Box> far = {{0, 0, 10, 30, 0.9f}};
    Occupancy o2;
    CHECK_EQ(o2.update(z, far, 100, 100, 1000, in), 0);
}

static void occupancy_holds_through_a_flicker(void)
{
    Zone z = square_zone();
    Occupancy o(1000);
    std::vector<bool> in;
    std::vector<Box> person = {{45, 10, 55, 55, 0.9f}}, none;
    uint64_t ms = 1000000;
    o.update(z, person, 100, 100, 100 * ms, in);
    o.update(z, none, 100, 100, 200 * ms, in); // the detector missed them
    CHECK(o.occupied(200 * ms));
    CHECK(o.occupied(1099 * ms));
    CHECK(!o.occupied(1100 * ms));
}

static Frame textured(int w, int h, int dx, uint8_t base)
{
    Frame f;
    f.w = w;
    f.h = h;
    f.rgb.resize(size_t(w * h * 3));
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int xx = x - dx;
            // non-repeating blocks, so a shift has exactly one best match
            unsigned bx = unsigned(xx + 1000) / 12, by = unsigned(y) / 12;
            unsigned hsh = (bx * 73856093u) ^ (by * 19349663u);
            hsh = (hsh ^ (hsh >> 13)) * 0x5bd1e995u;
            uint8_t v = uint8_t(base + ((hsh >> 24) % 120) + ((xx * 7 + y * 13) % 5));
            memset(&f.rgb[size_t((y * w + x) * 3)], v, 3);
        }
    return f;
}

static void view_check_passes_a_normal_scene(void)
{
    ViewCheck vc;
    int bad = 0;
    for (int i = 0; i < 20; i++) {
        Frame f = textured(320, 240, i % 2, 60); // tiny jitter: live sensor
        bad += vc.check(f) != GL_BLIND_NONE;
    }
    CHECK_EQ(bad, 0);
}

static void view_check_dark_and_blocked(void)
{
    ViewCheck vc;
    Frame dark = textured(320, 240, 0, 0);
    for (auto &p : dark.rgb) p = uint8_t(p / 20);
    CHECK_EQ(vc.check(dark), GL_BLIND_DARK);
    Frame flat;
    flat.w = 320;
    flat.h = 240;
    flat.rgb.assign(320 * 240 * 3, 150);
    ViewCheck vc2;
    CHECK_EQ(vc2.check(flat), GL_BLIND_BLOCKED);
}

static void view_check_frozen_after_a_second(void)
{
    ViewCheck vc;
    Frame f = textured(320, 240, 0, 60);
    int first_frozen = -1;
    for (int i = 0; i < 20; i++)
        if (vc.check(f) == GL_BLIND_FROZEN && first_frozen < 0) first_frozen = i;
    CHECK_EQ(first_frozen, 12);
}

static void view_check_camera_moved(void)
{
    ViewCheck vc;
    for (int i = 0; i < 8; i++)
        CHECK_EQ(vc.check(textured(320, 240, i % 2, 60)), GL_BLIND_NONE);
    // the camera is knocked 40 px sideways (12% of the width)
    CHECK_EQ(vc.check(textured(320, 240, 40, 60)), GL_BLIND_MOVED);
}

static void letterbox_pads_and_swaps(void)
{
    Frame f;
    f.w = 4;
    f.h = 2;
    f.rgb.assign(4 * 2 * 3, 0);
    for (int i = 0; i < 8; i++) {
        f.rgb[size_t(i * 3)] = 200; // R
        f.rgb[size_t(i * 3 + 2)] = 10; // B
    }
    std::vector<float> out;
    Letterbox lb = letterbox_bgr_chw(f, 8, out);
    CHECK(std::fabs(lb.ratio - 2.0f) < 1e-6);
    CHECK(std::fabs(out[0] - 10.0f) < 1e-3);           // plane 0 is blue
    CHECK(std::fabs(out[2 * 64] - 200.0f) < 1e-3);     // plane 2 is red
    CHECK(std::fabs(out[7 * 8] - 114.0f) < 1e-3);      // bottom rows are padding
}

static void decode_finds_and_suppresses(void)
{
    const int size = 64, anchors = 64 + 16 + 4, E = 85;
    std::vector<float> raw(size_t(anchors * E), 0.0f);
    auto put = [&](int idx, float dx, float dy, float s) {
        float *p = &raw[size_t(idx * E)];
        p[0] = dx; p[1] = dy; p[2] = std::log(2.0f); p[3] = std::log(4.0f);
        p[4] = s; p[5] = 1.0f;
    };
    put(9, 0.5f, 0.5f, 0.9f);  // stride 8 grid (1,1): centre (12,12), 16x32
    put(10, 0.0f, 0.5f, 0.8f); // overlapping neighbour, suppressed
    put(70, 0.5f, 0.5f, 0.2f); // below threshold
    auto boxes = decode_yolox(raw.data(), anchors, E, size, 1.0f, 0.3f, 0.45f);
    CHECK_EQ(boxes.size(), 1);
    CHECK(std::fabs(boxes[0].x1 - 4.0f) < 1e-3);
    CHECK(std::fabs(boxes[0].y2 - 28.0f) < 1e-3);
}

static void feed_guard_catches_identical_frames_fast(void)
{
    FeedGuard g;
    Frame f = textured(320, 240, 0, 60);
    uint64_t t = 1000000000ull;
    f.t_ns = t;
    CHECK_EQ(g.check(f), GL_BLIND_NONE);
    f.t_ns += 100000000ull;
    CHECK_EQ(g.check(f), GL_BLIND_NONE); /* one repeat can be a static scene on a noiseless frame */
    f.t_ns += 100000000ull;
    CHECK_EQ(g.check(f), GL_BLIND_FROZEN); /* second repeat: 200 ms at 10 fps */
    Frame live = textured(320, 240, 1, 60);
    live.t_ns = f.t_ns + 100000000ull;
    CHECK_EQ(g.check(live), GL_BLIND_NONE); /* recovers on a changed frame */
}

static void feed_guard_catches_stuck_timestamps(void)
{
    FeedGuard g;
    Frame a = textured(320, 240, 0, 60), b = textured(320, 240, 1, 60);
    a.t_ns = 5000;
    b.t_ns = 5000; /* new pixels, same capture time: a looping buffer */
    CHECK_EQ(g.check(a), GL_BLIND_NONE);
    CHECK_EQ(g.check(b), GL_BLIND_FROZEN);
}

static void file_source_stamps_capture_schedule(void)
{
    /* 3 frames at 10 fps, real-time pacing: stamps are 100 ms apart and
     * taken from the schedule, not from when the read returned */
#if defined(__QNX__)
    /* the QNX build reads frames from libcamapi; there is no ffmpeg on target */
    printf("  (skipped on QNX: no ffmpeg; frames come from libcamapi)\n");
    return;
#endif
    const char *clip = "data/courtyard.mp4";
    FILE *probe = fopen(clip, "rb");
    if (!probe) { printf("  (skipped: run from the repo root)\n"); return; }
    fclose(probe);
    auto src = open_ffmpeg(clip, 160, 120, 10, true, false);
    Frame f;
    uint64_t t[3];
    for (int i = 0; i < 3; i++) {
        CHECK(src->next(f));
        t[i] = f.t_ns;
    }
    CHECK_EQ((t[1] - t[0]) / 1000000ull, 100);
    CHECK_EQ((t[2] - t[1]) / 1000000ull, 100);
}

int main()
{
    RUN(zone_contains_scales_with_frame);
    RUN(zone_loads_from_json);
    RUN(feet_inside_counts);
    RUN(reach_over_the_line_counts);
    RUN(occupancy_holds_through_a_flicker);
    RUN(view_check_passes_a_normal_scene);
    RUN(view_check_dark_and_blocked);
    RUN(view_check_frozen_after_a_second);
    RUN(view_check_camera_moved);
    RUN(letterbox_pads_and_swaps);
    RUN(decode_finds_and_suppresses);
    RUN(feed_guard_catches_identical_frames_fast);
    RUN(feed_guard_catches_stuck_timestamps);
    RUN(file_source_stamps_capture_schedule);
    TEST_MAIN_END();
}
