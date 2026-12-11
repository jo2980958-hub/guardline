#!/bin/sh
# Host-only dependencies, fetched into .deps/ (git-ignored):
#  - ONNX Runtime 1.24.4 for Linux x64 (the QNX 8.0.5 apk carries the same version)
#  - YOLOX-tiny ONNX (Apache-2.0, Megvii) into models/
set -e
cd "$(dirname "$0")/.."
mkdir -p .deps models
ORT=onnxruntime-linux-x64-1.24.4
if [ ! -d ".deps/$ORT" ]; then
  curl -sSL -o ".deps/$ORT.tgz" "https://github.com/microsoft/onnxruntime/releases/download/v1.24.4/$ORT.tgz"
  tar -xzf ".deps/$ORT.tgz" -C .deps
  rm ".deps/$ORT.tgz"
fi
M=models/yolox_tiny.onnx
if [ ! -f "$M" ]; then
  curl -sSL -o "$M" https://github.com/Megvii-BaseDetection/YOLOX/releases/download/0.1.1rc0/yolox_tiny.onnx
fi
echo "427cc366d34e27ff7a03e2899b5e3671425c262ea2291f88bb942bc1cc70b0f7  $M" | sha256sum -c -
