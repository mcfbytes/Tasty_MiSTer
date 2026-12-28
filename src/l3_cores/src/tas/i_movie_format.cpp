// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/tas/i_movie_format.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "cores/tas/movie_archive.h"
#include "cores/tas/movie_refusal.h"
#include "infra/ascii.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "svc/file.h"
#include "svc/vfs.h"

namespace mister::cores::tas {

IMovieFormat::KeyValue IMovieFormat::split(std::string_view line) noexcept {
    line = trim(line);
    const std::size_t sp = line.find(' ');
    if (sp == std::string_view::npos)
        return {line, {}};
    return {line.substr(0, sp), trim(line.substr(sp + 1))};
}

std::string_view IMovieFormat::trim(std::string_view s) noexcept {
    return infra::trim_start_matches(infra::trim_end_matches(s, "\r \t"), " \t");
}

Ex<std::unique_ptr<svc::IFile>> IMovieFormat::open_plain_or_archive(
    infra::OptRef<const MovieArchiveFormat> container,
    const svc::Vfs& vfs,
    std::string_view path
) {
    if (container)
        return open_movie_archive(vfs, path, *container);
    return vfs.open(path, svc::OpenMode::Read);
}

Ex<IMovieFormat::DigestSource> IMovieFormat::head_digest_source(
    const svc::Vfs& vfs,
    std::string_view rom
) const {
    auto f = vfs.open(rom, svc::OpenMode::Read);
    if (!f)
        return std::unexpected(f.error());
    const auto size = (*f)->size();
    if (!size)
        return std::unexpected(size.error());
    if (*size > IMovieFormat::kRomMax)
        return std::unexpected(movie_refusal(MovieRefusal::TooLong, ERR_SITE()));
    std::array<std::uint8_t, kRomHead> head{};
    const auto got = (*f)->read_at(
        proto::kFileStart,
        std::as_writable_bytes(std::span<std::uint8_t>(head))
    );
    if (!got)
        return std::unexpected(got.error());
    const auto span = rom_digest_span(got->first_in(std::span<const std::uint8_t>(head)), *size);
    if (!span)
        return std::unexpected(movie_refusal(MovieRefusal::System, ERR_SITE()));
    return DigestSource{.file = std::string(rom), .span = *span, .prefix = {}};
}

}
