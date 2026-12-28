// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

#include "cores/host_file_sandbox.h"
#include "cores/mailbox_req_id.h"
#include "cores/mailbox_window.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/run.h"
#include "infra/seat.h"
#include "svc/vfs.h"

namespace mister::cores {

template <class P>
concept HostFileProtocol = std::move_constructible<P>
    && requires(P& protocol,
                std::span<const std::byte> request,
                std::span<std::byte> reply_out,
                typename P::Request& asked,
                const typename P::Reply& answered,
                HostFileSandbox& sandbox,
                MailboxWindow& window) {
           { P::kDataOffset } -> std::convertible_to<std::size_t>;
           { P::kDataLength } -> std::convertible_to<std::size_t>;
           { protocol.decode(request) } -> std::same_as<Ex<typename P::Request>>;
           { protocol.serve(asked, sandbox, window) } -> std::same_as<Ex<typename P::Reply>>;
           { protocol.encode(answered, reply_out) } -> std::same_as<infra::ByteCount>;
       };

template <HostFileProtocol Protocol>
class HostFileServer {
    TASTY_SEAT_RESIDENT(Io);

public:
    HostFileServer(const svc::Vfs& vfs, std::string_view share_root, Protocol protocol = {})
        : sandbox_(vfs, share_root),
          protocol_(std::move(protocol)) {}

    struct MailboxLoan {
        std::span<std::byte> reply{};
        std::span<std::byte> data_page{};
    };

    struct MailboxOutcome {
        bool served = false;
        infra::ByteCount reply_len{};
    };

    [[nodiscard]] Ex<MailboxOutcome> on_mailbox_edge(
        MailboxReqId req_id,
        std::span<const std::byte> request,
        MailboxLoan lent
    ) {
        if (req_id == last_req_id_) {
            return MailboxOutcome{};
        }
        auto window = window_of_(lent.data_page);
        if (!window)
            return std::unexpected(window.error());
        auto req = protocol_.decode(request);
        if (!req)
            return std::unexpected(req.error());
        auto rep = protocol_.serve(*req, sandbox_, *window);
        if (!rep)
            return std::unexpected(rep.error());
        const infra::ByteCount length = protocol_.encode(*rep, lent.reply);
        last_req_id_ = req_id;
        return MailboxOutcome{true, length};
    }

    struct Answer {
        typename Protocol::Reply reply;
        infra::ByteCount length{};
    };

    [[nodiscard]] Ex<Answer> serve_page(
        std::span<std::byte> page,
        infra::affine::Run<infra::ByteOffset> packet
    ) {
        if (!packet.fits_in(infra::ByteCount{page.size()}))
            return page_refused(mailbox_len(page.size()));

        auto req = protocol_.decode(packet.slice_of(std::span<const std::byte>{page}));
        if (!req)
            return std::unexpected(req.error());
        auto window = window_of_(page);
        if (!window)
            return std::unexpected(window.error());
        auto rep = protocol_.serve(*req, sandbox_, *window);
        if (!rep)
            return std::unexpected(rep.error());
        const infra::ByteCount length = protocol_.encode(*rep, packet.slice_of(page));
        return Answer{.reply = std::move(*rep), .length = length};
    }

    HostFileSandbox& sandbox() noexcept { return sandbox_; }

    Protocol& protocol() noexcept { return protocol_; }

private:
    static constexpr MailboxSpan kDataWindow{
        .off = {Protocol::kDataOffset},
        .len = {Protocol::kDataLength}
    };

    [[nodiscard]] static Ex<MailboxWindow> window_of_(std::span<std::byte> page) {
        if constexpr (Protocol::kDataLength == 0u) {
            return MailboxWindow{};
        } else {
            const MailboxLen page_len = mailbox_len(page.size());
            if (!kDataWindow.fits(page_len))
                return page_refused(page_len);
            return MailboxWindow{kDataWindow.of(page)};
        }
    }

    HostFileSandbox sandbox_;
    Protocol protocol_;
    MailboxReqId last_req_id_{};
};

}
