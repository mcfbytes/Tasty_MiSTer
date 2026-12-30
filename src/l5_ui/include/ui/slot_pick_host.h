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
#include "cores/disc_restart.h"
#include "infra/niche.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "infra/tally.h"
#include "ui/ask_id.h"
#include "ui/browser_entry.h"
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

    struct Browse {
        bool offer_recent = false;

        infra::OptRef<const HeldMedia> held{};
    };

    struct RecentsRef {
        app::recents::RecentsStore::ListId id{};
        std::string core;
    };

    SlotPickHost(Env env, const svc::Vfs& files);
    ~SlotPickHost() override;
    SlotPickHost(const SlotPickHost&) = delete;
    SlotPickHost& operator=(const SlotPickHost&) = delete;

    void follow(Env env) { env_ = std::move(env); }

    Transition open(const OptionItem& it, const Browse& how, PageCall& at);
    Transition open_recents(
        const OptionItem& it,
        infra::OptRef<const HeldMedia> held,
        PageCall& at
    );

    Transition pick(const OptionItem& it, std::string_view path, PageCall& at);

    Transition eject(const OptionItem& it, PageCall& at);

    [[nodiscard]] std::optional<RecentsRef> recents_ref(const OptionItem& it) const;
    [[nodiscard]] bool has_recents(const OptionItem& it, const PageView& at) const;

    infra::Tally refusals() const noexcept { return refusals_; }

    [[nodiscard]] std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at);

    [[nodiscard]] AskId held_ask() const noexcept { return browsing_; }

    void hold_ask(AskId ask) noexcept { browsing_ = ask; }

    Transition on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) override;
    Transition on_cancel(PageCall& at) override;
    Transition on_eject(PageCall& at) override;
    Transition on_clear(PageCall& at) override;

private:
    BrowserSession::Request browser_request(
        const OptionItem& it,
        proto::FileRowId row,
        const Browse& how,
        PageCall& at
    );

    [[nodiscard]] std::string_view browse_home_(const OptionItem& it) const noexcept;

    [[nodiscard]] std::string start_for_(
        proto::FileRowId row,
        bool stored,
        infra::OptRef<const HeldMedia> held,
        const PageView& at
    ) const;

    void arm_(const OptionItem& it, proto::FileRowId row) noexcept;

    void unmount_(proto::FileRowId row, PageCall& at);

    [[nodiscard]] infra::Niche<app::ShownPickWord> shown_word_(std::string_view path) const;

    [[nodiscard]] std::string running_disc_(proto::FileRowId row, const PageView& at) const;

    [[nodiscard]] bool asks_restart_(std::string_view path, const PageView& at) const;

    [[nodiscard]] Transition ask_restart_(
        const BrowserEntry& e,
        std::string_view path,
        PageCall& at
    );
    [[nodiscard]] Transition restart_said_(std::optional<RowIndex> choice, PageCall& at);

    Transition take_pick_(
        const BrowserEntry& e,
        std::string_view path,
        cores::DiscRestart restart,
        PageCall& at
    );

    struct AskedPick {
        AskId ask{};
        BrowserEntry entry{};
        std::string path{};
    };

    Env env_;
    std::unique_ptr<app::RomsetAliasReader> romsets_;

    std::optional<proto::FileRowId> pending_row_{};
    AskId browsing_{};
    proto::ItemOrdinal pending_item_{};
    proto::BindGeneration pending_gen_{};
    bool pending_store_ = false;
    std::optional<app::MenuEntry> pending_entry_{};
    std::string pending_ext_{};
    std::optional<AskedPick> asked_pick_{};
    infra::Tally refusals_{};
};

}
