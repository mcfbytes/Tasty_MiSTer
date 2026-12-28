// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>
#include <type_traits>
#include <variant>

#include "cores/ide/ide_block.h"
#include "cores/ide/ide_channel_row.h"
#include "cores/ide/ide_task_file.h"
#include "cores/ide/ide_transport.h"
#include "cores/ide/ide_types.h"
#include "hal/types.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/disk_act.h"
#include "proto/disk_address.h"
#include "proto/link/capture_frame.h"
#include "proto/link/reply_source.h"
#include "proto/types.h"

namespace mister::cores::ide {

class IdeActWire final : public IIdeTransport {
    TASTY_SEAT_RESIDENT(Io);

public:
    static constexpr std::size_t kPresenceVerbsPerDrive = 2;
    static constexpr std::size_t kDrivesPerChannel = 2;
    static constexpr std::size_t kResetAnswerTaskFiles = 2;
    static constexpr std::size_t kMaxVerbsPerAnswer = kDrivesPerChannel * kPresenceVerbsPerDrive
        + kResetAnswerTaskFiles;
    static_assert(kMaxVerbsPerAnswer == 6, "the engine's worst answer is six verbs");

    static constexpr infra::ByteCount kTaskFileBytes{std::tuple_size_v<IdeTaskFile::Image>};

    explicit IdeActWire(const IdeChannelRow& row) noexcept : row_(row) {}

    void begin(proto::DiskUnit unit) noexcept;

    void clear() noexcept;

    [[nodiscard]] bool empty() const noexcept { return verb_ >= asked_; }

    [[nodiscard]] bool moves_data() const noexcept;

    [[nodiscard]] proto::DiskAct next(
        IIdeBlocks& blocks,
        std::span<std::byte, proto::kDiskActBytes> bytes,
        infra::OptRef<proto::link::IReplySource> replies = {}
    ) noexcept;

    [[nodiscard]] bool receive_done() const noexcept { return receive_done_; }

    void received_taken() noexcept { receive_done_ = false; }

    void write_task_file(const IdeTaskFile& regs) noexcept override;
    void send_data(const IdeSendBlock& block) noexcept override;
    void receive_data(const IdeReceiveBlock& block) noexcept override;
    void write_reg(IdeRegister reg, hal::LinkWord value) noexcept override;

private:
    struct Send {
        IdeSendBlock block;
    };

    struct Receive {
        IdeReceiveBlock block;
    };

    struct TaskFile {
        IdeTaskFile regs;
    };

    struct WriteReg {
        IdeRegister reg;
        hal::LinkWord word;
    };

    enum class VerbKind : std::uint8_t { Send, Receive, TaskFile, WriteReg, kCount };
    using Verb = std::variant<Send, Receive, TaskFile, WriteReg>;
    static_assert(
        std::variant_size_v<Verb> == infra::ordinal(VerbKind::kCount),
        "IdeActWire: one VerbKind name per arm"
    );
    template <VerbKind K, class T>
    static constexpr bool
        kArmIs = std::is_same_v<std::variant_alternative_t<infra::ordinal(K), Verb>, T>;
    static_assert(
        kArmIs<VerbKind::Send, Send>
        && kArmIs<VerbKind::Receive, Receive>
        && kArmIs<VerbKind::TaskFile, TaskFile>
        && kArmIs<VerbKind::WriteReg, WriteReg>
    );

    enum class Reading : std::uint8_t { Captured, Rewind, Rewound, Link };

    void ask_(const Verb& verb) noexcept;

    void land_(
        IIdeBlocks& blocks,
        std::span<const std::byte, proto::kDiskActBytes> bytes,
        infra::OptRef<proto::link::IReplySource> replies
    ) noexcept;
    void piece_home_() noexcept;

    [[nodiscard]] proto::DiskAct receive_(
        const Receive& recv,
        infra::OptRef<proto::link::IReplySource> replies
    ) noexcept;
    [[nodiscard]] proto::DiskAddress address_(IdeRegister reg) const noexcept;

    const IdeChannelRow& row_;
    proto::DiskUnit unit_{};
    std::array<Verb, kMaxVerbsPerAnswer> verbs_{};
    std::size_t asked_ = 0;
    std::size_t verb_ = 0;
    infra::ByteOffset at_{};
    infra::ByteCount in_piece_{};
    std::optional<proto::link::CaptureFrame> captured_{};
    Reading reading_ = Reading::Captured;
    bool block_in_ = false;
    bool receive_done_ = false;
    bool first_ = true;
};

}
