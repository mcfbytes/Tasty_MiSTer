// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/unique_fd.h"
#include "proto/types.h"
#include "svc/durable_write.h"
#include "svc/file.h"

namespace mister::svc::detail {

enum class FileKind : std::uint8_t { Real, BlockDev, Shm };

class PosixFile final : public IFile {
public:
    PosixFile(
        UniqueFd fd,
        FileKind kind,
        std::optional<FileSize> fixed_size,
        std::string path,
        bool unlink_at_close,
        std::shared_ptr<DurabilityCounters> counters
    );

    ~PosixFile() override;

    PosixFile(const PosixFile&) = delete;
    PosixFile& operator=(const PosixFile&) = delete;

    [[nodiscard]] Ex<infra::ByteCount> read_at(
        proto::FileOffset at,
        std::span<std::byte> dst
    ) override;

    [[nodiscard]] Ex<infra::ByteCount> write_at(
        proto::FileOffset at,
        std::span<const std::byte> src
    ) override;

    [[nodiscard]] Ex<FileSize> size() const override;

    [[nodiscard]] Ex<void> flush() override;

    [[nodiscard]] Ex<void> advise(Access a, proto::FileOffset at, FileSize len) override;

    [[nodiscard]] Ex<FileFacts> facts() const override;
    [[nodiscard]] Ex<void> set_len(FileSize size) override;
    [[nodiscard]] Ex<void> set_modified(std::chrono::sys_seconds when) override;

private:
    UniqueFd fd_;
    std::string path_;
    std::optional<FileSize> fixed_size_{};
    FileKind kind_ = FileKind::Real;
    bool unlink_at_close_ = false;

    std::shared_ptr<DurabilityCounters> counters_;

    static_assert(std::is_trivially_copyable_v<decltype(fixed_size_)>);
};

}
