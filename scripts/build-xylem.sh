#!/usr/bin/env bash
set -euo pipefail

PLATFORM="${1:?usage: $0 <mlp1-xylem|rgdsplus-xylem>}"
case "$PLATFORM" in
  mlp1-xylem)
    BOARD_DEFINE="-DPLATFORM_MLP1"
    ;;
  rgdsplus-xylem)
    BOARD_DEFINE="-DPLATFORM_RGDSPLUS"
    ;;
  *)
    echo "unsupported Xylem platform: $PLATFORM" >&2
    exit 2
    ;;
esac

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DISCOBOY_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
IMAGE="${XYLEM_IMAGE:-ghcr.io/utility-muffin-research-kitchen/xylem-toolchain@sha256:060271ce8aa5d90043ed1b753da5c76e459d2fbd28628a4bfa96e0ae7eff40e7}"
CATA_DIR="${XYLEM_CATASTROPHE_DIR:-$DISCOBOY_DIR/build/deps/Catastrophe}"

if [ ! -f "$CATA_DIR/include/catastrophe.h" ]; then
  echo "Catastrophe not found at $CATA_DIR" >&2
  exit 1
fi

FFMPEG_IMAGE="$IMAGE" \
FFMPEG_OUT="$DISCOBOY_DIR/build/xylem/ffmpeg" \
FFMPEG_LABEL="Xylem" \
  "$SCRIPT_DIR/build-mlp1-ffmpeg.sh"

# Made here, not by the container, which on Linux would own it as root
mkdir -p "$DISCOBOY_DIR/build/$PLATFORM"
echo "=== Building Disco Boy for $PLATFORM ==="
docker run --rm \
  -v "$DISCOBOY_DIR":/workspace/DiscoBoy \
  -v "$CATA_DIR":/workspace/Catastrophe:ro \
  -w /workspace/DiscoBoy \
  "$IMAGE" \
  bash -c 'exec make -C ports/mlp1 "$@"' _ \
    CJSON=/workspace/Catastrophe/include/cjson \
    COMMON_OBJDIR=/workspace/DiscoBoy/build/xylem/obj-common \
    OBJDIR="/workspace/DiscoBoy/build/$PLATFORM/obj" \
    OUT="/workspace/DiscoBoy/build/$PLATFORM/bin/discoboy" \
    PLATFORM_DEFINE="$BOARD_DEFINE" \
    COMMON_BOARD_DEFINE= \
    EXTRA_CFLAGS=-DPLATFORM_XYLEM

echo "=== Build complete: build/$PLATFORM/bin/discoboy ==="
