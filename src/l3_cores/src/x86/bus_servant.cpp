// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/bus_servant.h"

#include <array>
#include <utility>

#include "svc/vfs.h"

namespace mister::cores::x86 {

namespace {

constexpr BusDevice kFirstLook = BusDevice::Cdda;

constexpr std::array<BusDevice, 3> kServiceOrder{BusDevice::Ide0, BusDevice::Ide1, BusDevice::Fdc};
constexpr IdeUnit::Channel kFirstChannel{0};
constexpr IdeUnit::Channel kSecondChannel{1};

[[nodiscard]] constexpr bool no_bus_request(proto::ReplyWord head) noexcept {
    return !head.intersects(kBusRequests);
}

[[nodiscard]] constexpr BusDevice successor(BusDevice device) noexcept {
    for (std::size_t i = 0; i < kServiceOrder.size(); ++i)
        if (kServiceOrder[i] == device)
            return kServiceOrder[(i + 1) % kServiceOrder.size()];
    return kServiceOrder.front();
}

[[nodiscard]] constexpr std::optional<IdeUnit::Channel> channel_index(BusDevice device) noexcept {
    switch (device) {
        case BusDevice::Ide0:
            return kFirstChannel;
        case BusDevice::Ide1:
            return kSecondChannel;
        case BusDevice::Fdc:
        case BusDevice::Cdda:
        case BusDevice::Cmos:
            break;
    }
    return std::nullopt;
}

}

BusServant::BusServant(
    infra::OptRef<const svc::Vfs> vfs,
    std::span<const svc::DiskFormatRow> formats,
    const X86Family& family,
    proto::ReplyIndex params_at,
    infra::OptRef<xthread::WakeFlag> activity,
    infra::OptRef<RemountCell> remount,
    infra::OptRef<const os::IClock> clock,
    std::string cmos_path
) noexcept
    : floppy_(vfs, formats, family.drives, params_at, activity),
      channels_(family.ide, vfs, formats),
      desk_(remount) {
    static_assert(kChannels == 2, "the x86 family's RTL decodes at most two IDE channels");
    if (family.cmos == X86Cmos::Kept && vfs && clock && !cmos_path.empty())
        cmos_.emplace(*vfs, *clock, std::move(cmos_path));
}

infra::OptRef<ide::IdeChannel> BusServant::channel_for_(BusDevice device) noexcept {
    const std::optional<IdeUnit::Channel> index = channel_index(device);
    if (!index)
        return {};
    return channels_.find(*index);
}

MountState BusServant::bind(proto::DiskUnit unit, std::string_view path) noexcept {
    TASTY_SEAT_BODY(BusServant);
    const auto slot = X86Slot::of(unit);
    if (!slot)
        return MountState::Failed;
    if (const auto floppy = slot->floppy())
        return floppy_.bind(*floppy, path);
    const auto channel = slot->ide();
    if (!channel)
        return MountState::Failed;
    const auto held = channels_.find(channel->channel);
    if (!held)
        return MountState::Failed;
    held->configure(channel->drive, path);
    return MountState::Done;
}

void BusServant::notice(proto::DiskNotice which) noexcept {
    TASTY_SEAT_BODY(BusServant);
    switch (which) {
        case proto::DiskNotice::Reset:
            channels_.restore_volumes();
            break;
        case proto::DiskNotice::Leaving:
        case proto::DiskNotice::Restarting:
            if (cmos_)
                cmos_->closing();
            break;
        case proto::DiskNotice::Started:
            if (cmos_)
                cmos_->started();
            break;
        case proto::DiskNotice::OsdShown:
        case proto::DiskNotice::kCount:
            break;
    }
}

bool BusServant::owes_leaving() const noexcept {
    TASTY_SEAT_BODY(BusServant);
    return cmos_ && cmos_->owes();
}

std::optional<proto::DiskAct::NotBefore> BusServant::next_turn() const noexcept {
    TASTY_SEAT_BODY(BusServant);
    if (!cmos_)
        return std::nullopt;
    return cmos_->next_turn();
}

ServantNotice BusServant::take_notice() noexcept {
    TASTY_SEAT_BODY(BusServant);
    return cmos_ ? cmos_->take_notice() : ServantNotice::None;
}

proto::DiskAct BusServant::start_device_(
    BusDevice device,
    const proto::user_io::PollFrame& block,
    std::span<std::byte, proto::kDiskActBytes> bytes
) noexcept {
    switch (device) {
        case BusDevice::Cdda:
            return start_cdda_(block, bytes);
        case BusDevice::Cmos:
            return cmos_ ? cmos_->start() : proto::DiskAct::none();
        case BusDevice::Fdc:
            return floppy_.start(block, bytes);
        case BusDevice::Ide0:
        case BusDevice::Ide1:
            if (const auto channel = channel_for_(device))
                return channel->start(block, bytes);
            return proto::DiskAct::none();
    }
    return proto::DiskAct::none();
}

proto::DiskAct BusServant::resume_device_(
    BusDevice device,
    std::span<std::byte, proto::kDiskActBytes> bytes
) noexcept {
    switch (device) {
        case BusDevice::Cdda:
            return egress_.next_act(kCddaPort, bytes);
        case BusDevice::Cmos:
            if (cmos_)
                cmos_->take(bytes);
            return proto::DiskAct::none();
        case BusDevice::Fdc:
            return floppy_.resume(bytes);
        case BusDevice::Ide0:
        case BusDevice::Ide1: {
            const std::optional<IdeUnit::Channel> at = channel_index(device);
            const auto channel = channel_for_(device);
            if (!at || !channel)
                return proto::DiskAct::none();

            desk_.serve(*at);
            const proto::DiskAct act = channel->resume(
                bytes,
                infra::OptRef<ide::IRemountAsk>{desk_}
            );
            desk_.served();
            return act;
        }
    }
    return proto::DiskAct::none();
}

proto::DiskAct BusServant::start_cdda_(
    const proto::user_io::PollFrame& block,
    std::span<std::byte, proto::kDiskActBytes> bytes
) noexcept {
    if (!block.reply(proto::ReplyIndex{}).intersects(kCddaRequest))
        return proto::DiskAct::none();
    const infra::OptRef<ide::AtapiDrive> drive = channels_.playing_drive();
    if (!drive || !egress_.stage(*drive))
        return proto::DiskAct::none();
    return egress_.next_act(kCddaPort, bytes);
}

proto::DiskAct BusServant::start(
    const proto::user_io::PollFrame& block,
    std::span<std::byte, proto::kDiskActBytes> bytes
) noexcept {
    TASTY_SEAT_BODY(BusServant);

    const proto::DiskAct first = start_device_(kFirstLook, block, bytes);
    if (first.kind() != proto::DiskAct::Kind::None) {
        open_ = kFirstLook;
        return first;
    }

    const proto::DiskAct chip = start_device_(BusDevice::Cmos, block, bytes);
    if (chip.kind() != proto::DiskAct::Kind::None) {
        open_ = BusDevice::Cmos;
        return chip;
    }

    if (no_bus_request(block.reply(proto::ReplyIndex{})))
        return proto::DiskAct::none();
    BusDevice device = last_ ? successor(*last_) : kServiceOrder.front();
    for (std::size_t i = 0; i < kServiceOrder.size(); ++i) {
        const proto::DiskAct act = start_device_(device, block, bytes);
        if (act.kind() != proto::DiskAct::Kind::None) {
            last_ = device;
            open_ = device;
            return act;
        }
        device = successor(device);
    }
    return proto::DiskAct::none();
}

proto::DiskAct BusServant::resume(std::span<std::byte, proto::kDiskActBytes> bytes) noexcept {
    TASTY_SEAT_BODY(BusServant);
    if (!open_)
        return proto::DiskAct::none();
    const proto::DiskAct act = resume_device_(*open_, bytes);
    if (act.kind() == proto::DiskAct::Kind::None)
        open_.reset();
    return act;
}

void BusServant::release() noexcept {
    TASTY_SEAT_BODY(BusServant);
    floppy_.release();
    channels_.release();
    egress_.clear();
    if (cmos_)
        cmos_->forget();
    last_.reset();
    open_.reset();
}

}
