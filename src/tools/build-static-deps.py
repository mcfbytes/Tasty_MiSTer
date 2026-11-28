#!/usr/bin/env python3
"""Build static zlib-ng (compat), minizip, lzo, and libchdr for the static glibc toolchain.
The target follows TASTY_TOOLCHAIN_ROOT: the Bootlin armv7-eabihf or aarch64 glibc toolchain.
Slint is build-slint-sdk.sh's; the HD OSD's Noto Sans faces are vendored in the tree."""
from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import urllib.request
from pathlib import Path

# Hashes from Buildroot package/*.hash (zlib-ng, minizip-zlib/libzlib, lzo, libchdr).
ZLIB_NG_VER = "2.3.3"
ZLIB_NG_URL = f"https://github.com/zlib-ng/zlib-ng/archive/{ZLIB_NG_VER}/zlib-ng-{ZLIB_NG_VER}.tar.gz"
ZLIB_NG_SHA = "f9c65aa9c852eb8255b636fd9f07ce1c406f061ec19a2e7d508b318ca0c907d1"

ZLIB_VER = "1.4"
ZLIB_URL = f"https://github.com/madler/zlib/releases/download/v{ZLIB_VER}/zlib-{ZLIB_VER}.tar.xz"
ZLIB_SHA = "4f11c512053d7bab8d9e9b89bde3575add3e4c50a383b42ef6cb837035fc5a7c"

LZO_URL = "https://www.oberhumer.com/opensource/lzo/download/lzo-2.10.tar.gz"
LZO_SHA = "c0f892943208266f9b6543b3ae308fab6284c5c90e627931446fb49b4221a072"

LIBCHDR_REV = "47d794151b2b64f6aba60304e6480f4f5a2bc24b"
LIBCHDR_URL = f"https://github.com/rtissera/libchdr/archive/{LIBCHDR_REV}.tar.gz"
LIBCHDR_SHA = "ee1131e748a2c7d7559b7054540ebe49637433901f92071560df52e369f7c7af"

# Buildroot_MiSTer's target flags (gcc --with-cpu/fpu/float/mode, TARGET_CFLAGS), plus the 64-bit
# off_t/time_t tasty itself compiles with: zlib's gz* API passes off_t across the boundary.
# aarch64 names no cpu: generic armv8-a runs on Cortex-A55 and A76 alike.
TARGETS = {
    "arm-buildroot-linux-gnueabihf": ("arm", ["-mcpu=cortex-a9", "-mfpu=neon-vfpv3", "-mfloat-abi=hard", "-marm"]),
    "aarch64-buildroot-linux-gnu": ("aarch64", []),
}
BR_FLAGS = ["-O2", "-g0", "-D_FORTIFY_SOURCE=1", "-D_LARGEFILE_SOURCE", "-D_LARGEFILE64_SOURCE",
            "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64"]


def sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def run(cmd: list[str], cwd: Path, env: dict[str, str]) -> None:
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, cwd=cwd, env=env, check=True)


def fetch(url: str, dest: Path, expect: str) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.is_file() and sha256_file(dest) == expect:
        return
    print("fetch", url, flush=True)
    urllib.request.urlretrieve(url, dest)
    got = sha256_file(dest)
    if got != expect:
        dest.unlink(missing_ok=True)
        raise SystemExit(f"sha256 mismatch for {dest.name}: {got} != {expect}")


def extract(archive: Path, dest_dir: Path, member_root: str) -> Path:
    out = dest_dir / member_root
    if out.is_dir():
        return out
    with tarfile.open(archive) as t:
        t.extractall(dest_dir)
    if not out.is_dir():
        raise SystemExit(f"extract missing {out}")
    return out


def cmake_build(src: Path, build: Path, env: dict[str, str], args: list[str]) -> None:
    build.mkdir(parents=True, exist_ok=True)
    run(["cmake", "-S", str(src), "-B", str(build), *args], src, env)
    run(["cmake", "--build", str(build)], src, env)


def merge_archives(ar: Path, out: Path, archives: list[Path]) -> None:
    lines = [f"CREATE {out}"]
    for a in archives:
        lines.append(f"ADDLIB {a}")
    lines.extend(["SAVE", "END"])
    print("+ ar -M merge", out.name, flush=True)
    subprocess.run([str(ar), "-M"], input="\n".join(lines) + "\n", text=True, check=True)


def main() -> int:
    root = Path(os.environ["TASTY_TOOLCHAIN_ROOT"])
    found = [t for t in TARGETS if (root / f"bin/{t}-gcc").is_file()]
    if len(found) != 1:
        raise SystemExit(f"{root}: expected one Bootlin toolchain of {sorted(TARGETS)}, found {found}")
    triple = found[0]
    processor, cpu_flags = TARGETS[triple]
    cc = root / f"bin/{triple}-gcc"
    ar = root / f"bin/{triple}-ar"
    prefix = Path(os.environ.get("TASTY_STATIC_DEPS", str(root / "opt")))
    prefix.mkdir(parents=True, exist_ok=True)
    work = Path(os.environ.get("TASTY_STATIC_DEPS_SRC", str(prefix.parent / "tasty-static-deps-src")))
    work.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env["CC"] = str(cc)
    env["AR"] = str(ar)
    cflags = " ".join([*BR_FLAGS, "-fPIC", *cpu_flags])
    env["CFLAGS"] = cflags
    env["PATH"] = str(root / "bin") + ":" + env.get("PATH", "")
    cmake_cc = [
        f"-DCMAKE_C_COMPILER={cc}",
        f"-DCMAKE_AR={ar}",
        "-DCMAKE_SYSTEM_NAME=Linux",
        f"-DCMAKE_SYSTEM_PROCESSOR={processor}",
        "-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY",
        f"-DCMAKE_C_FLAGS={cflags}",
        "-DCMAKE_C_FLAGS_RELEASE=-DNDEBUG",  # as Buildroot: the -O level is BR_FLAGS', not -O3
        f"-DCMAKE_INSTALL_PREFIX={prefix}",
        "-DCMAKE_BUILD_TYPE=Release",
        "-DBUILD_SHARED_LIBS=OFF",
    ]

    zng_tar = work / f"zlib-ng-{ZLIB_NG_VER}.tar.gz"
    fetch(ZLIB_NG_URL, zng_tar, ZLIB_NG_SHA)
    zng = extract(zng_tar, work, f"zlib-ng-{ZLIB_NG_VER}")
    cmake_build(
        zng,
        work / "build-zlib-ng",
        env,
        cmake_cc
        + [
            "-DZLIB_COMPAT=ON",
            "-DWITH_GZFILEOP=ON",
            "-DWITH_OPTIM=ON",
            "-DZLIB_ENABLE_TESTS=OFF",
            "-DWITH_ACLE=ON",
            "-DWITH_NEON=ON",
            "-DWITH_NATIVE_INSTRUCTIONS=OFF",
        ],
    )
    run(["cmake", "--install", str(work / "build-zlib-ng")], zng, env)

    ztar = work / f"zlib-{ZLIB_VER}.tar.xz"
    fetch(ZLIB_URL, ztar, ZLIB_SHA)
    zdir = extract(ztar, work, f"zlib-{ZLIB_VER}")
    mz = zdir / "contrib/minizip"
    objs: list[str] = []
    for src in ["ioapi.c", "unzip.c", "zip.c"]:
        obj = mz / (src[:-2] + ".o")
        run(
            [
                str(cc),
                "-c",
                *BR_FLAGS,
                "-fPIC",
                *cpu_flags,
                "-I" + str(prefix / "include"),
                src,
                "-o",
                str(obj),
            ],
            mz,
            env,
        )
        objs.append(str(obj))
    (prefix / "lib").mkdir(parents=True, exist_ok=True)
    run([str(ar), "rc", str(prefix / "lib/libminizip.a"), *objs], mz, env)
    (prefix / "include/minizip").mkdir(parents=True, exist_ok=True)
    for h in ["ioapi.h", "unzip.h", "zip.h", "crypt.h", "ints.h", "skipset.h"]:
        srcp = mz / h
        if srcp.is_file():
            shutil.copy2(srcp, prefix / "include/minizip" / h)

    ltar = work / "lzo-2.10.tar.gz"
    fetch(LZO_URL, ltar, LZO_SHA)
    ldir = extract(ltar, work, "lzo-2.10")
    run(
        [
            "./configure",
            f"--host={triple}",
            "--enable-static",
            "--disable-shared",
            f"--prefix={prefix}",
        ],
        ldir,
        env,
    )
    run(["make", "-s"], ldir, env)
    run(["make", "-s", "install"], ldir, env)

    ctar = work / f"libchdr-{LIBCHDR_REV}.tar.gz"
    fetch(LIBCHDR_URL, ctar, LIBCHDR_SHA)
    cdir = extract(ctar, work, f"libchdr-{LIBCHDR_REV}")
    cbuild = work / "build-libchdr"
    cmake_build(
        cdir,
        cbuild,
        env,
        cmake_cc
        + [
            f"-DCMAKE_PREFIX_PATH={prefix}",
            f"-DZLIB_ROOT={prefix}",
            "-DWITH_SYSTEM_ZLIB=ON",
            "-DWITH_SYSTEM_ZSTD=OFF",
            "-DINSTALL_STATIC_LIBS=ON",
            "-DCHDR_WANT_TESTS=OFF",
        ],
    )
    stage = work / "chdr-stage"
    if stage.exists():
        shutil.rmtree(stage)
    run(["cmake", "--install", str(cbuild), "--prefix", str(stage)], cdir, env)
    libs = sorted(p for p in (stage / "lib").glob("*.a") if p.is_file())
    if not libs:
        libs = sorted(p for p in (stage / "lib64").glob("*.a") if p.is_file())
    if not libs:
        raise SystemExit("libchdr install produced no static archives")
    merge_archives(ar, prefix / "lib/libchdr.a", libs)
    ranlib = root / f"bin/{triple}-ranlib"
    run([str(ranlib), str(prefix / "lib/libchdr.a")], prefix, env)
    hdr_src = cdir / "include" / "libchdr"
    hdr_dst = prefix / "include" / "libchdr"
    hdr_dst.mkdir(parents=True, exist_ok=True)
    for h in hdr_src.glob("*.h"):
        shutil.copy2(h, hdr_dst / h.name)

    print("static deps in", prefix)
    for name in ["lib/libz.a", "lib/libminizip.a", "lib/liblzo2.a", "lib/libchdr.a"]:
        p = prefix / name
        print(" ", p, "ok" if p.is_file() else "MISSING")
        if not p.is_file():
            return 1
    if not (prefix / "include/libchdr/chd.h").is_file():
        print("missing include/libchdr/chd.h", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
