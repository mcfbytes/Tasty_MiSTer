// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_manifest.h"

#include <cstdint>

#include "infra/fixed_str.h"
#include "infra/inplace_vector.h"
#include "infra/parse_int.h"
#include "infra/prelude.h"

namespace mister::boards::agilex5 {

namespace {

struct Leaf {
    infra::FixedStr<64, infra::StrFit::Reject> path;
    std::string_view text;
    bool number = false;
};

class Reader {
public:
    static constexpr std::size_t kLeaves = 32;
    static constexpr std::size_t kDepth = 4;

    explicit Reader(std::string_view s) noexcept : s_(s) {}

    [[nodiscard]] bool parse() noexcept {
        ws_();
        if (!object_(0))
            return false;
        ws_();
        return at_ == s_.size();
    }

    [[nodiscard]] const Leaf* find(std::string_view path) const noexcept {
        for (const Leaf& l : leaves_)
            if (l.path.view() == path)
                return &l;
        return nullptr;
    }

private:
    void ws_() noexcept {
        while (at_ < s_.size()
               && (s_[at_] == ' ' || s_[at_] == '\n' || s_[at_] == '\r' || s_[at_] == '\t'))
            ++at_;
    }

    [[nodiscard]] bool eat_(char c) noexcept {
        ws_();
        if (at_ >= s_.size() || s_[at_] != c)
            return false;
        ++at_;
        return true;
    }

    [[nodiscard]] std::optional<std::string_view> string_() noexcept {
        if (!eat_('"'))
            return std::nullopt;
        const std::size_t start = at_;
        while (at_ < s_.size() && s_[at_] != '"') {
            const char c = s_[at_];
            if (c == '\\' || static_cast<unsigned char>(c) < 0x20u)
                return std::nullopt;
            ++at_;
        }
        if (at_ >= s_.size())
            return std::nullopt;
        return s_.substr(start, at_++ - start);
    }

    [[nodiscard]] std::optional<std::string_view> number_() noexcept {
        ws_();
        const std::size_t start = at_;
        while (at_ < s_.size() && s_[at_] >= '0' && s_[at_] <= '9')
            ++at_;
        if (at_ == start)
            return std::nullopt;
        return s_.substr(start, at_ - start);
    }

    [[nodiscard]] bool keep_(
        std::string_view prefix,
        std::string_view key,
        std::string_view text,
        bool number
    ) noexcept {
        Leaf* const slot = leaves_.try_push_back(Leaf{});
        if (slot == nullptr)
            return false;
        Leaf& l = *slot;
        if (!l.path.assign(prefix)
            || (!prefix.empty() && !l.path.append("."))
            || !l.path.append(key))
            return false;
        l.text = text;
        l.number = number;
        return true;
    }

    [[nodiscard]] bool array_() noexcept {
        if (!eat_('['))
            return false;
        ws_();
        if (at_ < s_.size() && s_[at_] == ']')
            return eat_(']');
        do {
            if (!string_())
                return false;
        } while (eat_(','));
        return eat_(']');
    }

    [[nodiscard]] bool object_(std::size_t depth) noexcept {
        if (depth == kDepth || !eat_('{'))
            return false;
        const auto prefix = prefix_;
        ws_();
        if (at_ < s_.size() && s_[at_] == '}')
            return eat_('}');
        do {
            const auto key = string_();
            if (!key || !eat_(':'))
                return false;
            ws_();
            if (at_ >= s_.size())
                return false;
            const char c = s_[at_];
            if (c == '"') {
                const auto v = string_();
                if (!v || !keep_(prefix.view(), *key, *v, false))
                    return false;
            } else if (c == '{') {
                if (!prefix_.assign(prefix.view())
                    || (!prefix.view().empty() && !prefix_.append("."))
                    || !prefix_.append(*key))
                    return false;
                if (!object_(depth + 1))
                    return false;
                (void)prefix_.assign(prefix.view());
            } else if (c == '[') {
                if (!array_())
                    return false;
            } else {
                const auto v = number_();
                if (!v || !keep_(prefix.view(), *key, *v, true))
                    return false;
            }
        } while (eat_(','));
        return eat_('}');
    }

    std::string_view s_;
    std::size_t at_ = 0;
    infra::InplaceVector<Leaf, kLeaves> leaves_{};
    infra::FixedStr<64, infra::StrFit::Reject> prefix_{};
};

[[nodiscard]] std::optional<std::string_view> text_at(
    const Reader& r,
    std::string_view path
) noexcept {
    const Leaf* l = r.find(path);
    if (l == nullptr || l->number)
        return std::nullopt;
    return l->text;
}

[[nodiscard]] std::optional<std::uint64_t> number_at(
    const Reader& r,
    std::string_view path
) noexcept {
    const Leaf* l = r.find(path);
    if (l == nullptr || !l->number)
        return std::nullopt;
    return infra::parse_int<std::uint64_t>(l->text);
}

template <class Lw>
[[nodiscard]] std::optional<Lw> lw_at(const Reader& r, std::string_view path) noexcept {
    constexpr std::uint64_t kLwSpan = 0x2000'0000u;
    const auto n = number_at(r, path);
    if (!n || *n >= kLwSpan)
        return std::nullopt;
    return Lw{static_cast<std::uint32_t>(*n)};
}

}

std::optional<CoreManifest> CoreManifest::parse(std::string_view json) noexcept {
    Reader r{json};
    if (json.size() > kMaxBytes || !r.parse())
        return std::nullopt;
    if (number_at(r, "manifest") != std::optional<std::uint64_t>{1u})
        return std::nullopt;
    const auto core = text_at(r, "core");
    const auto rbf = text_at(r, "rbf_sha256");
    const auto hash = text_at(r, "base_generation.hps_io_hash");
    const auto hash_at = number_at(r, "base_generation.hps_io_hash_offset");
    const auto refclk = number_at(r, "refclk_hz");
    const auto map = number_at(r, "lw_map_generation");
    const auto shell = lw_at<hal::LwOffset>(r, "lw_map.shell");
    const auto pair = lw_at<hal::LwOffset>(r, "lw_map.pair");
    const auto window = lw_at<hal::LwOffset>(r, "lw_map.window.base");
    const auto size = lw_at<hal::LwExtent>(r, "lw_map.window.size");
    if (!core
        || !rbf
        || !hash
        || !hash_at
        || !refclk
        || !map
        || !shell
        || !pair
        || !window
        || !size
        || !text_at(r, "rbf")
        || !number_at(r, "shell_version"))
        return std::nullopt;
    constexpr std::uint64_t kMaxOffset = 0x7FFF'FFFFu;
    const auto name = hal::CoreName::of(*core);
    const auto digest = hal::RbfDigest::parse_hex(*rbf);
    const auto io = hal::HpsIoHash::parse_hex(*hash);
    const auto hz = hal::RefClockHz::of(*refclk);
    const auto gen = hal::LwMapGeneration::of(*map);
    if (!name || !digest || !io || !hz || !gen || *hash_at > kMaxOffset)
        return std::nullopt;
    return CoreManifest{
        .core = *name,
        .rbf = *digest,
        .hps_io = *io,
        .hash_at = os::SeekOffset{static_cast<std::int64_t>(*hash_at)},
        .refclk = *hz,
        .map = *gen,
        .shell = *shell,
        .pair = *pair,
        .window = *window,
        .window_size = *size
    };
}

}
