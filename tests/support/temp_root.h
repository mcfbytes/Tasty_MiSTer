// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdlib.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace mister::testing {

inline std::string temp_base() {
    std::error_code ec;
    std::string base = std::filesystem::temp_directory_path(ec).string();
    return ec || base.empty() ? std::string("/tmp") : base;
}

namespace detail {
[[nodiscard]] inline bool put_raw(const std::string& path, const char* data, std::size_t n) {
    std::error_code ec;
    const std::filesystem::path p{path};
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
        if (ec)
            return false;
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out)
        return false;
    out.write(data, static_cast<std::streamsize>(n));
    out.close();
    return out.good();
}
}

[[nodiscard]] inline bool put_at(const std::string& path, std::string_view body) {
    return detail::put_raw(path, body.data(), body.size());
}

[[nodiscard]] inline bool put_at(const std::string& path, std::span<const std::byte> body) {
    return detail::put_raw(path, reinterpret_cast<const char*>(body.data()), body.size());
}

[[nodiscard]] inline bool put_at(const std::string& path, std::span<const std::uint8_t> body) {
    return detail::put_raw(path, reinterpret_cast<const char*>(body.data()), body.size());
}

[[nodiscard]] inline std::string slurp_at(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return {};
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

[[nodiscard]] inline bool mount_stand_in_drive(const std::string& media) {
    std::error_code ec;
    std::filesystem::create_directories(media, ec);
    if (ec)
        return false;
    std::filesystem::create_directory_symlink("/proc", media + "/usb0", ec);
    return !ec;
}

class TempRoot {
public:
    explicit TempRoot(std::string_view stem) {
        base_ = temp_base();
        std::string tmpl = base_ + "/" + std::string(stem) + "_XXXXXX";
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back('\0');
        const char* made = ::mkdtemp(buf.data());
        if (made != nullptr)
            path_ = made;
    }

    ~TempRoot() noexcept { drop_(); }

    TempRoot(const TempRoot&) = delete;
    TempRoot& operator=(const TempRoot&) = delete;

    TempRoot(TempRoot&& other) noexcept
        : base_(std::move(other.base_)),
          path_(std::move(other.path_)) {
        other.path_.clear();
    }

    TempRoot& operator=(TempRoot&& other) noexcept {
        if (this != &other) {
            drop_();
            base_ = std::move(other.base_);
            path_ = std::move(other.path_);
            other.path_.clear();
        }
        return *this;
    }

    bool ok() const noexcept { return !path_.empty(); }

    const std::string& path() const noexcept { return path_; }

    std::string at(std::string_view rel) const { return path_ + "/" + std::string(rel); }

    [[nodiscard]] bool put(std::string_view rel, std::string_view body) const {
        return ok() && put_at(at(rel), body);
    }

    [[nodiscard]] bool put(std::string_view rel, std::span<const std::byte> body) const {
        return ok() && put_at(at(rel), body);
    }

    [[nodiscard]] bool put(std::string_view rel, std::span<const std::uint8_t> body) const {
        return ok() && put_at(at(rel), body);
    }

    [[nodiscard]] std::string slurp(std::string_view rel) const {
        return ok() ? slurp_at(at(rel)) : std::string{};
    }

    [[nodiscard]] bool has(std::string_view rel) const {
        if (!ok())
            return false;
        std::error_code ec;
        return std::filesystem::exists(at(rel), ec);
    }

    [[nodiscard]] bool make_dir(std::string_view rel) const {
        if (!ok())
            return false;
        std::error_code ec;
        std::filesystem::create_directories(at(rel), ec);
        return !ec;
    }

    std::string release() noexcept {
        std::string kept = std::move(path_);
        path_.clear();
        return kept;
    }

private:
    void drop_() noexcept {
        if (path_.empty())
            return;
        if (under_base_()) {
            std::error_code ec;
            std::filesystem::remove_all(path_, ec);
        } else {
            std::printf("TempRoot REFUSED %s: not under %s\n", path_.c_str(), base_.c_str());
        }
        path_.clear();
    }

    bool under_base_() const noexcept {
        return path_.size() > base_.size() + 1
            && path_.compare(0, base_.size(), base_) == 0
            && path_[base_.size()] == '/'
            && path_.find("/..") == std::string::npos;
    }

    std::string base_;
    std::string path_;
};

static_assert(
    !std::is_copy_constructible_v<TempRoot> && !std::is_copy_assignable_v<TempRoot>,
    "TempRoot is move-only: a copy would remove one tree twice"
);
static_assert(
    std::is_nothrow_move_constructible_v<TempRoot> && std::is_nothrow_destructible_v<TempRoot>,
    "TempRoot must be usable in a file-scope object that dies at exit"
);

}
