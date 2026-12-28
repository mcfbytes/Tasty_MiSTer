// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/held_media.h"

#include <optional>
#include <string_view>

#include "app/card_file.h"
#include "app/slot_occupancy.h"
#include "cores/config_stem.h"
#include "cores/host_policy.h"
#include "infra/path_parts.h"
#include "svc/card_dirs.h"
#include "ui/core_port.h"
#include "ui/page_context.h"
#include "ui/slot_starts.h"

namespace mister::ui {

void HeldMedia::follow(
    infra::OptRef<const cores::HostPolicy> host,
    proto::BindGeneration gen,
    const app::RememberedStem& stem
) noexcept {
    TASTY_SEAT_BODY(HeldMedia);
    host_ = host;
    gen_ = gen;
    stem_ = stem;
}

void HeldMedia::enter(PageContext& ctx) {
    TASTY_SEAT_BODY(HeldMedia);
    core_ = infra::OptRef<const CorePort>{ctx.core};
    starts_ = ctx.slot_starts ? infra::OptRef<const SlotStarts>{*ctx.slot_starts}
                              : infra::OptRef<const SlotStarts>{};
    saved_.clear();
    if (!host_ || !host_->saved_media)
        return;
    const std::optional<cores::ISavedMedia::File> file = host_->saved_media->file(
        cores::ConfigStem{stem_.view()}
    );
    if (!file || file->name.empty())
        return;
    const std::string rel = svc::card_rel({svc::kConfigDir, file->name.view()});
    file->bytes.resize_in(saved_);

    if (app::read_card_file(ctx.files, rel, saved_).empty())
        saved_.clear();
}

std::string HeldMedia::path(proto::IoIndex drive) const {
    TASTY_SEAT_BODY(HeldMedia);
    const bool configured = host_ && host_->saved_media;
    if (configured && !host_->saved_media->file(cores::ConfigStem{stem_.view()}))
        return core_ ? host_->saved_media->media_path(core_->config_value(), drive) : std::string{};
    if (starts_) {
        const auto last = starts_->touched(gen_, proto::FileRowId::mount(drive));
        if (last)
            return std::string{*last};
    }
    if (!configured || saved_.empty())
        return {};
    return host_->saved_media->media_path(saved_, drive);
}

std::string HeldMedia::name(proto::IoIndex drive) const {
    TASTY_SEAT_BODY(HeldMedia);
    if (core_) {
        const auto held = core_->holding(proto::FileRowId::mount(drive), gen_);
        if (held && held->source != app::SlotSource::Empty)
            return std::string{held->name.view()};
    }
    const std::string held = path(drive);
    return std::string{infra::basename(held)};
}

}
