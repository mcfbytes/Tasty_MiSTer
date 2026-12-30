// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/recents/recents_store.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/path_text.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/deadline.h"
#include "infra/tally.h"
#include "ui/ask_id.h"
#include "ui/browser_entry.h"
#include "ui/list_view.h"
#include "svc/types.h"

namespace mister::app {
class IBrowseSource;
class IRomsetAliases;
}

namespace mister::ui {

using IBrowseSource = app::IBrowseSource;

struct ScanOptions {
    bool include_dirs = false;
    bool cores_only = false;

    std::optional<std::string_view> archive_browse;
    bool no_enter = false;
    bool no_zip = false;
};

struct BrowserPolicy {
    bool eject_on_backspace = false;
    bool clear_on_backspace = false;
    bool text_defaults = false;
    bool saves_home = false;

    bool missing_lists_empty = false;
};

class BrowserSession {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Request {
        std::string start_path;
        std::string extensions;
        ScanOptions scan{};
        BrowserPolicy policy{};

        std::string games_dir;
        std::string home_path;

        bool cd_descend = false;

        bool lone_start_opens_parent = false;

        std::optional<app::recents::RecentsStore::ListId> recents{};
        std::string recents_core;
        bool recents_first = false;

        bool recent_entry = false;
        AskId ask{};

        infra::OptRef<app::IRomsetAliases> aliases{};
    };

    static constexpr std::size_t kPathMax = infra::kPathMax;
    static constexpr std::size_t kPathBudget = kPathMax - 100;
    static constexpr std::size_t kFilterMax = 255;
    static constexpr std::size_t kRememberMax = 127;

    static constexpr std::chrono::seconds kFilterTimeout{2};

    [[nodiscard]] Ex<void> open(const IBrowseSource& src, Request req);

    [[nodiscard]] Ex<void> rescan(const IBrowseSource& src);
    [[nodiscard]] Ex<void> change_dir(std::string_view name, const IBrowseSource& src);

    void type_ahead(char c, os::RawMonotonicClock::time_point now, const IBrowseSource& src);

    void note_navigation() noexcept { filter_deadline_.reset(); }

    void clear_filter() noexcept { filter_.clear(); }

    std::string_view filter() const noexcept { return filter_; }

    void next_group();
    void prev_group();

    [[nodiscard]] char selected_group() const noexcept;

    void enter_recents(std::vector<BrowserEntry> rows);
    [[nodiscard]] Ex<void> exit_recents(const IBrowseSource& src);

    bool recents_active() const noexcept { return recents_mode_; }

    const std::vector<BrowserEntry>& entries() const noexcept { return entries_; }

    ListView<BrowserEntry>& view() noexcept { return view_; }

    const ListView<BrowserEntry>& view() const noexcept { return view_; }

    const std::string& path() const noexcept { return path_; }

    const std::string& home() const noexcept { return home_; }

    std::string_view extensions() const noexcept { return ext_; }

    const Request& request() const noexcept { return req_; }

    std::string selected_full_path() const;

    [[nodiscard]] std::optional<std::string> lone_file_in(
        std::string_view folder,
        const IBrowseSource& src
    ) const;

    infra::Tally scans() const noexcept { return scans_; }

    bool folder_missing() const noexcept { return folder_missing_; }

    infra::Tally refusals() const noexcept { return refusals_; }

private:
    [[nodiscard]] Ex<void> scan_list(std::string_view type_filter, const IBrowseSource& src);

    enum class NameField : std::uint8_t { Name, Altname };

    [[nodiscard]] std::optional<RowIndex> find_named(
        std::string_view name,
        NameField field,
        bool dirs_only
    ) const;
    void position_on(std::string_view raw_name);
    void select_dir_named(std::string_view name);
    void seek_letter(char c);
    void assign_display(BrowserEntry& e) const;

    [[nodiscard]] bool assign_romset_display(BrowserEntry& e) const;
    std::string resolve_content_home(const IBrowseSource& src) const;
    void step_out_of_lone_folder_(const IBrowseSource& src);

    Request req_{};
    std::string ext_;
    std::vector<BrowserEntry> entries_;
    std::string filter_;
    std::string path_;
    std::string home_;
    bool recents_mode_ = false;

    struct Under {
        std::vector<BrowserEntry> entries;
        std::string filter;
        std::optional<os::Deadline> filter_deadline;
        ListView<BrowserEntry> view;
    };

    std::optional<Under> under_{};

    std::optional<os::Deadline> filter_deadline_{};
    infra::Tally scans_{};
    bool folder_missing_ = false;
    infra::Tally refusals_{};
    ListView<BrowserEntry> view_{{}};
};

}
