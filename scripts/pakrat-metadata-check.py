#!/usr/bin/env python3
import json
import pathlib
import re


ROOT = pathlib.Path(__file__).resolve().parents[1]
SHA_IMAGE = re.compile(r"^[a-z0-9./_-]+(?:\.[a-z0-9./_-]+)*@sha256:[a-f0-9]{64}$")
EXPECTED_PACKAGES = (
    ("mlp1", "DiscoBoy.pak.zip"),
    ("mlp1-xylem", "DiscoBoy.mlp1-xylem.pak.zip"),
    ("rgdsplus-xylem", "DiscoBoy.rgdsplus-xylem.pak.zip"),
)


def load(path: str) -> dict:
    return json.loads((ROOT / path).read_text(encoding="utf-8"))


def require(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit(f"pakrat-metadata-check: {message}")


manifest = load("pak/pak.json")
metadata = load("pakrat.json")
release_lock = load("release-lock.json")
makefile = (ROOT / "Makefile").read_text(encoding="utf-8")

require(metadata.get("schema") == 1, "pakrat schema must be 1")
require(metadata.get("id") == "org.umrk.discoboy", "unexpected app id")
require("compat" not in metadata, "compatibility packages are not supported")
leaf = metadata.get("leaf")
require(isinstance(leaf, dict), "leaf metadata is missing")
packages = leaf.get("packages")
require(isinstance(packages, list) and len(packages) == len(EXPECTED_PACKAGES),
        f"expected {len(EXPECTED_PACKAGES)} Leaf packages")

version = manifest.get("pak_version")
require(isinstance(version, str) and re.fullmatch(r"\d+\.\d+\.\d+", version) is not None,
        "invalid version")

for package, (platform, artifact_name) in zip(packages, EXPECTED_PACKAGES):
    require(package.get("platform") == platform, f"expected platform {platform}")
    require(package.get("version") == version, f"{platform}: metadata/manifest version mismatch")
    require(package.get("artifact_name") == artifact_name, f"{platform}: unexpected artifact name")
    require(package.get("install_name") == "DiscoBoy.pak", f"{platform}: unexpected install name")
    require(package.get("runtime_manifest_path") == "pak.json", f"{platform}: unexpected manifest path")
    require(package.get("package_dir") == f"build/{platform}/package/DiscoBoy.pak",
            f"{platform}: unexpected package dir")
    require(package.get("build_command") == [
        "make", "package-platform", f"PLATFORM={platform}"
    ], f"{platform}: unexpected build command")

for key in ("catastrophe_commit", "jawaka_commit", "xylem_catastrophe_commit"):
    require(re.fullmatch(r"[0-9a-f]{40}", release_lock.get(key, "")) is not None,
            f"{key} must be a full SHA")
for key in ("mlp1_toolchain_image", "xylem_toolchain_image"):
    image = release_lock.get(key, "")
    require(isinstance(image, str) and SHA_IMAGE.fullmatch(image) is not None,
            f"{key} must be digest-pinned")

for var, lock_key in (
    ("XYLEM_IMAGE", "xylem_toolchain_image"),
    ("XYLEM_CATASTROPHE_REF", "xylem_catastrophe_commit"),
):
    match = re.search(rf"^{var} [?:]= (\S+)$", makefile, re.MULTILINE)
    require(match is not None and match.group(1) == release_lock[lock_key],
            f"Makefile {var} must match release-lock.json {lock_key}")

print("pakrat-metadata-check: PASS")
