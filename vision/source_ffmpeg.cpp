// Frames from any file ffmpeg can read, through a pipe as raw RGB.
// For host tests and replay. On QNX the camera source is source_camapi.cpp.
// Copyright 2026 guardline authors. MIT licence.
#include "vision.h"

#include <cerrno>
#include <cstdio>
#include <ctime>
#include <string>

namespace gl {

static uint64_t now_ns()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
}

class FfmpegSource : public FrameSource {
public:
    FfmpegSource(std::string path, int w, int h, double fps, bool rt, bool loop)
        : path_(std::move(path)), w_(w), h_(h), fps_(fps), rt_(rt), loop_(loop) {}
    ~FfmpegSource() override { close(); }

    bool next(Frame &f) override
    {
        for (int attempt = 0; attempt < 2; attempt++) {
            if (!pipe_ && !open())
                return false;
            f.w = w_;
            f.h = h_;
            f.rgb.resize(size_t(w_ * h_ * 3));
            if (fread(f.rgb.data(), 1, f.rgb.size(), pipe_) == f.rgb.size()) {
                // Capture time. Live, this is when a camera would have taken
                // the frame (the pacing schedule), not when we finished
                // decoding it: if decoding or inference falls behind, the
                // frame's age grows and the driver's frame-age rule rejects
                // the permit. In --fast evaluation runs it is arrival time.
                f.t_ns = rt_ ? pace() : now_ns();
                f.index = index_++;
                return true;
            }
            close();
            if (!loop_)
                return false;
        }
        return false;
    }

private:
    bool open()
    {
        char cmd[1024];
        snprintf(cmd, sizeof cmd,
                 "ffmpeg -nostdin -loglevel fatal -i '%s' -vf scale=%d:%d,fps=%g "
                 "-f rawvideo -pix_fmt rgb24 -",
                 path_.c_str(), w_, h_, fps_);
        pipe_ = popen(cmd, "r");
        start_ = 0;
        return pipe_ != nullptr;
    }
    void close()
    {
        if (pipe_) pclose(pipe_);
        pipe_ = nullptr;
    }
    // Sleeps until the frame is due; returns the due time.
    uint64_t pace()
    {
        uint64_t t = now_ns();
        if (!start_) {
            start_ = t;
            emitted_ = 0;
        }
        uint64_t due = start_ + uint64_t(double(emitted_++) * 1e9 / fps_);
        if (due > t) {
            timespec ts{time_t((due - t) / 1000000000ull), long((due - t) % 1000000000ull)};
            while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {}
        }
        return due;
    }

    std::string path_;
    int w_, h_;
    double fps_;
    bool rt_, loop_;
    FILE *pipe_ = nullptr;
    uint32_t index_ = 0;
    uint64_t start_ = 0, emitted_ = 0;
};

std::unique_ptr<FrameSource> open_ffmpeg(const std::string &path, int w, int h, double fps,
                                         bool realtime, bool loop)
{
    return std::make_unique<FfmpegSource>(path, w, h, fps, realtime, loop);
}

} // namespace gl
