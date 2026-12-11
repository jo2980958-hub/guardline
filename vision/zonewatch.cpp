// zonewatch: the vision channel. Every analysed frame becomes one permit to
// /dev/estop that says what was seen; nothing else keeps the machine running.
// There is deliberately no keep-alive thread: if inference stalls, permits
// stop, and the driver's deadline stops the machine.
//
//   zonewatch --video data/courtyard.mp4 --zone data/courtyard-zone.json
//   zonewatch --video clip.mp4 --zone z.json --no-estop --fast --log out.jsonl
//
// Copyright 2026 guardline authors. MIT licence.
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <string>
#include <sys/mman.h>
#include <unistd.h>
#if defined(__QNX__)
#include <sys/neutrino.h>
#include <sys/trace.h>
#endif

#include "gl_channel.h"
#include "guardline/view.h"
#include "vision.h"

using namespace gl;

static volatile sig_atomic_t quit_flag;
static void on_term(int) { quit_flag = 1; }

static uint64_t now_ns()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
}

static gl_view_t *open_view()
{
    int fd = shm_open(GL_VIEW_SHM, O_RDWR | O_CREAT, 0644);
    if (fd < 0) return nullptr;
    if (ftruncate(fd, sizeof(gl_view_t)) != 0) {
        close(fd);
        return nullptr;
    }
    void *m = mmap(nullptr, sizeof(gl_view_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (m == MAP_FAILED) return nullptr;
    auto *v = static_cast<gl_view_t *>(m);
    v->magic = GL_VIEW_MAGIC;
    return v;
}

static void publish(gl_view_t *v, const Frame &f, const Zone &z, const std::vector<Box> &people,
                    const std::vector<bool> &inside, uint32_t flags, int blind, int occ,
                    uint64_t decided, const gl_permit_reply_t *rep, float infer_ms, float fps)
{
    __atomic_add_fetch(&v->seq, 1, __ATOMIC_ACQ_REL); // odd: writing
    v->w = GL_VIEW_W;
    v->h = GL_VIEW_H;
    v->frame_ns = f.t_ns;
    v->decided_ns = decided;
    v->frame_index = f.index;
    v->flags = flags;
    v->blind_code = uint32_t(blind);
    v->occupants = uint32_t(occ);
    v->nboxes = uint32_t(std::min<size_t>(people.size(), GL_VIEW_MAXBOX));
    for (uint32_t i = 0; i < v->nboxes; i++)
        v->boxes[i] = {people[i].x1 / f.w, people[i].y1 / f.h, people[i].x2 / f.w,
                       people[i].y2 / f.h, people[i].score,
                       !inside[i] ? 0u
                       : z.contains((people[i].x1 + people[i].x2) * 0.5f, people[i].y2, f.w, f.h) ? 1u : 2u};
    v->zone_n = uint32_t(z.pts.size());
    for (size_t i = 0; i < z.pts.size() && i < GL_VIEW_MAXPTS; i++) {
        v->zone[i][0] = z.pts[i].first / float(z.ref_w);
        v->zone[i][1] = z.pts[i].second / float(z.ref_h);
    }
    v->driver_state = rep ? rep->state : 0xffffffffu;
    v->accepted = rep ? rep->accepted : 0;
    v->infer_ms = infer_ms;
    v->fps = fps;
    for (int y = 0; y < GL_VIEW_H; y++) {
        int sy = y * f.h / GL_VIEW_H;
        for (int x = 0; x < GL_VIEW_W; x++) {
            int sx = x * f.w / GL_VIEW_W;
            memcpy(&v->rgb[size_t((y * GL_VIEW_W + x) * 3)], &f.rgb[size_t((sy * f.w + sx) * 3)], 3);
        }
    }
    __atomic_add_fetch(&v->seq, 1, __ATOMIC_ACQ_REL); // even: done
}

static void usage()
{
    fprintf(stderr,
            "usage: zonewatch (--video PATH | --camera UNIT) --zone ZONE.json [--size 768x576] [--fps 10]\n"
            "                 [--model models/yolox_tiny.onnx] [--threads 2] [--score 0.3]\n"
            "                 [--estop PATH] [--no-estop] [--fast] [--loop] [--log OUT.jsonl]\n"
            "                 [--no-view] [--frames N]\n");
}

int main(int argc, char **argv)
{
    std::string video, zone_path, model = "models/yolox_tiny.onnx", log_path;
    int camera_unit = -1;
    const char *estop_path = nullptr;
    int w = 768, h = 576, threads = 2;
    long max_frames = -1; // stop after this many frames (a looping camera never ends)
    double fps = 10;
    float score = 0.3f;
    bool use_estop = true, fast = false, loop = false, use_view = true;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto val = [&]() -> const char * {
            if (i + 1 >= argc) { usage(); exit(2); }
            return argv[++i];
        };
        if (a == "--video") video = val();
        else if (a == "--camera") camera_unit = atoi(val());
        else if (a == "--zone") zone_path = val();
        else if (a == "--model") model = val();
        else if (a == "--size") { if (sscanf(val(), "%dx%d", &w, &h) != 2) { usage(); return 2; } }
        else if (a == "--fps") fps = atof(val());
        else if (a == "--threads") threads = atoi(val());
        else if (a == "--score") score = float(atof(val()));
        else if (a == "--estop") estop_path = val();
        else if (a == "--no-estop") use_estop = false;
        else if (a == "--fast") fast = true;
        else if (a == "--loop") loop = true;
        else if (a == "--log") log_path = val();
        else if (a == "--no-view") use_view = false;
        else if (a == "--frames") max_frames = atol(val());
        else { usage(); return 2; }
    }
    if ((video.empty() == (camera_unit < 0)) || zone_path.empty()) { usage(); return 2; }
#if !defined(__QNX__)
    if (camera_unit >= 0) {
        fprintf(stderr, "zonewatch: --camera needs the QNX build (libcamapi); use --video here\n");
        return 2;
    }
#endif

    Zone zone;
    std::string err;
    if (!zone.load(zone_path, err)) {
        fprintf(stderr, "zonewatch: %s\n", err.c_str());
        return 1;
    }
    std::unique_ptr<Detector> det;
    try {
        det = open_yolox(model, threads, score);
    } catch (const std::exception &e) {
        fprintf(stderr, "zonewatch: model %s: %s\n", model.c_str(), e.what());
        return 1;
    }
    std::unique_ptr<FrameSource> src;
#if defined(__QNX__)
    if (camera_unit >= 0) {
        try {
            src = open_camera(camera_unit, 960);
        } catch (const std::exception &e) {
            fprintf(stderr, "zonewatch: camera unit %d: %s\n", camera_unit, e.what());
            return 1;
        }
    }
#endif
    if (!src)
        src = open_ffmpeg(video, w, h, fps, !fast, loop);

    gl_channel_t ch;
    bool have_ch = false;
    auto connect = [&]() {
        if (!use_estop || have_ch) return;
        int e = glch_open(&ch, estop_path, "zonewatch");
        if (e == 0) {
            have_ch = true;
            fprintf(stderr, "zonewatch: vision channel claimed, deadline %u ms\n", ch.hb_timeout_ms);
        }
    };
    connect();
    if (use_estop && !have_ch)
        fprintf(stderr, "zonewatch: cannot claim the vision channel yet; will keep trying\n");

    gl_view_t *view = use_view ? open_view() : nullptr;
    FILE *log = log_path.empty() ? nullptr : fopen(log_path.c_str(), "w");
    signal(SIGINT, on_term);
    signal(SIGTERM, on_term);
    signal(SIGPIPE, SIG_IGN);

    ViewCheck vc;
    FeedGuard feed;
    Occupancy occ;
    Frame f;
    std::vector<Box> people;
    std::vector<bool> inside;
    double fps_est = 0;
    uint64_t last_t = 0;
    long done = 0;
    while (!quit_flag && (max_frames < 0 || done++ < max_frames) && src->next(f)) {
        ViewStats vs;
        int blind = feed.check(f);
        int slow = vc.check(f, &vs); // always run, so its history stays current
        if (!blind)
            blind = slow;
        people.clear();
        inside.clear();
        int n_in = 0;
        if (blind == GL_BLIND_NONE) {
            people = det->people(f);
            n_in = occ.update(zone, people, f.w, f.h, f.t_ns, inside);
        }
        // While blind the occupancy hold keeps running: a person seen just
        // before the camera went blind still counts for the hold time. The
        // driver also needs fresh clear frames after blindness before a reset.
        bool occupied = blind == GL_BLIND_NONE && (n_in > 0 || occ.occupied(f.t_ns));
        uint32_t flags = 0;
        if (blind == GL_BLIND_NONE) flags |= GL_PERMIT_VIEW_OK;
        if (blind == GL_BLIND_NONE && !occupied) flags |= GL_PERMIT_ZONE_CLEAR;
        uint64_t decided = now_ns();
#if defined(__QNX__)
        // user event 31: decision made, permit about to go (a: frame index, b: flags)
        TraceEvent(_NTO_TRACE_INSERTSUSEREVENT, _NTO_TRACE_USERFIRST + 31, int(f.index), int(flags));
#endif

        const gl_permit_reply_t *rep = nullptr;
        connect();
        if (have_ch) {
            int e = glch_send(&ch, flags, uint16_t(n_in), uint16_t(blind), f.t_ns, decided);
            if (e == 0) {
                rep = &ch.last;
            } else {
                fprintf(stderr, "zonewatch: permit failed (%s); reconnecting\n", strerror(e));
                glch_close(&ch);
                have_ch = false;
            }
        }
        if (last_t) {
            double inst = 1e9 / double(f.t_ns - last_t);
            fps_est = fps_est ? 0.9 * fps_est + 0.1 * inst : inst;
        }
        last_t = f.t_ns;
        if (view)
            publish(view, f, zone, people, inside, flags, blind, n_in, decided, rep,
                    float(blind == GL_BLIND_NONE ? det->last_ms() : 0.0), float(fps_est));
        if (log) {
            fprintf(log,
                    "{\"frame\":%u,\"t_ns\":%llu,\"decided_ns\":%llu,\"people\":%zu,\"in_zone\":%d,"
                    "\"occupied\":%d,\"blind\":%d,\"infer_ms\":%.2f,\"luma\":%.0f,\"edges\":%.4f,"
                    "\"absdiff\":%.3f,\"shift\":%d,\"state\":%d",
                    f.index, (unsigned long long)f.t_ns, (unsigned long long)decided, people.size(),
                    n_in, occupied ? 1 : 0, blind, blind == GL_BLIND_NONE ? det->last_ms() : 0.0,
                    vs.median_luma, vs.edge_fraction, vs.mean_absdiff, vs.shift_px,
                    rep ? int(rep->state) : -1);
            fprintf(log, ",\"boxes\":[");
            for (size_t i = 0; i < people.size(); i++)
                fprintf(log, "%s[%.0f,%.0f,%.0f,%.0f,%.2f,%d]", i ? "," : "", people[i].x1,
                        people[i].y1, people[i].x2, people[i].y2, people[i].score,
                        inside[i] ? 1 : 0);
            fprintf(log, "]}\n");
        }
    }
    if (log) fclose(log);
    if (have_ch) glch_close(&ch); // the driver stops the machine: vision-closed
    return 0;
}
