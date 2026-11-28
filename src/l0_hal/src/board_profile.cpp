// SPDX-License-Identifier: GPL-3.0-or-later
#include "hal/board_profile.h"

#include <array>
#include <optional>
#include <span>

#include "hal/boards_table.h"
#include "infra/prelude.h"
#include "os/small_file.h"

namespace mister::hal {

[[nodiscard]] Ex<CompatibleBlob> read_compatible(const char* path) {

    std::array<char, CompatibleBlob::kCap + 1> buf{};
    const auto read = os::read_small_file(path, std::span<char>(buf));
    if (!read) {
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), read.error().detail});
    }
    if (read->empty()) {
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
    }
    if (read->size() == buf.size() || read->back() != '\0') {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }

    CompatibleBlob blob;
    if (const auto r = blob.assign(*read); !r) {
        return std::unexpected(r.error());
    }
    return blob;
}

[[nodiscard]] Ex<const BoardProfile*> select_board(const CompatibleBlob& blob) {
    for (const BoardProfile* p : kBoardTable) {
        for (const std::string_view s : p->compatible) {
            if (blob.contains(s))
                return p;
        }
    }
    return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
}

[[nodiscard]] Ex<DtModelText> read_dt_model(const char* path) {
    DtModelText::Buffer buf{};
    const auto read = os::read_small_file(path, std::span<char>(buf));
    if (!read) {
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), read.error().detail});
    }
    if (read->empty())
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
    const std::optional<DtModelText> text = DtModelText::of(*read);
    if (!text)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    return *text;
}

[[nodiscard]] Ex<void> assert_dt_identity(const BoardProfile& profile, std::string_view dt_model) {
    if (profile.dt_identity == DtIdentity::CompatibleOnly || dt_model == profile.model)
        return {};
    return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
}

}
