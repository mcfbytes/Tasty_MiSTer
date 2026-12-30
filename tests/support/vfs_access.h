// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "infra/errno.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/tally.h"
#include "../../l2_services/src/vfs_detail.h"
#include "support/durability_log.h"
#include "support/memory_mounts.h"
#include "support/temp_root.h"
#include "svc/types.h"
#include "svc/vfs.h"

namespace mister::svc {

struct VfsTestAccess {

    [[nodiscard]] static Ex<Vfs> create_at(std::string_view root_path) {
        return Vfs::create_host(root_path);
    }

    [[nodiscard]] static Ex<void> mount_memory(
        Vfs& v,
        std::string_view path,
        std::span<const std::byte> blob,
        Crc32 crc = Crc32::kUndeclared
    ) {
        if (path.empty())
            return std::unexpected(infra::errno_error(Errc::io, ERR_SITE(), EINVAL));
        overlay_(v).mount(composed_(v, path), blob, crc);
        return {};
    }

    [[nodiscard]] static infra::Tally sequential_hints(
        const Vfs& v,
        std::string_view path
    ) noexcept {
        if (!has_overlay(v))
            return infra::Tally{};
        return memory_of(v).mounts().sequential_hints(composed_(v, path));
    }

    [[nodiscard]] static bool has_overlay(const Vfs& v) noexcept {
        return v.source_ != nullptr && v.source_->kind() == VfsSource::Kind::Memory;
    }

    static void meter_io(MemoryMounts& m, IIoMeter& meter) { m.meter_ = infra::OptRef{meter}; }

    static void meter_io(Vfs& v, IIoMeter& meter) { meter_io(overlay_(v), meter); }

    static void refuse_io(
        MemoryMounts& m,
        std::string key,
        MemoryMounts::IoVerb verb,
        infra::Errno err,
        FileSize grace = FileSize{}
    ) {
        m.refusals_.push_back(MemoryMounts::Refusal{std::move(key), verb, err, grace});
    }

    static void refuse_io(
        Vfs& v,
        std::string_view path,
        MemoryMounts::IoVerb verb,
        infra::Errno err,
        FileSize grace = FileSize{}
    ) {
        refuse_io(overlay_(v), composed_(v, path), verb, err, grace);
    }

    static void lift_refusals(Vfs& v) { overlay_(v).refusals_.clear(); }

    static void open_as_root(Vfs& v) { overlay_(v).as_root_ = true; }

    [[nodiscard]] static DurabilityLog durability_log(const Vfs& v) noexcept {
        return DurabilityCountersTestAccess::log(*v.durable_.counters());
    }

private:
    [[nodiscard]] static std::string composed_(const Vfs& v, std::string_view path) {
        return detail::compose(v.root_path_, path);
    }

    [[nodiscard]] static const MemorySource& memory_of(const Vfs& v) noexcept {
        return static_cast<const MemorySource&>(*v.source_);
    }

    static MemoryMounts& overlay_(Vfs& v) {
        if (!has_overlay(v))
            v.source_ = std::make_unique<MemorySource>(std::move(v.source_));
        return static_cast<MemorySource&>(*v.source_).mounts();
    }
};

struct IoSnapshot {
    FileSize read{};
    FileSize written{};
    infra::Tally flushes{};
};

class IoMeter final : public IIoMeter {
public:
    void read(FileSize n) noexcept override {
        read_.fetch_add(n.file_word<std::uint64_t>(), kOrder);
    }

    void written(FileSize n) noexcept override {
        written_.fetch_add(n.file_word<std::uint64_t>(), kOrder);
    }

    void flushed() noexcept override { flushes_.fetch_add(1, kOrder); }

    [[nodiscard]] IoSnapshot snapshot() const noexcept {
        return IoSnapshot{
            FileSize{read_.load(kOrder)},
            FileSize{written_.load(kOrder)},
            infra::Tally{flushes_.load(kOrder)}
        };
    }

private:
    static constexpr std::memory_order kOrder = std::memory_order_relaxed;
    std::atomic<std::uint64_t> read_{0};
    std::atomic<std::uint64_t> written_{0};
    std::atomic<std::uint32_t> flushes_{0};
};

}

namespace mister::testing {

[[nodiscard]] inline svc::Vfs open_vfs(const TempRoot& root) {
    auto v = svc::VfsTestAccess::create_at(root.path());
    if (!v) {
        std::printf("open_vfs: cannot open root '%s'\n", root.path().c_str());
        std::abort();
    }
    return std::move(*v);
}

}
