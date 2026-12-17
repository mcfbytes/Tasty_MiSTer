// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/disc/disc_store.h"

#include "infra/byte_view.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "svc/disc/disc_engine.h"

namespace mister::svc::disc {

bool DiscStore::mounted_for_test() const noexcept {
    const infra::OptRef<const DiscEngine> engine = holder_.engine();
    return engine && engine->mounted();
}

void DiscStore::publish_(infra::OptRef<const IDiscRules> rules) noexcept {

    if (const infra::OptRef<DiscEngine> engine = holder_.engine()) {
        DiscGeometry shape = engine->geometry();

        if (shape.mounted && rules)
            shape.identity = rules->identify(shape, *this);
        geom_.publish(shape);
        counters_.publish(engine->counters());
        shape_ = shape;
        rules_ = shape.mounted ? rules : infra::OptRef<const IDiscRules>{};
    } else {
        const DiscGeometry shape{};
        geom_.publish(shape);
        counters_.publish(DiscCounters{});
        shape_ = shape;
        rules_ = {};
    }
}

Ex<infra::ByteCount> DiscStore::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(DiscStore);
    if (!holder_.engine() || !rules_) {
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    }
    const infra::OptRef<const IDiscRules> rules = rules_;
    const proto::BlockSize bs = rules->block_size();
    proto::Lba lba = proto::end_lba(at - proto::kFileStart, bs);

    const DiscGeometry shape = shape_;
    std::span<std::byte> rest = dst;
    while (bs.whole_in(rest)) {
        rules->fill(shape, *this, lba, bs.block_of(infra::byte_cast<std::uint8_t>(rest)));
        rest = bs.past_in(rest);
        lba = lba + proto::BlockCount{1};
    }
    return infra::ByteCount{dst.size() - rest.size()};
}

Ex<infra::ByteCount> DiscStore::write_at(proto::FileOffset, std::span<const std::byte>) {
    TASTY_SEAT_BODY(DiscStore);
    return std::unexpected(Error{Errc::io, ERR_SITE(), 0});
}

Ex<proto::FileSize> DiscStore::open_extent(proto::SlotIndex, const BlockCtl::StorageOrder&) {
    TASTY_SEAT_BODY(DiscStore);
    return proto::FileSize{};
}

void DiscStore::release(proto::SlotIndex) noexcept {
    TASTY_SEAT_BODY(DiscStore);
}

Ex<std::span<std::byte>> DiscStore::read_form(
    DiscForm form,
    proto::Lba lba,
    std::span<std::byte> dst,
    std::optional<SectorHeader> header
) {
    TASTY_SEAT_BODY(DiscStore);
    const infra::OptRef<DiscEngine> engine = holder_.engine();
    if (!engine)
        return std::unexpected(Error{Errc::mount_failed, ERR_SITE(), 0});
    Ex<std::span<std::byte>> r = holder_.read_form(form, lba, dst, header);

    switch (form) {
        case DiscForm::Subcode:
            break;
        case DiscForm::UserData:
        case DiscForm::RawFrame:
        case DiscForm::FullFrame:

            if (lba != next_lba_)
                engine->advise_ahead(lba);
            next_lba_ = lba + proto::BlockCount{1};
            break;
    }

    counters_.publish(engine->counters());
    return r;
}

Ex<void> DiscStore::ensure_engine_(infra::OptRef<const CuePolicy> policy) noexcept {

    if (policy.has_value() && (!policy_.has_value() || &*policy_ != &*policy)) {
        holder_.reset();
        policy_ = policy;
    }
    if (!holder_.engine()) {
        if (!policy_.has_value()) {
            publish_();
            return std::unexpected(Error{Errc::mount_failed, ERR_SITE(), 0});
        }
        if (const Ex<void> built = holder_.create(opener_, *policy_); !built) {
            publish_();
            return std::unexpected(built.error());
        }
        next_lba_ = {};
    }
    return {};
}

DiscMountAnswer DiscStore::do_mount(
    infra::OptRef<const CuePolicy> policy,
    std::string_view path,
    infra::OptRef<const IDiscRules> rules
) noexcept {
    TASTY_SEAT_BODY(DiscStore);
    if (const Ex<void> ready = ensure_engine_(policy); !ready) {
        return DiscMountAnswer::refused(ready.error());
    }

    if (path.empty()) {
        (void)holder_.engine()->unmount();
        publish_();
        return DiscMountAnswer{};
    }
    const Ex<void> mounted = holder_.engine()->mount(path);
    publish_(mounted ? rules : infra::OptRef<const IDiscRules>{});
    return mounted ? DiscMountAnswer::mounted() : DiscMountAnswer::refused(mounted.error());
}

DiscMountAnswer DiscStore::do_unmount(infra::OptRef<const CuePolicy> policy) noexcept {
    TASTY_SEAT_BODY(DiscStore);
    if (!ensure_engine_(policy))
        return DiscMountAnswer{};
    (void)holder_.engine()->unmount();
    publish_();
    return DiscMountAnswer{};
}

void DiscStore::do_release() noexcept {
    TASTY_SEAT_BODY(DiscStore);
    holder_.reset();
    policy_.reset();
    publish_();
}

}
