// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "boards/agilex5/agilex5_load_token.h"
#include "hal/core_name.h"
#include "hal/lw_map_generation.h"
#include "hal/rbf_digest.h"
#include "hal/loader_decl.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/inplace_vector.h"
#include "infra/path_text.h"
#include "infra/prelude.h"

namespace mister::boards::agilex5 {

struct EnteredMarker {
    std::optional<LoadToken> token;
    hal::RbfDigest rbf;
    hal::LwMapGeneration map;

    static constexpr std::size_t kTextMax = 192;
    using Text = infra::FixedStr<kTextMax, infra::StrFit::Reject>;
    [[nodiscard]] Text text() const noexcept;

    [[nodiscard]] static std::optional<EnteredMarker> parse(std::string_view s) noexcept;
    friend bool operator==(const EnteredMarker&, const EnteredMarker&) = default;
};

enum class MarkerStep : std::uint8_t { Name, Write, SyncDir, ReadBack, Compare };
[[nodiscard]] std::string_view name(MarkerStep s) noexcept;

struct MarkerFault {
    MarkerStep step;
    Error error;
};

[[nodiscard]] std::expected<void, MarkerFault> write_marker(
    const hal::LoaderDecl& loader,
    const hal::CoreName& core,
    const EnteredMarker& m
) noexcept;

class MarkerScan;

[[nodiscard]] MarkerScan scan_markers(const hal::LoaderDecl& loader) noexcept;

class MarkerScan {
public:
    struct Found {
        infra::PathText path;
        std::optional<EnteredMarker> marker;
    };

    static constexpr std::size_t kMax = 8;
    bool scanned = false;

    [[nodiscard]] std::span<const Found> markers() const noexcept {
        return std::span<const Found>(found_.data(), found_.size());
    }

private:
    friend MarkerScan scan_markers(const hal::LoaderDecl& loader) noexcept;

    [[nodiscard]] Found* next_() noexcept { return found_.try_push_back(Found{}); }

    infra::InplaceVector<Found, kMax> found_{};
};

[[nodiscard]] Ex<void> remove_marker(const infra::PathText& path) noexcept;
[[nodiscard]] Ex<void> remove_marker(
    const hal::LoaderDecl& loader,
    const hal::CoreName& core
) noexcept;

}
