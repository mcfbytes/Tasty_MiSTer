// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/bootcore_owner.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "app/front_end_image.h"
#include "infra/path_text.h"
#include "proto/types.h"
#include "svc/card_dirs.h"
#include "svc/config_snapshot.h"
#include "svc/dir_entry.h"
#include "svc/read_bounded.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

constexpr proto::FileSize kLastcoreCap{infra::kPathMax};
constexpr proto::FileSize kLoadedCoreCap{2 * (infra::kPathMax + 1)};

constexpr char kCoreFolderMark = '_';

[[nodiscard]] std::string lastcore_rel() {
    return svc::card_rel({svc::kConfigDir, svc::kLastcoreFile});
}

[[nodiscard]] std::optional<svc::BootcoreTarget> target_of(const svc::ConfigSnapshot& cfg) {
    return svc::BootcoreTarget::of(cfg.bootcore());
}

[[nodiscard]] bool takes(
    const svc::BootcoreCandidate& c,
    const std::optional<svc::BootcoreCandidate>& best
) noexcept {
    return c.beats(best.value_or(svc::BootcoreCandidate{}));
}

}

void BootcoreOwner::on_front_end_loaded(
    const svc::ConfigSnapshot& in_force,
    std::string_view path
) {
    TASTY_SEAT_BODY(BootcoreOwner);
    if (started_) {
        on_core_loaded(in_force, path);
        return;
    }
    started_ = true;
    const std::optional<svc::BootcoreTarget> target = target_of(in_force);
    if (!target)
        return;
    offer_(*target, in_force.bootcore_delay());
}

void BootcoreOwner::on_hosted_front_end_loaded(
    const svc::ConfigSnapshot& in_force,
    std::string_view path
) {
    TASTY_SEAT_BODY(BootcoreOwner);
    if (started_)
        on_core_loaded(in_force, path);
    started_ = true;
}

void BootcoreOwner::keep_loaded_core(std::string_view path) {
    TASTY_SEAT_BODY(BootcoreOwner);
    if (path.empty())
        return;
    std::string text;
    if (!path.starts_with('/')) {
        text = w_.vfs.root_path();
        text += '/';
    }
    text += path;
    text += "\n\n";
    const std::string rel = svc::card_rel({svc::kConfigDir, svc::kLoadedCoreFile});
    const Ex<std::vector<std::byte>> held = svc::read_bounded(w_.vfs, rel, kLoadedCoreCap);
    const std::span<const std::byte> wanted = std::as_bytes(std::span<const char>{text});
    if (held && std::ranges::equal(*held, wanted))
        return;

    (void)card_.replace_file(rel, wanted);
}

void BootcoreOwner::on_core_loaded(const svc::ConfigSnapshot& in_force, std::string_view path) {
    TASTY_SEAT_BODY(BootcoreOwner);
    started_ = true;
    const std::optional<svc::BootcoreTarget> target = target_of(in_force);
    if (!target || !target->keeps_lastcore())
        return;
    const std::optional<std::string> name = svc::lastcore_name(target->kind, path);
    if (!name || read_lastcore_() == name)
        return;

    (void)card_.replace_file(
        lastcore_rel(),
        std::as_bytes(std::span<const char>{name->data(), name->size()})
    );
}

void BootcoreOwner::offer_(const svc::BootcoreTarget& target, svc::BootcoreDelay delay) {
    svc::BootcoreTarget sought = target;
    if (sought.keeps_lastcore()) {
        if (std::optional<std::string> held = read_lastcore_())
            sought.name = std::move(*held);
    }
    BootcoreOffer offer{};
    offer.target = target.kind;
    offer.delay = delay;

    const std::optional<Found> found = find_core_(sought, std::string_view{});
    if (found && found->path != kFrontEndImage && offer.path.assign(found->path)) {
        offer.armed = true;
        offer.load = xml_kind_of(found->path);
    }
    if (w_.offer)
        w_.offer->publish(offer);
}

std::optional<BootcoreOwner::Found> BootcoreOwner::find_core_(
    const svc::BootcoreTarget& sought,
    std::string_view dir
) const {
    const Ex<std::vector<svc::DirEntry>> names = w_.vfs.list_names(dir);
    if (!names)
        return std::nullopt;
    std::optional<Found> best{};
    const auto best_match = [&best]() -> std::optional<svc::BootcoreCandidate> {
        if (!best)
            return std::nullopt;
        return best->match;
    };
    for (const svc::DirEntry& e : *names) {
        std::string rel = svc::card_rel({dir, e.name});
        if (e.is_dir) {

            if (!e.name.starts_with(kCoreFolderMark) || rel.size() >= infra::kPathMax)
                continue;
            std::optional<Found> sub = find_core_(sought, rel);
            if (sub && takes(sub->match, best_match()))
                best = std::move(sub);
            if (best && best->match.exact)
                break;
            continue;
        }
        const std::optional<svc::BootcoreCandidate> c = sought.candidate(e.name);
        if (!c)
            continue;
        if (takes(*c, best_match()))
            best = Found{.match = *c, .path = std::move(rel)};
        if (c->exact)
            break;
    }
    return best;
}

std::optional<std::string> BootcoreOwner::read_lastcore_() const {
    const Ex<std::vector<std::byte>> bytes = svc::read_bounded(
        w_.vfs,
        lastcore_rel(),
        kLastcoreCap
    );
    if (!bytes)
        return std::nullopt;
    std::string text;
    for (const std::byte b : *bytes) {
        const char c = std::to_integer<char>(b);
        if (c == '\0')
            break;
        text.push_back(c);
    }
    return text;
}

}
