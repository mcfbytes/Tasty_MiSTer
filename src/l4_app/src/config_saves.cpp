// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/config_saves.h"

#include <algorithm>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/config_rel.h"
#include "app/owner_push.h"
#include "app/settings_acts.h"
#include "app/stream_io.h"
#include "cores/config_codec.h"
#include "cores/config_slot_count.h"
#include "cores/config_stem.h"
#include "cores/core_manifest.h"
#include "cores/mra/manifest_dips.h"
#include "cores/registry.h"
#include "cores/mra_types.h"
#include "infra/byte_view.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "proto/bit_field.h"
#include "proto/status_word.h"
#include "svc/card_dirs.h"
#include "svc/file.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

constexpr auto kStatusWordFields = [] {
    std::array<proto::BitField, proto::StatusBit::kCount / proto::BitField::kWordBits> out{};
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = proto::BitField{
            *proto::StatusBit::of(i * proto::BitField::kWordBits),
            proto::BitField::kWordBits
        };
    return out;
}();
static_assert(kStatusWordFields.size() * proto::BitField::kWordBits == proto::StatusBit::kCount);

}

ConfigSaves::ConfigSaves(const Wiring& w) noexcept
    : rx_(w.rx),
      vfs_(w.vfs),
      card_(w.vfs),
      status_cell_(w.status_cell),
      sleeper_(w.sleeper),
      config_slot_cell_(w.config_slot) {}

infra::OptRef<const cores::IConfigCodec> ConfigSaves::codec_(const NegotiatedCore& core) noexcept {
    const auto row = cores::find_core(core.core_name().view());
    if (!row)
        return {};
    return row->profile.config_codec;
}

std::string ConfigSaves::slot_rel(cores::ConfigSlot slot, const NegotiatedCore& core) const {
    const auto codec = codec_(core);
    std::string rel;
    if (!codec)
        return rel;
    const auto name = codec->file_name(cores::ConfigStem{core.saved_cfg_stem().view()}, slot);
    if (name.view().empty())
        return {};
    rel = svc::card_rel({svc::kConfigDir, name.view()});
    return rel;
}

std::vector<std::uint8_t> ConfigSaves::read_slot_(std::string_view rel) const {

    if (rel.empty())
        return {};
    auto bytes = read_file(vfs_, rel);
    if (!bytes)
        return {};
    return std::move(*bytes);
}

Ex<proto::FileId> ConfigSaves::intern_value_(std::span<const std::byte> value, OwnerIo& io) {
    if (value.empty())
        return proto::FileId{};
    std::vector<std::uint8_t> buf(value.size());
    std::memcpy(buf.data(), value.data(), value.size());
    return io.inbox.intern_file(FileIntern{.bytes = std::move(buf)});
}

void ConfigSaves::on(
    const UiRequest::SaveDips&,
    const UiRequest::Head& head,
    const NegotiatedCore&,
    OwnerIo& io
) noexcept {
    TASTY_SEAT_BODY(ConfigSaves);
    const CorrelationTag tag = head.tag;
    if (!order_save_ask(proto::SaveKind::Dips, tag, io)) {
        publish_save_verdict_(false, tag, io);
    }
}

void ConfigSaves::on(
    const UiRequest::SaveCoreConfig& req,
    const UiRequest::Head& head,
    const NegotiatedCore&,
    OwnerIo& io
) noexcept {
    TASTY_SEAT_BODY(ConfigSaves);
    const CorrelationTag tag = head.tag;
    slot_save_slot_ = req.slot;
    if (!order_save_ask(proto::SaveKind::Slot, tag, io)) {
        publish_save_verdict_(false, tag, io);
    }
}

void ConfigSaves::on(
    const UiRequest::ResetCoreDefaults&,
    const UiRequest::Head& head,
    const NegotiatedCore& core,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(ConfigSaves);
    const CorrelationTag tag = head.tag;
    const auto row = cores::find_core(core.core_name().view());

    if (row && settings_acts(row->profile) != SettingsActs::SaveAndReset) {
        publish_save_verdict_(false, tag, io);
        return;
    }
    const auto rel = core_cfg_rel(core.saved_cfg_stem().view());
    const Ex<std::optional<DipDefaults>> dips = dip_defaults_(core);
    if (!rel || !dips) {
        publish_save_verdict_(false, tag, io);
        return;
    }
    bool ok = true;
    for (const proto::BitField field : kStatusWordFields) {
        const proto::LinkOp op = infra::make<proto::LinkOp>(
            proto::LinkOp::WriteStatus{.field = field, .value = proto::FieldValue{}}
        );
        ok = push_gating(io, sleeper_, op) && ok;
    }
    if (*dips)
        ok = push_dip_defaults_((*dips)->table, io) && ok;
    const proto::StatusWord::Bytes zero = proto::StatusWord{}.to_le_bytes();
    ok = write_durably_(rel->view(), std::as_bytes(std::span{zero}), io) && ok;
    if (*dips) {
        const cores::mra::DipWord::Bytes pack = (*dips)->table.dip_def.le_bytes();
        ok = write_durably_((*dips)->rel, std::as_bytes(std::span{pack}), io) && ok;
    }
    publish_save_verdict_(ok, tag, io);
}

Ex<std::optional<ConfigSaves::DipDefaults>> ConfigSaves::dip_defaults_(
    const NegotiatedCore& core
) const {
    if (!core.made_with_manifest())
        return std::optional<DipDefaults>{};
    const cores::CoreManifest manifest{
        .path = core.manifest_rel().view(),
        .text = core.manifest_text()
    };
    Ex<std::optional<cores::mra::ManifestDips>> dips = cores::mra::read_manifest_dips(
        manifest,
        vfs_
    );
    if (!dips)
        return std::unexpected(dips.error());
    if (!*dips)
        return std::optional<DipDefaults>{};
    cores::mra::ManifestDips& found = **dips;
    return std::optional<DipDefaults>{DipDefaults{
        .table = std::move(found.switches),
        .rel = svc::card_rel({svc::kConfigDir, svc::kDipsDir, found.dip_name})
    }};
}

bool ConfigSaves::push_dip_defaults_(const cores::mra::SwitchTable& table, OwnerIo& io) noexcept {
    bool ok = true;
    for (std::size_t i = 0; i < table.rows.size(); ++i) {
        const cores::mra::DipRow& d = table.rows[i];
        const cores::mra::DipWord held = table.dip_def.masked(d.field.mask());
        const auto choices = proto::DipChoiceCount::truncating(d.choices.size());
        for (proto::DipChoice n{}; n.within(choices); n = n.after()) {
            if (n.pick(d.choices).val != held)
                continue;
            const proto::LinkOp op = infra::make<proto::LinkOp>(
                proto::LinkOp::SetDip{.row = proto::DipRowIndex::truncating(i), .choice = n}
            );
            ok = push_gating(io, sleeper_, op) && ok;
            break;
        }
    }

    const proto::LinkOp pulse = infra::make<proto::LinkOp>(
        proto::LinkOp::PulseOption{.bit = proto::kResetBit}
    );
    return push_gating(io, sleeper_, pulse) && ok;
}

void ConfigSaves::publish_slot_previews(const NegotiatedCore& core) {
    TASTY_SEAT_BODY(ConfigSaves);
    preview_scratch_ = ConfigSlotTable{};
    const auto codec = codec_(core);
    if (codec) {
        const cores::ConfigSlotCount count = std::min(
            codec->slot_count(),
            cores::ConfigSlotCount::truncating(cores::kMaxConfigSlots)
        );
        preview_scratch_.count = count;
        preview_scratch_.rules = codec->rules();
        count.for_each_slot([&](cores::ConfigSlot slot) {
            const std::vector<std::uint8_t> bytes = read_slot_(slot_rel(slot, core));
            if (!bytes.empty())
                preview_scratch_.exists = preview_scratch_.exists.with(slot);
            const auto blob = cores::ConfigBlob{
                infra::byte_cast<const std::byte>(std::span(bytes))
            };
            preview_scratch_.preview[slot] = codec->preview(blob);
        });
    }
    config_slot_cell_.publish(preview_scratch_);
}

bool ConfigSaves::order_slot_bind_(std::string_view rel, const NegotiatedCore& core, OwnerIo& io) {
    TASTY_SEAT_BODY(ConfigSaves);
    const auto codec = codec_(core);
    if (!codec)
        return false;
    std::array<std::byte, cores::kMaxConfigValueBytes> value{};
    const std::vector<std::uint8_t> bytes = read_slot_(rel);
    const auto value_span = std::span<std::byte>(value).first(
        codec->value_bytes().clamp_write(proto::kFileStart, value.size())
    );
    if (!codec->decode(
            cores::ConfigBlob{infra::byte_cast<const std::byte>(std::span(bytes))},
            value_span
        )) {
        return false;
    }
    const auto id = intern_value_(value_span, io);
    if (!id)
        return false;
    proto::LinkOp::BindSlotConfig op{};
    op.file = *id;
    return push_dropping(io, op);
}

SlotLoad ConfigSaves::load_slot(
    cores::ConfigSlot slot,
    CorrelationTag tag,
    const NegotiatedCore& core,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(ConfigSaves);
    const std::string rel = slot_rel(slot, core);
    if (rel.empty())
        return SlotLoad::NoRole;
    if (!order_slot_bind_(rel, core, io)) {
        publish_save_verdict_(false, tag, io);
        return SlotLoad::Refused;
    }
    return SlotLoad::Bound;
}

void ConfigSaves::publish_save_verdict_(bool ok, CorrelationTag tag, OwnerIo& io) noexcept {
    io.events.push(
        Event::InfoRequest{.id = ok ? InfoId::SaveWritten : InfoId::SaveFailed},
        Event::Head{ERR_SITE(), {}, tag}
    );
}

void ConfigSaves::order_save_upload_(OwnerIo& io) noexcept {
    (void)push_dropping(io, proto::LinkOp::SaveUpload{});
}

bool ConfigSaves::order_save_ask(
    proto::SaveKind kind,
    CorrelationTag tag,
    OwnerIo& io,
    bool gating
) noexcept {
    TASTY_SEAT_BODY(ConfigSaves);
    const proto::LinkOp op = infra::make<proto::LinkOp>(
        proto::LinkOp::SaveAsk{.which = kind, .tag = tag}
    );
    if (gating)
        return push_gating(io, sleeper_, op);
    return push_dropping(io, op);
}

bool ConfigSaves::write_durably_(
    std::string_view rel,
    std::span<const std::byte> bytes,
    OwnerIo& io
) {
    if (card_.replace_file(rel, bytes).has_value())
        return true;
    io.tally.crossed.save_write_failures.add();
    return false;
}

void ConfigSaves::on(
    const UiRequest::SaveConfig&,
    const UiRequest::Head& head,
    const NegotiatedCore& core,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(ConfigSaves);
    const CorrelationTag tag = head.tag;
    const auto row = cores::find_core(core.core_name().view());

    if (row && row->profile.config_codec && row->profile.settings_in_startup_slot) {
        slot_save_slot_ = cores::kStartupSlot;
        if (!order_save_ask(proto::SaveKind::Slot, tag, io))
            publish_save_verdict_(false, tag, io);
        return;
    }

    if (row && row->profile.suppress_reset_status_write) {
        publish_save_verdict_(false, tag, io);
        return;
    }
    const auto rel = core_cfg_rel(core.saved_cfg_stem().view());
    if (!rel) {
        publish_save_verdict_(false, tag, io);
        return;
    }
    const auto sample = status_cell_.sample();
    if (!sample.generation.held()) {

        publish_save_verdict_(false, tag, io);
        return;
    }

    const proto::StatusWord::Bytes bytes = sample.value.to_le_bytes();
    bool ok = write_durably_(rel->view(), std::as_bytes(std::span{bytes}), io);

    if (row && row->profile.config_codec) {

        slot_save_slot_ = cores::kStartupSlot;
        ok = core.core_live() && order_save_ask(proto::SaveKind::Slot, tag, io) && ok;
    }
    order_save_upload_(io);
    publish_save_verdict_(ok, tag, io);
}

void ConfigSaves::on_save_bytes(
    const proto::LinkEvent::SaveBytes& e,
    const NegotiatedCore& core,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(ConfigSaves);
    if (e.status != proto::SaveStatus::Bytes) {

        if (e.tag)
            publish_save_verdict_(false, e.tag, io);
        return;
    }
    if (e.which == proto::SaveKind::Slot) {
        on_slot_value(e, core, io);
        return;
    }
    const auto path = rx_.bytes(e.rel_path);
    const auto payload = rx_.bytes(e.payload);
    const bool ok = write_durably_(infra::as_text(path), std::as_bytes(payload), io);

    if (e.tag && !ok)
        publish_save_verdict_(false, e.tag, io);
}

void ConfigSaves::on_slot_value(
    const proto::LinkEvent::SaveBytes& e,
    const NegotiatedCore& core,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(ConfigSaves);
    const auto codec = codec_(core);
    const std::string rel = codec ? slot_rel(slot_save_slot_, core) : std::string{};
    const auto payload = rx_.bytes(e.payload);
    std::array<std::byte, cores::kMaxConfigValueBytes> file{};
    const auto encoded = codec ? codec->encode(infra::byte_cast<const std::byte>(payload), file)
                               : std::span<const std::byte>{};
    const bool ok = !rel.empty() && !encoded.empty() && write_durably_(rel, encoded, io);
    if (e.tag && !ok)
        publish_save_verdict_(false, e.tag, io);
    if (e.tag && ok) {
        io.tally.config_saves.add();

        publish_slot_previews(core);
    }
}

}
