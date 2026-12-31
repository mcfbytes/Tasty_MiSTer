// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/rbf_resolve.h"

#include <algorithm>
#include <optional>

#include "infra/ascii.h"
#include "infra/prelude.h"
#include "svc/vfs.h"

namespace mister::app {

namespace {

constexpr std::string_view kRbf = ".rbf";
constexpr std::string_view kDateShape = "YYYYMMDD";

constexpr std::string_view kDateTag = "_20";
constexpr std::string_view kDateTail = "YYMMDD";

[[nodiscard]] bool names_rbf(std::string_view name) noexcept {
    return name.size() > kRbf.size() && infra::iends_with(name, kRbf);
}

[[nodiscard]] constexpr bool is_digit(char c) noexcept {
    return c >= '0' && c <= '9';
}

[[nodiscard]] bool is_own_tail(std::string_view tail) noexcept {
    if (tail.empty())
        return true;
    if (!tail.starts_with('_'))
        return false;
    tail.remove_prefix(1);
    if (tail.size() == kDateShape.size() + 1
        && infra::ascii_alnum(tail.back())
        && !is_digit(tail.back()))
        tail.remove_suffix(1);
    return tail.size() == kDateShape.size() && std::ranges::all_of(tail, is_digit);
}

}

RbfStem RbfStem::of(std::string_view file_name) noexcept {
    std::string_view name = file_name;
    if (names_rbf(name))
        name.remove_suffix(kRbf.size());
    const std::size_t p = name.find(kDateTag);
    const bool dated = p != std::string_view::npos
        && name.size() - p - kDateTag.size() >= kDateTail.size();
    return RbfStem{dated ? name.substr(0, p) : name};
}

std::optional<RbfStem::BuildRank> RbfStem::rank(std::string_view file_name) const noexcept {
    if (!names_rbf(file_name))
        return std::nullopt;
    if (file_name.size() <= text.size())
        return std::nullopt;
    if (!infra::ieq(file_name.substr(0, text.size()), text))
        return std::nullopt;
    std::string_view tail = file_name.substr(text.size());
    if (!tail.starts_with('.') && !tail.starts_with('_'))
        return std::nullopt;
    tail.remove_suffix(kRbf.size());
    return BuildRank{.own = is_own_tail(tail), .name = file_name};
}

[[nodiscard]] Ex<std::string> resolve_rbf_name(
    const svc::Vfs& vfs,
    std::string_view dir,
    std::string_view want,
    bool arcade
) {

    const bool whole = !arcade && names_rbf(want);
    const RbfStem stem = whole ? RbfStem::of(want) : RbfStem{want};
    if (stem.text.empty()) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }

    svc::ScanFilter filter{};
    filter.extensions = {};
    filter.directories = true;
    filter.files = true;
    filter.zip_as_directory = false;
    auto entries = vfs.scan(dir, filter);
    if (!entries)
        return std::unexpected(entries.error());

    std::string long_stem{arcade ? "Arcade-" : ""};
    long_stem.append(stem.text);

    std::optional<RbfStem::BuildRank> best;
    for (const svc::DirEntry& e : *entries) {
        if (e.is_dir)
            continue;
        if (e.is_zip_member)
            continue;
        const std::string_view name = e.name;
        if (whole && infra::ieq(name, want))
            return std::string(name);
        for (const RbfStem spelling : {stem, RbfStem{long_stem}}) {

            const std::optional<RbfStem::BuildRank> rank = spelling.rank(name);
            if (best < rank)
                best = rank;
        }
    }
    if (!best) {
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    }
    return std::string(best->name);
}

}
