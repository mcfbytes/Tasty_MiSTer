// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/ide/ide_act_wire.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <variant>

#include "infra/affine.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "proto/disk_protocol.h"
#include "proto/disk_protocol_row.h"
#include "proto/link_sel.h"
#include "proto/uio_opcodes.h"

namespace mister::cores::ide {

namespace {

constexpr hal::LinkWord kDataOut = proto::word(proto::UioOp::DmaWrite);
constexpr hal::LinkWord kDataIn = proto::word(proto::UioOp::DmaRead);

constexpr infra::ByteCount kMostPerAct{proto::kDiskActBytes};
constexpr infra::ByteCount kWordBytes{sizeof(hal::LinkWord)};

constexpr infra::ByteCount kSectorBytes{proto::kDiskActBytes};

constexpr proto::LinkSel kCaptureSelect = proto::disk_protocol_row(proto::DiskProtocol::Ide)
                                              .lane->select;

}

void IdeActWire::begin(proto::DiskUnit unit) noexcept {
    TASTY_SEAT_BODY(IdeActWire);
    unit_ = unit;
    first_ = true;
    clear();
}

void IdeActWire::clear() noexcept {
    TASTY_SEAT_BODY(IdeActWire);
    asked_ = 0;
    verb_ = 0;
    at_ = {};
    in_piece_ = {};
    captured_.reset();
    reading_ = Reading::Captured;
    block_in_ = false;
    receive_done_ = false;
}

bool IdeActWire::moves_data() const noexcept {
    return std::ranges::any_of(std::span{verbs_}.first(asked_), [](const Verb& verb) {
        return std::holds_alternative<Send>(verb) || std::holds_alternative<Receive>(verb);
    });
}

void IdeActWire::ask_(const Verb& verb) noexcept {
    if (asked_ >= verbs_.size())
        fatal(Error{Errc::contract, ERR_SITE(), 0}, "IdeActWire: an answer past its verb bound");
    verbs_[asked_] = verb;
    ++asked_;
}

proto::DiskAddress IdeActWire::address_(IdeRegister reg) const noexcept {
    return row_.base + reg.offset();
}

void IdeActWire::write_task_file(const IdeTaskFile& regs) noexcept {
    TASTY_SEAT_BODY(IdeActWire);
    ask_(TaskFile{.regs = regs});
}

void IdeActWire::send_data(std::span<const std::byte> data) noexcept {
    TASTY_SEAT_BODY(IdeActWire);
    if (data.empty())
        return;
    ask_(Send{.bytes = data});
}

void IdeActWire::receive_data(std::span<std::byte> into) noexcept {
    TASTY_SEAT_BODY(IdeActWire);
    if (into.empty())
        return;
    ask_(Receive{.bytes = into});
}

void IdeActWire::write_reg(IdeRegister reg, hal::LinkWord value) noexcept {
    TASTY_SEAT_BODY(IdeActWire);
    ask_(WriteReg{.reg = reg, .word = value});
}

void IdeActWire::land_(std::span<const std::byte, proto::kDiskActBytes> bytes) noexcept {
    if (reading_ == Reading::Rewind) {
        reading_ = Reading::Rewound;
        return;
    }
    if (in_piece_.empty())
        return;
    if (captured_) {
        const proto::link::CaptureFrame asked = *captured_;
        captured_.reset();
        if (!replies_ || !replies_->take(asked, in_piece_)) {
            in_piece_ = {};
            at_ = {};
            reading_ = Reading::Rewind;
            return;
        }
    } else {
        std::copy_n(bytes.begin(), in_piece_.size(), in_piece_.begin());
    }
    piece_home_();
}

void IdeActWire::piece_home_() noexcept {

    const infra::ByteCount whole{std::get<Receive>(verbs_[verb_]).bytes.size()};
    at_ += infra::ByteCount{in_piece_.size()};
    in_piece_ = {};
    if (at_ != infra::affine::end_of<infra::ByteOffset>(whole))
        return;
    ++verb_;
    at_ = {};
    reading_ = Reading::Captured;
    block_in_ = block_in_ || kSectorBytes.divides(whole);
    receive_done_ = true;
}

proto::DiskAct IdeActWire::receive_(const Receive& recv) noexcept {
    const infra::ByteCount whole{recv.bytes.size()};
    if (reading_ == Reading::Captured) {
        const std::optional<proto::CaptureTag> tag = replies_ && kSectorBytes.divides(whole)
            ? replies_->open()
            : std::optional<proto::CaptureTag>{};
        if (tag) {
            in_piece_ = proto::kDiskCaptureBytes.first_in(infra::affine::from(recv.bytes, at_));
            const proto::DiskAct act = proto::DiskAct::in(
                                           kDataIn,
                                           infra::ByteCount{in_piece_.size()}
            )
                                           .at(address_(IdeRegister::kData))
                                           .captured(*tag);
            captured_ = proto::link::CaptureFrame::of(act, kCaptureSelect);
            return act;
        }
        reading_ = at_ == infra::ByteOffset{} ? Reading::Link : Reading::Rewind;
        at_ = {};
    }
    if (reading_ == Reading::Rewind)
        return proto::DiskAct::in(kDataIn, kWordBytes).at(address_(IdeRegister::kTaskFile));
    in_piece_ = kMostPerAct.first_in(infra::affine::from(recv.bytes, at_));
    return proto::DiskAct::in(kDataIn, infra::ByteCount{in_piece_.size()})
        .at(address_(IdeRegister::kData));
}

proto::DiskAct IdeActWire::next(std::span<std::byte, proto::kDiskActBytes> bytes) noexcept {
    TASTY_SEAT_BODY(IdeActWire);
    land_(bytes);
    if (verb_ >= asked_)
        return proto::DiskAct::none();

    const Verb& verb = verbs_[verb_];
    proto::DiskAct act = proto::DiskAct::none();
    if (const auto* task = std::get_if<TaskFile>(&verb)) {

        const IdeTaskFile::Image image = task->regs.packet ? task->regs.encode_packet()
                                                           : task->regs.encode();
        std::ranges::copy(image, bytes.begin());
        act = proto::DiskAct::out(kDataOut, kTaskFileBytes).at(address_(IdeRegister::kTaskFile));

        if (block_in_ && replies_)
            act = act.over_link();
        ++verb_;
    } else if (const auto* send = std::get_if<Send>(&verb)) {
        const infra::ByteCount whole{send->bytes.size()};
        const std::span<const std::byte> part = kMostPerAct.first_in(
            infra::affine::from(send->bytes, at_)
        );
        const infra::ByteCount piece{part.size()};
        std::copy(part.begin(), part.end(), bytes.begin());
        act = proto::DiskAct::out(kDataOut, piece).at(address_(IdeRegister::kData));
        at_ += piece;
        if (at_ == infra::affine::end_of<infra::ByteOffset>(whole)) {
            ++verb_;
            at_ = {};
        }
    } else if (const auto* recv = std::get_if<Receive>(&verb)) {
        act = receive_(*recv);
    } else if (const auto* reg = std::get_if<WriteReg>(&verb)) {
        reg->word.store_le(bytes.first<sizeof(hal::LinkWord)>());
        act = proto::DiskAct::out(kDataOut, kWordBytes).at(address_(reg->reg));
        ++verb_;
    } else {
        return proto::DiskAct::none();
    }
    if (first_) {
        act = act.with_unit(unit_);
        first_ = false;
    }
    return act;
}

}
