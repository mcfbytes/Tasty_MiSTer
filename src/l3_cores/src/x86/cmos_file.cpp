// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/cmos_file.h"

#include <algorithm>
#include <cstdint>
#include <span>

#include "infra/byte_count.h"
#include "proto/types.h"
#include "svc/games_home.h"
#include "svc/read_bounded.h"
#include "svc/vfs.h"

namespace mister::cores::x86 {

namespace {

constexpr std::string_view kCmosFile = "/cmos.dat";

constexpr std::size_t kMostBytes = 64 * 1024;

}

std::string cmos_file_path(std::string_view home, const svc::Vfs& vfs) {
    std::string path = svc::games_dir(home, vfs);
    if (!path.empty())
        path += kCmosFile;
    return path;
}

Ex<std::vector<std::byte>> read_cmos_bytes(const svc::Vfs& vfs, std::string_view path) {
    Ex<std::vector<std::byte>> got = svc::read_bounded(vfs, path, std::uint64_t{kMostBytes + 1});
    if (got && got->size() > kMostBytes)
        return std::unexpected(
            proto::FileSize::of(infra::ByteCount{got->size()}).refusal(Errc::bad_format, ERR_SITE())
        );
    return got;
}

std::optional<X86CmosImage> read_cmos_file(const svc::Vfs& vfs, std::string_view path) {
    if (path.empty())
        return std::nullopt;
    const Ex<std::vector<std::byte>> got = read_cmos_bytes(vfs, path);
    if (!got || got->size() < kX86CmosBytes)
        return std::nullopt;
    X86CmosImage image{};
    std::ranges::copy(std::span{*got}.first(kX86CmosBytes), image.begin());
    return image;
}

}
