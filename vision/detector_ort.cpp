// YOLOX-tiny person detector on ONNX Runtime (CPU). The same API exists in the
// onnxruntime 1.24.4 apk for QNX 8.0.5.
// Copyright 2026 guardline authors. MIT licence.
#include "vision.h"

#include <chrono>
#include <stdexcept>

#include <onnxruntime_cxx_api.h>

namespace gl {

class YoloxDetector : public Detector {
public:
    YoloxDetector(const std::string &model, int threads, float score_min)
        : env_(ORT_LOGGING_LEVEL_WARNING, "zonewatch"), score_min_(score_min)
    {
        Ort::SessionOptions so;
        so.SetIntraOpNumThreads(threads);
        so.SetInterOpNumThreads(1);
        so.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        // ORT's worker threads busy-wait between runs by default. They inherit
        // zonewatch's real-time priority on QNX, so spinning would starve every
        // lower-priority thread on those CPUs. Block instead.
        so.AddConfigEntry("session.intra_op.allow_spinning", "0");
        so.AddConfigEntry("session.inter_op.allow_spinning", "0");
        session_ = std::make_unique<Ort::Session>(env_, model.c_str(), so);
        Ort::AllocatorWithDefaultOptions a;
        in_name_ = session_->GetInputNameAllocated(0, a).get();
        out_name_ = session_->GetOutputNameAllocated(0, a).get();
        auto shape = session_->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
        if (shape.size() != 4 || shape[2] != shape[3] || shape[2] <= 0)
            throw std::runtime_error("expected a square NCHW input");
        size_ = int(shape[2]);
    }

    std::vector<Box> people(const Frame &f) override
    {
        auto t0 = std::chrono::steady_clock::now();
        Letterbox lb = letterbox_bgr_chw(f, size_, blob_);
        int64_t dims[4] = {1, 3, size_, size_};
        auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        Ort::Value in = Ort::Value::CreateTensor<float>(mem, blob_.data(), blob_.size(), dims, 4);
        const char *ins[] = {in_name_.c_str()}, *outs[] = {out_name_.c_str()};
        auto out = session_->Run(Ort::RunOptions{nullptr}, ins, &in, 1, outs, 1);
        auto oshape = out[0].GetTensorTypeAndShapeInfo().GetShape(); // 1 x anchors x 85
        std::vector<Box> boxes = decode_yolox(out[0].GetTensorData<float>(), int(oshape[1]),
                                              int(oshape[2]), size_, lb.ratio, score_min_, 0.45f);
        for (Box &b : boxes) {
            b.x1 = std::max(0.0f, b.x1);
            b.y1 = std::max(0.0f, b.y1);
            b.x2 = std::min(float(f.w), b.x2);
            b.y2 = std::min(float(f.h), b.y2);
        }
        last_ms_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return boxes;
    }
    double last_ms() const override { return last_ms_; }

private:
    Ort::Env env_;
    std::unique_ptr<Ort::Session> session_;
    std::string in_name_, out_name_;
    int size_ = 416;
    float score_min_;
    std::vector<float> blob_;
    double last_ms_ = 0;
};

std::unique_ptr<Detector> open_yolox(const std::string &model, int threads, float score_min)
{
    return std::make_unique<YoloxDetector>(model, threads, score_min);
}

} // namespace gl
