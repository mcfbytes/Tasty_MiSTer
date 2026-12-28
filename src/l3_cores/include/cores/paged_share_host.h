// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <span>
#include <string_view>

#include "cores/host_file_server.h"
#include "cores/mailbox_req_id.h"
#include "cores/mailbox_types.h"
#include "cores/share_host.h"
#include "cores/share_page.h"
#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/vfs.h"

namespace mister::cores {

template <class R, class P>
concept SharePageRule = requires(
    MailboxWord first,
    std::span<const std::byte> packet,
    const typename HostFileServer<P>::Answer& answer
) {
    { R::Word::of(first) } -> std::same_as<typename R::Word>;
    { R::kPageBytes } -> std::convertible_to<infra::ByteCount>;
    { R::kPacket } -> std::convertible_to<SharePageRun>;
    { R::kHead } -> std::convertible_to<SharePageRun>;
    { R::kRootAtBind } -> std::convertible_to<bool>;
    { R::rest_of(packet) } -> std::same_as<SharePageRun>;
    { std::span<const SharePageRun>{R::answer_of(answer)} };
};

template <HostFileProtocol P, class Rule>
    requires SharePageRule<Rule, P>
class PagedShareHost final : public IShareHost {
    TASTY_SEAT_RESIDENT(Io);

public:
    struct Tally {
        infra::Tally served{};
        infra::Tally partial{};
        infra::Tally refused{};
    };

    PagedShareHost(const svc::Vfs& vfs, std::string_view share_root) : server_(vfs, share_root) {}

    [[nodiscard]] Ex<void> bind(const ISharePage& page) override {
        TASTY_SEAT_BODY(PagedShareHost);
        if (page.size() < Rule::kPageBytes)
            return page_refused(mailbox_len(page.size()));

        if constexpr (Rule::kRootAtBind)
            (void)server_.sandbox().make_root();

        seen_ = Rule::Word::of(page.request_word()).req_id();
        return {};
    }

    void reset() noexcept override {
        TASTY_SEAT_BODY(PagedShareHost);
        server_.protocol().reset();
    }

    void serve(ISharePage& page) noexcept override {
        TASTY_SEAT_BODY(PagedShareHost);
        const typename Rule::Word word = Rule::Word::of(page.request_word());
        if (word.req_id() == seen_)
            return;
        seen_ = word.req_id();
        if (!word.whole()) {
            tally_.partial.add();
            return;
        }
        copy_.fill(std::byte{0});
        fill_(page, Rule::kHead);
        fill_(page, Rule::rest_of(Rule::kPacket.slice_of(std::span<const std::byte>{copy_})));
        const auto answer = server_.serve_page(copy_, Rule::kPacket);
        if (!answer) {
            tally_.refused.add();
            return;
        }
        for (const SharePageRun& run : Rule::answer_of(*answer))
            if (!run.len.empty())
                page.write(run.start, run.slice_of(std::span<const std::byte>{copy_}));
        tally_.served.add();
        page.acknowledge(word.req_id());
    }

    [[nodiscard]] const Tally& tally() const noexcept { return tally_; }

private:
    void fill_(const ISharePage& page, SharePageRun run) noexcept {
        if (!run.len.empty())
            page.read(run.start, run.slice_of(std::span<std::byte>{copy_}));
    }

    HostFileServer<P> server_;

    alignas(64) std::array<std::byte, Rule::kPageBytes.size()> copy_{};
    MailboxReqId seen_{};
    Tally tally_{};
};

}
