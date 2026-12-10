// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/bootcore_match.h"

#include <array>
#include <charconv>
#include <cstddef>
#include <system_error>

#include "infra/ascii.h"
#include "infra/path_parts.h"

namespace mister::svc {

namespace {

constexpr std::string_view kLastcoreWord = "lastcore";
constexpr std::string_view kLastExactCoreWord = "lastexactcore";
constexpr std::string_view kCoreNameWord = "corename";
constexpr std::string_view kExactCoreNameWord = "exactcorename";

constexpr std::string_view kRbf = ".rbf";

constexpr std::array<std::string_view, 3> kExactEndings{kRbf, ".mra", ".mgl"};

constexpr std::array<std::string_view, 2> kXmlEndings{".mra", ".mgl"};

constexpr char kDateMark = '_';
constexpr std::string_view kDateShape = "YYYYMMDD";

[[nodiscard]] bool is_exact_ending(std::string_view ending) noexcept {
    for (const std::string_view e : kExactEndings)
        if (ending == e)
            return true;
    return false;
}

[[nodiscard]] bool is_xml_name(std::string_view path) noexcept {
    for (const std::string_view e : kXmlEndings)
        if (path.size() > e.size() && infra::iends_with(path, e))
            return true;
    return false;
}

[[nodiscard]] std::optional<std::string_view> core_name_of(std::string_view path) noexcept {
    if (infra::suffix_from_last_dot(path) != kRbf)
        return std::nullopt;
    std::string_view name = infra::basename(infra::cut_at_last_dot(path));
    if (const std::size_t mark = name.rfind(kDateMark); mark != std::string_view::npos)
        name = name.substr(0, mark);
    return name;
}

}

std::string_view bootcore_kind_word(BootcoreKind kind) noexcept {
    switch (kind) {
        case BootcoreKind::LastCore:
            return kLastcoreWord;
        case BootcoreKind::LastExactCore:
            return kLastExactCoreWord;
        case BootcoreKind::CoreName:
            return kCoreNameWord;
        case BootcoreKind::ExactCoreName:
            return kExactCoreNameWord;
    }
    return kCoreNameWord;
}

std::optional<BootcoreTarget> BootcoreTarget::of(std::string_view ini) {
    if (ini.empty())
        return std::nullopt;
    BootcoreTarget t{};
    t.name = std::string{ini};
    if (ini == kLastcoreWord) {
        t.kind = BootcoreKind::LastCore;
    } else if (ini == kLastExactCoreWord) {
        t.kind = BootcoreKind::LastExactCore;
    } else {
        const bool exact = is_exact_ending(infra::suffix_from_last_dot(ini));
        t.kind = exact ? BootcoreKind::ExactCoreName : BootcoreKind::CoreName;
    }
    return t;
}

std::optional<BootcoreCandidate> BootcoreTarget::candidate(std::string_view file) const noexcept {
    const std::string_view core = name;
    if (file == core)
        return BootcoreCandidate{.exact = true};
    if (file.size() != core.size() + 1 + kDateShape.size() + kRbf.size())
        return std::nullopt;
    if (!file.starts_with(core) || file[core.size()] != kDateMark || !file.ends_with(kRbf))
        return std::nullopt;
    const std::optional<ReleaseDate> date = ReleaseDate::of_digits(
        file.substr(core.size() + 1, kDateShape.size())
    );
    if (!date)
        return std::nullopt;
    return BootcoreCandidate{.exact = false, .date = *date};
}

std::optional<ReleaseDate> ReleaseDate::of_digits(std::string_view digits) noexcept {
    if (digits.empty())
        return std::nullopt;
    ReleaseDate date{};
    const char* const end = digits.data() + digits.size();
    const auto [stop, ec] = std::from_chars(digits.data(), end, date.v);
    if (ec != std::errc{} || stop != end)
        return std::nullopt;
    return date;
}

std::optional<std::string> lastcore_name(BootcoreKind kind, std::string_view path) {
    const BootcoreTarget target{.kind = kind};
    if (!target.keeps_lastcore() || path.empty())
        return std::nullopt;
    if (kind == BootcoreKind::LastExactCore || is_xml_name(path))
        return std::string{infra::basename(path)};
    const std::optional<std::string_view> name = core_name_of(path);
    if (!name)
        return std::nullopt;
    return std::string{*name};
}

std::string_view bootcore_shown_name(std::string_view path) noexcept {
    const std::optional<std::string_view> leaf = infra::leaf_in_dir(path);
    if (!leaf)
        return path;
    if (!is_exact_ending(infra::extension(*leaf)))
        return *leaf;
    return infra::stem(*leaf);
}

}
