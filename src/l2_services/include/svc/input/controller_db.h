// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/device_index_maps.h"
#include "svc/input/packed_keys.h"
#include "svc/types.h"

namespace mister::svc {
class Vfs;
}

namespace mister::svc::input {

class InputDevice;

inline constexpr std::size_t kGuidChars = 32;
using ControllerGuid = FixedStr<kGuidChars + 1, StrFit::Reject>;

struct DbMap {
    SysWords map{};
    MapOrigin origin = MapOrigin::Database;
};

struct CoreNames {
    std::string_view core{};
    std::string_view conf{};
};

class ControllerDb {
    TASTY_SEAT_RESIDENT(Diag);

public:
    ControllerDb() noexcept = default;

    explicit ControllerDb(const Vfs& vfs) noexcept : vfs_(vfs) {}

    [[nodiscard]] static ControllerGuid guid_of(const InputDevice& d) noexcept;

    [[nodiscard]] std::optional<DbMap> lookup(const InputDevice& d, CoreNames names = {});

    [[nodiscard]] static std::optional<SysWords> decode(
        std::string_view line,
        const DeviceIndexMaps& numbering,
        CoreNames names = {}
    );

    static constexpr std::size_t kCached = 6;

private:
    struct RungLine {
        MapOrigin origin = MapOrigin::Database;
        std::string line{};
    };

    struct Cached {
        ControllerGuid guid{};
        std::vector<RungLine> lines{};
    };

    struct Match {
        SysWords map;
        const RungLine& from;
    };

    [[nodiscard]] static std::optional<Match> first_binding_(
        const Cached& c,
        const DeviceIndexMaps& numbering,
        CoreNames names
    );

    [[nodiscard]] std::optional<Match> match_(const InputDevice& d, CoreNames names);

    void keep_for_(CoreNames names) noexcept;

    infra::OptRef<const Vfs> vfs_{};
    std::array<std::optional<Cached>, kCached> cache_{};
    static constexpr std::size_t kNameCap = 64;
    FixedStr<kNameCap, StrFit::Clip> cached_core_{};
    FixedStr<kNameCap, StrFit::Clip> cached_conf_{};
};

}
