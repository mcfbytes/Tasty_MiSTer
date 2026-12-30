// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/save_slot_blocks.h"

#include <cstring>
#include <variant>

#include "infra/byte_view.h"
#include "infra/prelude.h"
#include "svc/blank_save.h"

namespace mister::app {

SaveSlotBlocks::Facts SaveSlotBlocks::card_facts_(const svc::ISaveFilesOnIo::Save& f) noexcept {
    const bool exists = f.extent.has_value();
    const proto::SaveSlotRule r = proto::SaveSlotRule::at_mount(
        exists,
        f.extent.value_or(proto::FileSize{}),
        f.mount
    );
    return Facts{
        .writable = true,
        .growable = r.growable,
        .deferred_create = r.deferred_create,
        .channel_size = r.size
    };
}

proto::SaveSlotRule& SaveSlotBlocks::rule_of_(
    proto::SlotIndex slot,
    svc::SaveServeGen gen,
    const Facts& facts
) noexcept {
    SaveState& s = rules_[slot];
    const bool attached = s.gen != gen;
    const bool created = facts.deferred_create && !s.rule.deferred_create;
    if (attached || (s.run != facts.run && !created)) {
        s.gen = gen;
        s.rule = proto::SaveSlotRule{
            .size = facts.deferred_create ? proto::FileSize{} : facts.channel_size,
            .growable = facts.growable,
            .deferred_create = facts.deferred_create
        };
    }
    s.run = facts.run;
    return s.rule;
}

SaveSlotBlocks::Read SaveSlotBlocks::read(
    const svc::ISaveFilesOnIo& saves,
    proto::SlotIndex slot,
    const Facts& facts,
    proto::BlockSize bytes,
    proto::Lba lba,
    std::span<std::byte> out
) noexcept {
    const std::span<std::uint8_t> block = infra::byte_cast<std::uint8_t>(out);
    const svc::ISaveFilesOnIo::Save f = saves.save_on_io(slot);
    const proto::SaveSlotRule& rule = rule_of_(slot, f.gen, facts);
    if (f.file && !rule.deferred_create && !rule.size.empty()) {
        const auto n = f.file->read_at(bytes.position_of(lba), out);
        if (n && !n->empty()) {
            n->zero_past_in(block);
            return Read::File;
        }
    }
    if (!rule.deferred_create) {
        std::memset(block.data(), 0, block.size());
    } else {
        svc::fill_absent(f.blank, lba, block);
    }
    return Read::Blank;
}

SaveSlotBlocks::Write SaveSlotBlocks::write(
    const svc::ISaveFilesOnIo& saves,
    proto::SlotIndex slot,
    const Facts& facts,
    proto::BlockSize bytes,
    proto::Lba lba,
    std::span<const std::byte> data
) noexcept {
    const svc::ISaveFilesOnIo::Save f = saves.save_on_io(slot);
    proto::SaveSlotRule& rule = rule_of_(slot, f.gen, facts);
    const std::span<const std::uint8_t> src = infra::byte_cast<const std::uint8_t>(data);
    const proto::SaveSlotRule::Plan plan = rule.plan_write(
        lba,
        bytes,
        bytes.blocks_in(proto::FileSize::of(data))
    );
    if (!f.file)
        return Write::NoFile;
    if (!facts.writable)
        return Write::Discarded;

    switch (plan.act()) {
        case proto::SaveSlotRule::Act::Discard:
            return Write::Discarded;
        case proto::SaveSlotRule::Act::Create: {
            const auto* c = std::get_if<proto::SaveSlotRule::Create>(&plan.arm);
            svc::ISaveBackend* save = f.file->save_capability();
            if (c == nullptr || save == nullptr)
                return Write::Failed;
            if (auto e = save->create(infra::byte_cast<const std::byte>(src.first(c->len))); e) {
                rule.created(*e);
                return Write::Created;
            }
            return Write::Failed;
        }
        case proto::SaveSlotRule::Act::Write: {
            const auto* w = std::get_if<proto::SaveSlotRule::Write>(&plan.arm);
            if (w == nullptr)
                return Write::Failed;
            const auto out = infra::byte_cast<const std::byte>(src.first(w->len));
            if (auto n = f.file->write_at(w->offset, out); n && *n == infra::ByteCount{w->len}) {
                rule.wrote(w->offset, w->len);
                return Write::Wrote;
            }
            return Write::Failed;
        }
        case proto::SaveSlotRule::Act::kCount:
            break;
    }
    return Write::Failed;
}

SaveSlotBlocks::Read SaveSlotBlocks::read_block(
    const svc::ISaveFilesOnIo& saves,
    proto::SlotIndex slot,
    proto::BlockSize bytes,
    proto::Lba lba,
    std::span<std::byte> out
) noexcept {
    return read(saves, slot, card_facts_(saves.save_on_io(slot)), bytes, lba, out);
}

SaveSlotBlocks::Write SaveSlotBlocks::write_block(
    const svc::ISaveFilesOnIo& saves,
    proto::SlotIndex slot,
    proto::BlockSize bytes,
    proto::Lba lba,
    std::span<const std::byte> block
) noexcept {
    return write(saves, slot, card_facts_(saves.save_on_io(slot)), bytes, lba, block);
}

}
