// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/recents/played_history.h"
#include "app/xml_kind.h"
#include "app/recents/recents_store.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "svc/types.h"

namespace mister::os {
class IClock;
}

namespace mister::svc {
class Vfs;
}

namespace mister::app::recents {

class RecentGames {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Played {
        std::string_view core_name{};
        std::string_view core_image{};
        std::string_view path{};
        std::string_view title{};
        std::optional<proto::FileRowId> row{};

        [[nodiscard]] bool names_a_game() const noexcept {
            return row.has_value() && !path.empty();
        }
    };

    class RunningImage {
    public:
        RunningImage(std::string_view core_image, const svc::Vfs& files);

        [[nodiscard]] std::string_view view() const noexcept { return text_; }

    private:
        std::string text_;
    };

    struct Record {
        std::string core;
        std::string core_image;
        std::string path;
        std::string title;
        proto::FileRowId row;
        bool session = false;
        bool any_build = false;

        XmlKind load = XmlKind::Rbf;

        [[nodiscard]] bool played_in(const RunningImage& running) const;

        [[nodiscard]] std::string rbf_text() const;
    };

    static constexpr std::size_t kFiles = 32;
    static constexpr std::size_t kRecords = 64;

    void refresh(
        const svc::Vfs& files,
        RecentsStore& recents,
        const Played& session,
        infra::OptRef<const os::IClock> clock = {},
        std::span<const PlayedHistory::Record> played = {}
    );

    void update(
        const svc::Vfs& files,
        RecentsStore& recents,
        const Played& session,
        infra::OptRef<const os::IClock> clock = {},
        std::span<const PlayedHistory::Record> played = {}
    );

    void relist(
        const svc::Vfs& files,
        const Played& session,
        infra::OptRef<const os::IClock> clock = {},
        std::span<const PlayedHistory::Record> played = {}
    );

    [[nodiscard]] bool built() const noexcept { return built_; }

    [[nodiscard]] bool empty() const noexcept { return records_.empty(); }

    [[nodiscard]] std::span<const Record> records() const noexcept { return records_; }

    [[nodiscard]] infra::Tally hidden() const noexcept { return hidden_; }

    [[nodiscard]] infra::Tally files_read() const noexcept { return files_read_; }

    [[nodiscard]] infra::Tally rereads() const noexcept { return rereads_; }

    [[nodiscard]] static std::string core_image_of(
        const svc::Vfs& files,
        std::string_view core_name
    );

    [[nodiscard]] std::int64_t build_ns() const noexcept { return build_ns_; }

    [[nodiscard]] std::int64_t update_ns_max() const noexcept { return update_ns_max_; }

private:
    struct Source {
        std::string core;
        proto::FileRowId row;
        std::chrono::sys_seconds mtime{};
        std::vector<RecentsStore::Entry> entries;
    };

    struct CoreName {
        std::string stem;
        std::string image;

        [[nodiscard]] bool loses_to(const CoreName& other) const noexcept;
    };

    [[nodiscard]] static std::vector<CoreName> scan_cores_(const svc::Vfs& files);
    void read_sources_(const svc::Vfs& files, RecentsStore& recents);

    void reread_source_(const svc::Vfs& files, RecentsStore& recents, const Played& session);
    void assemble_(
        const svc::Vfs& files,
        const Played& session,
        std::span<const PlayedHistory::Record> played
    );
    void sort_sources_();
    [[nodiscard]] const CoreName* core_named_(std::string_view stem) const noexcept;

    std::vector<CoreName> cores_;
    std::vector<Source> sources_;
    std::vector<Record> records_;
    infra::Tally hidden_{};
    infra::Tally files_read_{};
    infra::Tally rereads_{};
    std::int64_t build_ns_ = 0;
    std::int64_t update_ns_max_ = 0;
    bool built_ = false;
};

inline constexpr std::string_view kManifestCore = "Arcade";

[[nodiscard]] std::string recent_core_name(std::string_view path_or_name);

}
