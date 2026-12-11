// Frames from the QNX Sensor Framework through the Camera library (libcamapi),
// in event mode: the camera service delivers a pulse per frame on a private
// channel, and we fetch and return the buffer. Works the same for a real
// camera (Pi 5: unit 3 = Camera Module 3, unit 5 = USB) and for a file_camera
// unit on QEMU that plays an uncompressed .mov (target/sensor-qemu.conf).
//
// Written against the libcamapi calls used by QNX's camera_example2_events
// sample (Apache-2.0); no code copied. Run on the QNX 8.0 quick-start image
// (QEMU) with a file_camera unit: logs/qemu/.
//
// Copyright 2026 guardline authors. MIT licence.
#include "vision.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <stdexcept>

#include <camera/camera_api.h>
#include <sys/neutrino.h>
#include <sys/siginfo.h>
#include <sys/trace.h>

namespace gl {

namespace {

constexpr int PULSE_FRAME = _PULSE_CODE_MINAVAIL + 3;

uint64_t now_ns()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
}

inline uint8_t clamp8(int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

inline void yuv_to_rgb(int y, int u, int v, uint8_t *o)
{
    int c = y - 16, d = u - 128, e = v - 128;
    o[0] = clamp8((298 * c + 409 * e + 128) >> 8);
    o[1] = clamp8((298 * c - 100 * d - 208 * e + 128) >> 8);
    o[2] = clamp8((298 * c + 516 * d + 128) >> 8);
}

class CamapiSource : public FrameSource {
public:
    CamapiSource(int unit, int max_w) : max_w_(max_w)
    {
        if (camera_open(camera_unit_t(unit), CAMERA_MODE_DREAD | CAMERA_MODE_PREAD, &h_) != CAMERA_EOK ||
            h_ == CAMERA_HANDLE_INVALID)
            throw std::runtime_error("camera_open failed for unit " + std::to_string(unit));
        // Headless: no viewfinder window. By default camapi creates a Screen window for the
        // viewfinder; the service then holds Screen buffers on our behalf, and on a SIGKILL of
        // zonewatch they were never released (~22 MB of Screen memory per restart).
        // We read frames with camera_get_viewfinder_buffers, so a window is never needed.
        if (camera_set_vf_property(h_, CAMERA_IMGPROP_CREATEWINDOW, 0) != CAMERA_EOK)
            throw std::runtime_error("camera_set_vf_property(CREATEWINDOW=0) failed");
        if (camera_start_viewfinder(h_, nullptr, nullptr, nullptr) != CAMERA_EOK)
            throw std::runtime_error("camera_start_viewfinder failed");
        chid_ = ChannelCreate(_NTO_CHF_PRIVATE);
        coid_ = ConnectAttach(0, 0, chid_, _NTO_SIDE_CHANNEL, 0);
        if (chid_ < 0 || coid_ < 0)
            throw std::runtime_error("channel for camera events");
        struct sigevent ev;
        SIGEV_PULSE_INIT(&ev, coid_, -1, PULSE_FRAME, 0);
        if (camera_enable_viewfinder_event(h_, CAMERA_EVENTMODE_READONLY, &key_, &ev) != CAMERA_EOK)
            throw std::runtime_error("camera_enable_viewfinder_event failed");
    }

    ~CamapiSource() override
    {
        if (key_ != -1) camera_disable_event(h_, key_);
        if (h_ != CAMERA_HANDLE_INVALID) {
            camera_stop_viewfinder(h_);
            camera_close(h_);
        }
        if (coid_ >= 0) ConnectDetach(coid_);
        if (chid_ >= 0) ChannelDestroy(chid_);
    }

    bool next(Frame &f) override
    {
        for (;;) {
            // Wait for the next frame-ready pulse. No timeout: if the camera
            // stops, permits stop and the driver's deadline stops the machine.
            struct _pulse p;
            if (MsgReceivePulse(chid_, &p, sizeof p, nullptr) == -1) {
                if (errno == EINTR) continue;
                return false;
            }
            if (p.code != PULSE_FRAME) continue;
            camera_buffer_t buf;
            if (camera_get_viewfinder_buffers(h_, key_, &buf, nullptr) != CAMERA_EOK)
                return false;
            uint64_t arrived = now_ns();
            bool ok = convert(buf, f); // copy out so the buffer goes back at once
            camera_return_buffer(h_, &buf);
            if (!ok) {
                fprintf(stderr, "zonewatch: camera frame type %d not handled\n", int(buf.frametype));
                return false;
            }
            f.t_ns = capture_time(uint64_t(buf.frametimestamp), arrived);
            f.index = index_++;
            // user event 30: frame in hand (a: index, b: camera stamp -> arrival, us)
            TraceEvent(_NTO_TRACE_INSERTSUSEREVENT, _NTO_TRACE_USERFIRST + 30, int(f.index),
                       int((arrived - f.t_ns) / 1000ull));
            return true;
        }
    }

private:
    // The buffer carries the frame timestamp in microseconds, referenced to
    // CLOCK_MONOTONIC unless the sensor config names another clock
    // (camera_defs.h). On QEMU it is CLOCK_MONOTONIC: stamps land 60-80 ms
    // before zonewatch's decision. If a configured clock makes it read as
    // anything but a recent CLOCK_MONOTONIC time, anchor it to our clock at
    // the first frame and follow its increments, never later than arrival.
    // Either way a frame the sensor repeats keeps its old timestamp, which
    // FeedGuard flags as frozen.
    uint64_t capture_time(uint64_t ts_us, uint64_t arrived)
    {
        uint64_t ts = ts_us * 1000ull;
        if (ts && ts <= arrived && arrived - ts < 2000000000ull)
            return ts;
        if (!anchor_set_) {
            anchor_cam_ = ts;
            anchor_local_ = arrived;
            anchor_set_ = true;
        }
        uint64_t t = anchor_local_ + (ts >= anchor_cam_ ? ts - anchor_cam_ : 0);
        return t < arrived ? t : arrived;
    }

    bool convert(const camera_buffer_t &b, Frame &f)
    {
        uint32_t w, h, stride;
        switch (b.frametype) {
        case CAMERA_FRAMETYPE_NV12:
            w = b.framedesc.nv12.width; h = b.framedesc.nv12.height; stride = b.framedesc.nv12.stride;
            break;
        case CAMERA_FRAMETYPE_RGB8888:
            w = b.framedesc.rgb8888.width; h = b.framedesc.rgb8888.height; stride = b.framedesc.rgb8888.stride;
            break;
        case CAMERA_FRAMETYPE_BGR8888:
            w = b.framedesc.bgr8888.width; h = b.framedesc.bgr8888.height; stride = b.framedesc.bgr8888.stride;
            break;
        case CAMERA_FRAMETYPE_YCBYCR:
            w = b.framedesc.ycbycr.width; h = b.framedesc.ycbycr.height; stride = b.framedesc.ycbycr.stride;
            break;
        default:
            return false;
        }
        // nearest-neighbour downscale to at most max_w_ wide; inference
        // letterboxes to 416 anyway
        int step = int((w + uint32_t(max_w_) - 1) / uint32_t(max_w_));
        if (step < 1) step = 1;
        f.w = int(w) / step;
        f.h = int(h) / step;
        f.rgb.resize(size_t(f.w * f.h * 3));
        const uint8_t *base = b.framebuf;
        for (int y = 0; y < f.h; y++) {
            const uint8_t *row = base + size_t(y * step) * stride;
            uint8_t *o = &f.rgb[size_t(y * f.w * 3)];
            for (int x = 0; x < f.w; x++, o += 3) {
                int sx = x * step;
                switch (b.frametype) {
                case CAMERA_FRAMETYPE_RGB8888:
                case CAMERA_FRAMETYPE_BGR8888: {
                    // camera_defs.h: RGB8888 is bytes R,G,B,A and BGR8888 is
                    // B,G,R,A (checked on QEMU against the source clip:
                    // logs/qemu/camera-colour/).
                    const uint8_t *p = row + sx * 4;
                    bool bgr = b.frametype == CAMERA_FRAMETYPE_BGR8888;
                    o[0] = bgr ? p[2] : p[0];
                    o[1] = p[1];
                    o[2] = bgr ? p[0] : p[2];
                    break;
                }
                case CAMERA_FRAMETYPE_YCBYCR: {
                    const uint8_t *p = row + (sx & ~1) * 2; // Y0 Cb Y1 Cr
                    yuv_to_rgb(p[(sx & 1) ? 2 : 0], p[1], p[3], o);
                    break;
                }
                default: { // NV12: Y plane, then interleaved CbCr at uv_offset
                    const uint8_t *uv = base + b.framedesc.nv12.uv_offset +
                                        size_t((y * step) / 2) * b.framedesc.nv12.uv_stride + (sx & ~1);
                    yuv_to_rgb(row[sx], uv[0], uv[1], o);
                    break;
                }
                }
            }
        }
        return true;
    }

    camera_handle_t h_ = CAMERA_HANDLE_INVALID;
    camera_eventkey_t key_ = -1;
    int chid_ = -1, coid_ = -1;
    int max_w_;
    uint32_t index_ = 0;
    bool anchor_set_ = false;
    uint64_t anchor_cam_ = 0, anchor_local_ = 0;
};

} // namespace

std::unique_ptr<FrameSource> open_camera(int unit, int max_w)
{
    return std::make_unique<CamapiSource>(unit, max_w);
}

} // namespace gl
