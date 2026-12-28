// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "app/recents/recents_store.h"
#include "app/remembered_path.h"
#include "app/types.h"
#include "app/ui_request.h"
#include "infra/niche.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "infra/tally.h"
#include "ui/browser_host.h"
#include "ui/browser_session.h"
#include "ui/page.h"
#include "ui/slot_starts.h"

namespace mister::app {
class InfoSink;
class NameConfig;
class RomsetAliasReader;
class UiRequestRing;
}

namespace mister::cores {
struct FileSlot;
struct HostPolicy;
}

namespace mister::svc {
class Vfs;
}

namespace mister::ui {

struct BrowserLaunch;
struct BuildEnv;
class HeldMedia;
class OptionItem;

class SlotPickHost final : private IBrowserHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Env {
        TASTY_SEAT_RESIDENT(Ui);

        explicit Env(const BuildEnv& env);

        [[nodiscard]] bool ejects(proto::FileRowId row) const noexcept;

        std::string core_dir;
        std::string cue_dir;
        app::RememberedStem file_stem;

        std::span<const cores::FileSlot> slots;
        bool image_no_zip;

        infra::OptRef<const cores::HostPolicy> host;
        proto::BindGeneration conf_gen;

        bool image_pick_stays = false;
    };

    struct Borrows {
        infra::OptRef<app::UiRequestRing> asks;
        infra::OptRef<BrowserLaunch> browser;
        infra::OptRef<app::recents::RecentsStore> recents;
        infra::OptRef<app::NameConfig> names;
        infra::OptRef<app::InfoSink> info;

        infra::OptRef<const svc::Vfs> files;

        infra::OptRef<SlotStarts> starts{};

        infra::OptRef<const HeldMedia> held{};
    };

    struct RecentsRef {
        app::recents::RecentsStore::ListId id{};
        std::string core;
    };

    SlotPickHost(const Env& env, Borrows b);
    ~SlotPickHost() override;
    SlotPickHost(const SlotPickHost&) = delete;
    SlotPickHost& operator=(const SlotPickHost&) = delete;

    Transition open(const OptionItem& it, bool offer_recent = false);
    Transition open_recents(const OptionItem& it);

    Transition pick(const OptionItem& it, std::string_view path);

    Transition eject(const OptionItem& it);

    [[nodiscard]] std::optional<RecentsRef> recents_ref(const OptionItem& it) const;
    [[nodiscard]] bool has_recents(const OptionItem& it) const;

    infra::Tally refusals() const noexcept { return refusals_; }

    Transition on_picked(const BrowserEntry& e, std::string_view path) override;
    Transition on_cancel() override;
    Transition on_eject() override;
    Transition on_clear() override;

private:
    BrowserSession::Request browser_request(
        const OptionItem& it,
        proto::FileRowId row,
        bool offer_recent
    );

    [[nodiscard]] std::string_view browse_home_(const OptionItem& it) const noexcept;

    [[nodiscard]] std::string start_for_(proto::FileRowId row, bool stored) const;

    void arm_(const OptionItem& it, proto::FileRowId row) noexcept;

    void unmount_(proto::FileRowId row);

    [[nodiscard]] infra::Niche<app::ShownPickWord> shown_word_(std::string_view path) const;

    const Env& env_;
    const Borrows b_;
    std::unique_ptr<app::RomsetAliasReader> romsets_;

    std::optional<proto::FileRowId> pending_row_{};
    proto::ItemOrdinal pending_item_{};
    proto::BindGeneration pending_gen_{};
    bool pending_store_ = false;
    std::optional<app::MenuEntry> pending_entry_{};
    std::string pending_ext_{};
    infra::Tally refusals_{};
};

}
