// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/capture/deflate_stream.h"

#include <zlib.h>

#include <cstdint>
#include <new>
#include <utility>

#include "infra/byte_view.h"
#include "infra/prelude.h"

namespace mister::app::capture {

class DeflateStream::Stream {
public:
    Stream() noexcept = default;

    ~Stream() { ::deflateEnd(&z); }

    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;

    z_stream z{};
};

DeflateStream::DeflateStream() noexcept = default;
DeflateStream::~DeflateStream() = default;

bool DeflateStream::open() noexcept {
    close();
    std::unique_ptr<Stream> fresh{new (std::nothrow) Stream};
    if (fresh == nullptr || deflateInit(&fresh->z, Z_BEST_SPEED) != Z_OK)
        return false;
    stream_ = std::move(fresh);
    return true;
}

void DeflateStream::close() noexcept {
    stream_.reset();
}

bool DeflateStream::reset() noexcept {
    return stream_ != nullptr && ::deflateReset(&stream_->z) == Z_OK;
}

std::span<const std::byte> DeflateStream::flush(
    std::span<const std::byte> in,
    std::span<std::byte> out
) noexcept {
    constexpr std::size_t kInt31Max = 0x7FFF'FFFFu;
    if (stream_ == nullptr || out.size() > kInt31Max || in.size() > kInt31Max)
        return {};
    z_stream& z = stream_->z;
    z.next_in = const_cast<Bytef*>(infra::byte_cast<const std::uint8_t>(in).data());
    z.avail_in = static_cast<uInt>(in.size());
    z.next_out = infra::byte_cast<std::uint8_t>(out).data();
    z.avail_out = static_cast<uInt>(out.size());

    if (::deflate(&z, Z_SYNC_FLUSH) != Z_OK || z.avail_in != 0 || z.avail_out == 0)
        return {};
    return out.first(out.size() - z.avail_out);
}

}
