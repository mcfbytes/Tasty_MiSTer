// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "app/core_scope.h"
#include "app/option_cell.h"
#include "app/recents/recents_store.h"
#include "app/ui_request.h"
#include "app/ui_request_ring.h"
#include "cores/option_row.h"
#include "infra/ascii.h"
#include "infra/indexed_span.h"
#include "infra/opt_ref.h"
#include "proto/reset_edge.h"
#include "proto/types.h"
#include "svc/nic_link.h"
#include "ui/arc_label.h"
#include "ui/browser_host.h"
#include "ui/browser_session.h"
#include "ui/osd_renderer.h"
#include "ui/page_ask.h"
#include "ui/slot_labels.h"
#include "ui/slot_starts.h"
#include "ui/types.h"

namespace mister::ui {

class ResolvedLabels final : public ISlotLabels {
public:
    ResolvedLabels(const cores::OptionRow::CycleArm& d, const std::string_view (&arc)[2]) noexcept
        : cycle_(&d),
          arc_(&arc) {}

    bool has_label(proto::FieldValue v) const noexcept override {
        return !resolve_arc(cycle_->value_name(v), *arc_).empty();
    }

private:
    const cores::OptionRow::CycleArm* cycle_;
    const std::string_view (*arc_)[2];
};

[[nodiscard]] constexpr std::string_view plain_label(std::string_view t) noexcept {
    return infra::trim_end_matches(infra::trim_start_matches(t, " "), [](char c) {
        return c == ' ' || c == glyph_char(Glyph::SubmenuArrow);
    });
}

[[nodiscard]] inline std::optional<proto::FieldValue> stepped_choice(
    const cores::OptionRow::CycleArm& cycle,
    const std::string_view (&arc)[2],
    proto::FieldValue stored,
    CycleDir dir
) noexcept {
    const proto::FieldCount choices = cycle.choice_count();
    if (choices == proto::FieldCount{})
        return std::nullopt;
    const ResolvedLabels labels{cycle, arc};

    const proto::FieldCount slots = proto::FieldCount::saturating(cycle.values.size());
    const proto::FieldValue cur = choice_slot(labels, stored, slots);
    const bool back = dir == CycleDir::Back;
    proto::FieldValue next = back ? cur.cycled_back(choices) : cur.cycled_forward(choices);
    if (!back)
        return choice_slot(labels, next, slots);
    for (proto::FieldValue i{}; choices.holds(i) && !labels.has_label(next);
         i = i.cycled_forward(choices)) {
        next = next.wrapped_back(choices);
    }
    return labels.has_label(next) ? next : cur;
}

[[nodiscard]] inline const app::OptionTable::Row& row_at(
    const app::OptionTable& table,
    proto::OptionRowIndex index
) noexcept {
    return infra::IndexedSpan<const app::OptionTable::Row, proto::OptionRowIndex>{
        table.rows
    }[index];
}

[[nodiscard]] inline proto::IoIndex file_row_slot(const app::OptionTable::Row& r) noexcept {
    const cores::OptionRow::FileArm* file = r.decl->file_arm();
    return file != nullptr ? file->slot : proto::IoIndex{};
}

struct FileRowMemory {
    std::string_view recents_core;
    infra::OptRef<SlotStarts> starts{};
    proto::BindGeneration conf_gen{};
};

[[nodiscard]] inline std::optional<proto::FileRowId> file_row_pick_key(
    const cores::OptionRow::FileArm& file
) noexcept {
    if (file.start == cores::OptionRow::BrowseStart::Home)
        return std::nullopt;
    return proto::FileRowId::mount(file.starts_with.value_or(file.slot));
}

inline void remember_file_pick(
    const FileRowMemory& memory,
    const cores::OptionRow::FileArm& file,
    std::string_view path
) {
    const std::optional<proto::FileRowId> key = file_row_pick_key(file);
    if (!key || !memory.starts)
        return;
    if (path.empty()) {
        memory.starts->forget(memory.conf_gen, *key);
    } else {
        memory.starts->set(memory.conf_gen, *key, path);
    }
}

[[nodiscard]] inline BrowserSession::Request file_row_browse(
    const app::OptionTable::Row& r,
    const std::string& core_dir,
    const FileRowMemory& memory,
    IBrowserHost& host
) {
    const cores::OptionRow::FileArm* file = r.decl->file_arm();
    BrowserSession::Request req;
    req.extensions = std::string(r.ext.view());
    req.scan.include_dirs = true;
    req.policy.eject_on_backspace = file != nullptr && file->browse_unmount;
    req.games_dir = core_dir;
    req.recents_core = std::string{memory.recents_core};
    if (file != nullptr && file->recents) {
        req.recents = app::recents::RecentsStore::ListId::of(*file->recents);
    }
    const std::optional<proto::FileRowId> key = file != nullptr ? file_row_pick_key(*file)
                                                                : std::nullopt;
    if (key && memory.starts)
        req.start_path = memory.starts->get(memory.conf_gen, *key);
    req.host = infra::opt_ref_of(&host);
    return req;
}

[[nodiscard]] inline bool ask_core_reset(
    infra::OptRef<app::UiRequestRing> ring,
    proto::ResetEdge edge,
    proto::BindGeneration conf_gen
) noexcept {
    return push_ask(
        ring,
        app::UiRequest::ResetCore{.edge = edge, .scope = app::CoreScope{conf_gen}}
    );
}

[[nodiscard]] inline bool ask_nic_relink(
    infra::OptRef<app::UiRequestRing> ring,
    proto::FieldValue choice,
    proto::BindGeneration conf_gen
) noexcept {
    return push_ask(
        ring,
        app::UiRequest::SetNicLink{
            .link = svc::nic_link_at(choice),
            .scope = app::CoreScope{conf_gen}
        }
    );
}

}
