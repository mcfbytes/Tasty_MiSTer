// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/snes/msu_companion.h"

#include <string>
#include <string_view>

#include "cores/snes/msu_data_loader.h"
#include "cores/snes/msu_wire.h"
#include "cores/snes/snes_msu_decl.h"
#include "infra/path_parts.h"
#include "infra/path_text.h"
#include "infra/prelude.h"

namespace mister::cores::snes {

Ex<CompanionPlan> MsuCompanion::plan(const CompanionAsk& ask) {
    TASTY_SEAT_BODY(MsuCompanion);

    std::string_view stem = ask.path;
    stem.remove_suffix(infra::extension(stem).size());
    if (stem.size() > infra::PathText::kCapacity)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    CompanionPlan p{};
    p.stem = stem;
    p.opcode = proto::UioOp::CdSet;
    infra::PathText data{};
    proto::FileSize size{};
    if (ask.mailbox_live && data.assign(stem) && data.append(".msu")) {
        if (auto f = vfs_.open(data.view(), svc::OpenMode::Read)) {
            p.present = true;
            if (const auto sz = (*f)->size())
                size = *sz;
        }
    }
    TransferRow row{
        .dest = RowDest::Window,
        .index = proto::WideIoIndex{msu::kDataIndex},
        .place = WindowSpot{.slot = CoreWindowSlot{0}},
        .bracket = RowBracket::AroundWithLength,
        .source = std::string{data.view()},
        .placed = true
    };
    const auto base = row_address(row, kSnesWindows, ask.fabric_base);
    if (!size.empty() && size <= msu::kDataBound && base) {
        row.set_file_extent(size, size);
        p.load = CompanionPlan::Load{
            .before = msu::set_data_base(ask.fabric_base),
            .row = std::move(row)
        };
    }
    p.after = msu::set_enable(p.present);
    p.poll = p.present ? proto::MailboxPoll::On : proto::MailboxPoll::Off;
    return p;
}

std::unique_ptr<ILoader> MsuCompanion::loader() {
    TASTY_SEAT_BODY(MsuCompanion);
    return std::make_unique<MsuDataLoader>();
}

}
