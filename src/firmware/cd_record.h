// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "cd_sources.h"
#include "cores/drive_opcode.h"
#include "cores/drive_tally.h"
#include "infra/json_out.h"
#include "infra/prelude.h"
#include "infra/tally.h"
#include "record_ctx.h"

namespace mister::fw {

struct CdView {
    infra::Tally polls{};
    infra::Tally lent{};
    cores::DriveTally drive{};
};

constexpr void to_json(infra::JsonOut& o, const CdView& v) noexcept {

    struct Named {
        infra::JsonName key;
        cores::DriveOpcode opcode;
    };

    constexpr std::array<Named, 8> kNamed{
        {{"nop", {0}},
         {"stop", {1}},
         {"pause", {2}},
         {"unpause", {3}},
         {"play", {4}},
         {"led", {5}},
         {"subq", {6}},
         {"info", {7}}}
    };
    o.field("polls", v.polls);
    o.field("lent", v.lent);
    o.field("passes", v.drive.passes);
    o.field("status", v.drive.status);
    for (const Named& command : kNamed)
        o.field(command.key, v.drive.commands[command.opcode]);
    o.field("other", v.drive.commands_from(kNamed.back().opcode.next()));
    o.field("reply", v.drive.replies);
    o.field("defer", v.drive.deferred);
    o.field("lost", v.drive.refused);
    o.field("sect", v.drive.sectors);
    o.field("reset", v.drive.resets);
    o.field("media", v.drive.media);
    o.field("mfirst", v.drive.first_media);
}

struct CdRecord {
    static constexpr infra::JsonName kKey{"cd"};
    using View = CdView;
    CdSources sources{};

    [[nodiscard]] std::optional<View> sample(const RecordCtx&) const noexcept {
        if (!sources.polls || !sources.lent)
            return std::nullopt;
        return View{
            .polls = infra::Tally{sources.polls->get()},
            .lent = infra::Tally{sources.lent->get()},
            .drive = sample_published(sources.drive).value_or(cores::DriveTally{})
        };
    }
};

}
