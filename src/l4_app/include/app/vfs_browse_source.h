// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/read_bounded.h"
#include "svc/vfs.h"
#include "app/browse_source.h"

namespace mister::app {

class VfsBrowseSource final : public IBrowseSource {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit VfsBrowseSource(const svc::Vfs& vfs) noexcept : vfs_(vfs) {}

    [[nodiscard]] Ex<std::vector<svc::DirEntry>> scan(
        std::string_view dir,
        const svc::ScanFilter& f
    ) const override {
        TASTY_SEAT_BODY(VfsBrowseSource);
        return vfs_.scan(dir, f);
    }

    [[nodiscard]] Ex<std::string> resolve(
        std::string_view rel,
        const svc::SearchPolicy& p
    ) const override {
        TASTY_SEAT_BODY(VfsBrowseSource);
        auto r = vfs_.resolve(rel, p);
        if (!r)
            return r;
        const std::string& root = vfs_.root_path();
        if (*r == root)
            return std::string{};
        if (r->size() > root.size() + 1
            && r->compare(0, root.size(), root) == 0
            && (*r)[root.size()] == '/') {
            return r->substr(root.size() + 1);
        }
        return r;
    }

    bool dir_exists(std::string_view path) const override {
        TASTY_SEAT_BODY(VfsBrowseSource);
        return vfs_.probe().content_dir_exists(path);
    }

    bool file_exists(std::string_view path) const override {
        TASTY_SEAT_BODY(VfsBrowseSource);
        return vfs_.probe().content_file_exists(path);
    }

    std::string_view root_path() const override {
        TASTY_SEAT_BODY(VfsBrowseSource);
        return vfs_.root_path();
    }

    [[nodiscard]] std::optional<std::string> read_text(
        std::string_view rel,
        proto::FileSize cap
    ) const override {
        TASTY_SEAT_BODY(VfsBrowseSource);
        const auto bytes = svc::read_bounded(vfs_, rel, cap);
        if (!bytes)
            return std::nullopt;
        std::string text;
        text.reserve(bytes->size());
        for (const std::byte b : *bytes)
            text.push_back(std::to_integer<char>(b));
        return text;
    }

private:
    const svc::Vfs& vfs_;
};

}
