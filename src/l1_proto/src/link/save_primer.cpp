// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/save_primer.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <utility>

#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/prelude.h"

namespace mister::proto::link {

Ex<void> SavePrimer::begin(
    const Env& env,
    const SaveTarget& target,
    const SaveStateDecl& ss,
    const hal::FpgaAperture& aperture
) {
    end();
    load_failures_ = {};
    const std::optional<SaveStateName> name = SaveStateName::of(target);
    if (!name) {
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    }

    if (ss.size < SaveStateEngine::kHeaderBytes) {
        return std::unexpected(Error{Errc::bad_confstr, ERR_SITE(), ss.size});
    }
    for (const StateSlot slot : kStateSlots) {
        auto region = SaveStateEngine::slot_region(aperture, ss, slot);
        if (!region)
            continue;
        auto m = env.map.map(*region);
        if (!m) {
            end();
            return std::unexpected(m.error());
        }
        regions_[slot] = std::move(*m);
    }
    names_.assign(1, *name);
    if (auto was = SaveStateName::former_of(target))
        names_.push_back(std::move(*was));
    window_ = ss;
    loading_ = false;
    off_ = 0;
    for (const StateSlot slot : kStateSlots) {
        if (!regions_[slot])
            continue;
        slot_ = slot;
        break;
    }
    return {};
}

void SavePrimer::end() noexcept {
    for (auto& r : regions_)
        r.reset();
    slot_.reset();
    names_.clear();
    path_.clear();
    window_ = SaveStateDecl{};
}

Ex<bool> SavePrimer::step(const Env& env) {
    if (!priming())
        return false;
    auto& mem = *regions_[*slot_];
    const std::size_t len = static_cast<std::size_t>(window_.size);
    if (!loading_) {
        const std::size_t n = kStepBytes.min(FileSize{len - off_}).file_word<std::size_t>();
        mem.fill(infra::ByteOffset{off_}, infra::ByteCount{n}, std::byte{0});
        off_ += n;
        if (off_ == len) {
            loading_ = true;
            off_ = 0;
        }
        return true;
    }
    if (load_step_(env, mem)) {
        mem.store_release(SaveStateEngine::kCounterWord, SaveStateEngine::kSentinel);
        slot_ = slot_->next();
        while (slot_ && !regions_[*slot_])
            slot_ = slot_->next();
        loading_ = false;
        off_ = 0;
    }
    return priming();
}

bool SavePrimer::load_step_(const Env& env, hal::FpgaMemory& mem) {
    const std::size_t len = static_cast<std::size_t>(window_.size);
    const std::size_t n = kStepBytes.min(FileSize{len - off_}).file_word<std::size_t>();
    const auto r = mem.file_in(
        infra::ByteOffset{off_},
        infra::ByteCount{n},
        [&](std::span<std::byte> dst) {
            return off_ == 0 ? first_chunk_(env, *slot_, dst)
                             : env.files.read_at(path_, proto::kFileStart + FileSize{off_}, dst);
        }
    );
    if (!r) {

        if (r.error().code != Errc::not_found || off_ != 0)
            load_failures_.add();
        return true;
    }
    off_ += *r;
    return *r < n || off_ == len;
}

Ex<std::size_t> SavePrimer::first_chunk_(const Env& env, StateSlot slot, std::span<std::byte> dst) {
    Ex<std::size_t> r = std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    const auto absent = [&](std::string path) {
        path_ = std::move(path);
        r = env.files.read_at(path_, proto::kFileStart, dst);
        return !r && r.error().code == Errc::not_found;
    };
    for (const SaveStateName& name : names_) {
        if (!absent(name.path(slot)))
            return r;

        if (slot == kStateSlots.front() && !absent(name.stock_path()))
            return r;
    }
    return r;
}

}
