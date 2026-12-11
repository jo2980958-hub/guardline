// guardline vision: zone geometry, view check, YOLOX pre/post-processing.
// Copyright 2026 guardline authors. MIT licence.
#include "vision.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include "guardline/view.h"

namespace gl {

// ---- zone -----------------------------------------------------------------

static std::vector<float> numbers_after(const std::string &s, const std::string &key)
{
    std::vector<float> out;
    size_t p = s.find("\"" + key + "\"");
    if (p == std::string::npos)
        return out;
    p = s.find('[', p);
    if (p == std::string::npos)
        return out;
    int depth = 0;
    std::string num;
    for (size_t i = p; i < s.size(); i++) {
        char c = s[i];
        if (c == '[') depth++;
        if ((c >= '0' && c <= '9') || c == '.' || c == '-' || c == 'e') {
            num += c;
            continue;
        }
        if (!num.empty()) {
            out.push_back(std::stof(num));
            num.clear();
        }
        if (c == ']' && --depth == 0)
            break;
    }
    return out;
}

bool Zone::load(const std::string &path, std::string &err)
{
    std::ifstream f(path);
    if (!f) {
        err = "cannot open " + path;
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string s = ss.str();
    auto ref = numbers_after(s, "reference_size");
    auto pts = numbers_after(s, "danger");
    if (ref.size() != 2 || pts.size() < 6 || pts.size() % 2 || pts.size() / 2 > GL_VIEW_MAXPTS) {
        err = "zone file needs reference_size [w,h] and danger [[x,y],...] (3 to 16 points)";
        return false;
    }
    ref_w = int(ref[0]);
    ref_h = int(ref[1]);
    this->pts.clear();
    for (size_t i = 0; i < pts.size(); i += 2)
        this->pts.emplace_back(pts[i], pts[i + 1]);
    return true;
}

bool Zone::contains(float x, float y, int fw, int fh) const
{
    // scale the point into reference pixels (a scale change, not a camera move)
    float rx = x * float(ref_w) / float(fw), ry = y * float(ref_h) / float(fh);
    bool in = false;
    for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
        auto [xi, yi] = pts[i];
        auto [xj, yj] = pts[j];
        if (((yi > ry) != (yj > ry)) && (rx < (xj - xi) * (ry - yi) / (yj - yi) + xi))
            in = !in;
    }
    return in;
}

float Zone::overlap(const Box &b, int fw, int fh) const
{
    const int n = 8;
    int hit = 0;
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) {
            float x = b.x1 + (b.x2 - b.x1) * (i + 0.5f) / n;
            float y = b.y1 + (b.y2 - b.y1) * (j + 0.5f) / n;
            hit += contains(x, y, fw, fh);
        }
    return float(hit) / float(n * n);
}

int Occupancy::update(const Zone &z, const std::vector<Box> &people, int fw, int fh,
                      uint64_t t_ns, std::vector<bool> &inside)
{
    inside.assign(people.size(), false);
    int n = 0;
    for (size_t i = 0; i < people.size(); i++) {
        const Box &b = people[i];
        bool feet = z.contains((b.x1 + b.x2) * 0.5f, b.y2, fw, fh);
        if (feet || z.overlap(b, fw, fh) >= overlap_min_) {
            inside[i] = true;
            n++;
        }
    }
    if (n)
        last_inside_ns_ = t_ns ? t_ns : 1;
    return n;
}

// ---- frozen feed, fast path ------------------------------------------------

int FeedGuard::check(const Frame &f)
{
    uint64_t h = 1469598103934665603ull; // FNV-1a over a sparse sample
    size_t step = f.rgb.size() > 65536 ? f.rgb.size() / 65536 : 1;
    for (size_t i = 0; i < f.rgb.size(); i += step)
        h = (h ^ f.rgb[i]) * 1099511628211ull;
    bool stale_time = have_ && f.t_ns <= last_t_;
    same_ = have_ && h == last_hash_ ? same_ + 1 : 0;
    have_ = true;
    last_hash_ = h;
    if (f.t_ns > last_t_)
        last_t_ = f.t_ns;
    return (stale_time || same_ >= repeats_) ? GL_BLIND_FROZEN : GL_BLIND_NONE;
}

// ---- view check -----------------------------------------------------------

int ViewCheck::check(const Frame &f, ViewStats *st)
{
    int ww = c_.work_w, wh = std::max(1, f.h * ww / std::max(1, f.w));
    if (ww != ww_ || wh != wh_) {
        ww_ = ww;
        wh_ = wh;
        prev_.clear();
        have_ref_ = false;
        good_ = 0;
        frozen_run_ = 0;
    }
    // box-filter downscale to grey
    std::vector<uint8_t> g(size_t(ww * wh));
    int hist[256] = {0};
    for (int y = 0; y < wh; y++)
        for (int x = 0; x < ww; x++) {
            int x0 = x * f.w / ww, x1 = std::max(x0 + 1, (x + 1) * f.w / ww);
            int y0 = y * f.h / wh, y1 = std::max(y0 + 1, (y + 1) * f.h / wh);
            unsigned sum = 0, cnt = 0;
            for (int yy = y0; yy < y1; yy += 2)
                for (int xx = x0; xx < x1; xx += 2) {
                    const uint8_t *p = &f.rgb[size_t((yy * f.w + xx) * 3)];
                    sum += (77u * p[0] + 150u * p[1] + 29u * p[2]) >> 8;
                    cnt++;
                }
            uint8_t v = uint8_t(sum / std::max(1u, cnt));
            g[size_t(y * ww + x)] = v;
            hist[v]++;
        }
    auto pct = [&](double q) {
        int target = int(q * ww * wh), acc = 0;
        for (int i = 0; i < 256; i++)
            if ((acc += hist[i]) > target) return i;
        return 255;
    };
    ViewStats s;
    s.median_luma = float(pct(0.5));
    s.luma_range = float(pct(0.95) - pct(0.05));

    // gradient magnitude; edge fraction
    std::vector<uint8_t> grad(g.size(), 0);
    int edges = 0;
    for (int y = 1; y < wh - 1; y++)
        for (int x = 1; x < ww - 1; x++) {
            int i = y * ww + x;
            int gx = g[i + 1] - g[i - 1], gy = g[i + ww] - g[i - ww];
            int m = std::min(255, std::abs(gx) + std::abs(gy));
            grad[size_t(i)] = uint8_t(m);
            edges += m > 40;
        }
    s.edge_fraction = float(edges) / float(ww * wh);

    // frozen: sustained near-zero mean difference
    if (prev_.size() == g.size()) {
        uint64_t d = 0;
        for (size_t i = 0; i < g.size(); i++)
            d += uint64_t(std::abs(int(g[i]) - int(prev_[i])));
        s.mean_absdiff = float(d) / float(g.size());
        frozen_run_ = s.mean_absdiff < c_.frozen_mean_absdiff ? frozen_run_ + 1 : 0;
    }
    prev_ = g;
    s.frozen_run = frozen_run_;

    int code = GL_BLIND_NONE;
    if (s.median_luma < c_.min_median_luma && s.luma_range < c_.min_luma_range)
        code = GL_BLIND_DARK;
    else if (s.edge_fraction < c_.min_edge_fraction)
        code = GL_BLIND_BLOCKED;
    else if (frozen_run_ >= c_.frozen_frames)
        code = GL_BLIND_FROZEN;

    // camera moved: best integer shift of the gradient image against the
    // reference, by sum of absolute differences over a +/- search window
    if (code == GL_BLIND_NONE) {
        if (!have_ref_) {
            if (++good_ >= c_.reference_after) {
                ref_grad_ = grad;
                have_ref_ = true;
                baseline_ = 0;
            }
        } else {
            int R = std::max(2, int(c_.max_shift_fraction * ww * 2));
            uint64_t best = UINT64_MAX;
            int bx = 0, by = 0;
            int m = R + 1;
            for (int dy = -R; dy <= R; dy++)
                for (int dx = -R; dx <= R; dx++) {
                    uint64_t sad = 0;
                    for (int y = m; y < wh - m; y += 2)
                        for (int x = m; x < ww - m; x += 2)
                            sad += uint64_t(std::abs(int(grad[size_t(y * ww + x)]) -
                                                     int(ref_grad_[size_t((y + dy) * ww + x + dx)])));
                    if (sad < best || (sad == best && std::abs(dx) + std::abs(dy) < std::abs(bx) + std::abs(by))) {
                        best = sad;
                        bx = dx;
                        by = dy;
                    }
                }
            s.shift_px = std::max(std::abs(bx), std::abs(by));
            int cnt = ((wh - 2 * m + 1) / 2) * ((ww - 2 * m + 1) / 2);
            float resid = float(best) / float(std::max(1, cnt));
            s.residual = resid;
            // A move larger than the search window shows up as a match that is
            // poor everywhere, so the residual is judged against the scene's
            // own baseline (people walking only raise it locally).
            bool poor = baseline_ > 0 && resid > std::max(3.0f * baseline_, baseline_ + 8.0f);
            if (float(s.shift_px) > c_.max_shift_fraction * float(ww) || poor) {
                code = GL_BLIND_MOVED;
            } else {
                baseline_ = baseline_ > 0 ? 0.95f * baseline_ + 0.05f * resid : resid;
            }
        }
    }
    if (st)
        *st = s;
    return code;
}

// ---- YOLOX pre/post-processing --------------------------------------------

Letterbox letterbox_bgr_chw(const Frame &f, int size, std::vector<float> &out)
{
    float r = std::min(float(size) / float(f.w), float(size) / float(f.h));
    int nw = int(std::lround(f.w * r)), nh = int(std::lround(f.h * r));
    out.assign(size_t(3 * size * size), 114.0f);
    const size_t plane = size_t(size * size);
    for (int y = 0; y < nh; y++) {
        float sy = (y + 0.5f) / r - 0.5f;
        int y0 = std::clamp(int(std::floor(sy)), 0, f.h - 1), y1 = std::min(y0 + 1, f.h - 1);
        float fy = std::clamp(sy - float(y0), 0.0f, 1.0f);
        for (int x = 0; x < nw; x++) {
            float sx = (x + 0.5f) / r - 0.5f;
            int x0 = std::clamp(int(std::floor(sx)), 0, f.w - 1), x1 = std::min(x0 + 1, f.w - 1);
            float fx = std::clamp(sx - float(x0), 0.0f, 1.0f);
            const uint8_t *a = &f.rgb[size_t((y0 * f.w + x0) * 3)], *b = &f.rgb[size_t((y0 * f.w + x1) * 3)];
            const uint8_t *c = &f.rgb[size_t((y1 * f.w + x0) * 3)], *d = &f.rgb[size_t((y1 * f.w + x1) * 3)];
            for (int ch = 0; ch < 3; ch++) {
                float v = (a[ch] * (1 - fx) + b[ch] * fx) * (1 - fy) + (c[ch] * (1 - fx) + d[ch] * fx) * fy;
                // the official YOLOX export takes BGR 0..255, no normalisation
                out[size_t(2 - ch) * plane + size_t(y * size + x)] = v;
            }
        }
    }
    return {r, size};
}

float iou(const Box &a, const Box &b)
{
    float ix = std::max(0.0f, std::min(a.x2, b.x2) - std::max(a.x1, b.x1));
    float iy = std::max(0.0f, std::min(a.y2, b.y2) - std::max(a.y1, b.y1));
    float inter = ix * iy;
    float u = (a.x2 - a.x1) * (a.y2 - a.y1) + (b.x2 - b.x1) * (b.y2 - b.y1) - inter;
    return u > 0 ? inter / u : 0.0f;
}

std::vector<Box> decode_yolox(const float *raw, int anchors, int stride_elems, int size,
                              float ratio, float score_min, float nms_iou)
{
    std::vector<Box> cand;
    int idx = 0;
    for (int s : {8, 16, 32}) {
        int g = size / s;
        for (int gy = 0; gy < g; gy++)
            for (int gx = 0; gx < g; gx++, idx++) {
                if (idx >= anchors)
                    break;
                const float *p = raw + size_t(idx) * size_t(stride_elems);
                float score = p[4] * p[5]; // objectness x class 0 (person)
                if (score < score_min)
                    continue;
                float cx = (p[0] + gx) * s, cy = (p[1] + gy) * s;
                float w = std::exp(p[2]) * s, h = std::exp(p[3]) * s;
                cand.push_back({(cx - w / 2) / ratio, (cy - h / 2) / ratio, (cx + w / 2) / ratio,
                                (cy + h / 2) / ratio, score});
            }
    }
    std::sort(cand.begin(), cand.end(), [](const Box &a, const Box &b) { return a.score > b.score; });
    std::vector<Box> keep;
    for (const Box &c : cand) {
        bool ok = true;
        for (const Box &k : keep)
            if (iou(c, k) > nms_iou) {
                ok = false;
                break;
            }
        if (ok)
            keep.push_back(c);
    }
    return keep;
}

} // namespace gl
