// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/cmd_fifo.h"

#include <fcntl.h>

#include <cerrno>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>

#include "app/path_text.h"
#include "infra/file_mode.h"
#include "infra/prelude.h"
#include "os/file_create.h"
#include "os/write_all.h"

namespace mister::app {

static_assert(kCmdLineMax <= app::kPathMax, "a FIFO read's operand always fits PathText");

CmdFifo::CmdFifo(UniqueFd fd, std::string_view path, ICmdVerbSink& route) noexcept
    : fd_(static_cast<UniqueFd&&>(fd)),
      route_(route) {

    (void)path_.assign(path);
}

CmdFifo::CmdFifo(CmdFifo&& o) noexcept
    : fd_(static_cast<UniqueFd&&>(o.fd_)),
      path_(o.path_),
      last_bad_(o.last_bad_),
      stats_(o.stats_),
      route_(o.route_),
      routed_(o.routed_) {

    o.path_.clear();
    o.last_bad_.clear();
}

CmdFifo& CmdFifo::operator=(CmdFifo&& o) noexcept {
    if (this != &o) {
        if (fd_.valid() && !path_.empty())
            (void)os::remove_file(path_.c_str());
        fd_ = static_cast<UniqueFd&&>(o.fd_);
        path_ = o.path_;
        last_bad_ = o.last_bad_;
        stats_ = o.stats_;
        route_ = o.route_;
        routed_ = o.routed_;
        o.path_.clear();
        o.last_bad_.clear();
    }
    return *this;
}

CmdFifo::~CmdFifo() {

    if (fd_.valid() && !path_.empty())
        (void)os::remove_file(path_.c_str());
}

std::string_view CmdFifo::path() const noexcept {
    return path_.view();
}

std::string_view CmdFifo::last_unrecognised() const noexcept {
    return last_bad_.view();
}

Ex<CmdFifo> CmdFifo::open(const char* path, ICmdVerbSink& route) {
    constexpr infra::FileMode kFifoMode{0666};
    if (path == nullptr) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    const std::string_view p{path};
    if (p.empty() || p.size() >= kPathMax) {
        return std::unexpected(
            Error{Errc::bad_format, ERR_SITE(), static_cast<std::uint32_t>(p.size())}
        );
    }

    if (const auto removed = os::remove_file(path); !removed) {
        return std::unexpected(removed.error().refusal(Errc::os, ERR_SITE()));
    }

    if (const auto made = os::make_fifo(path, kFifoMode); !made) {
        return std::unexpected(made.error().refusal(Errc::os, ERR_SITE()));
    }

    constexpr os::OpenFlags kOpenFlags = os::OpenFlags::read_write().nonblocking();
    static_assert(kOpenFlags.open_word() == (O_RDWR | O_NONBLOCK | O_CLOEXEC));
    auto fd = os::open_existing(path, kOpenFlags);
    if (!fd) {
        (void)os::remove_file(path);
        return std::unexpected(fd.error().refusal(Errc::os, ERR_SITE()));
    }
    return CmdFifo{std::move(*fd), p, route};
}

Ex<unsigned> CmdFifo::service() {

    struct PublishOnExit {
        CmdFifo* self;

        ~PublishOnExit() { self->cell_.publish(self->stats_); }
    } publish_on_exit{this};

    if (!fd_.valid()) {
        return std::unexpected(Error{Errc::os, ERR_SITE(), EBADF});
    }

    char buf[kCmdLineMax];
    const auto got = os::read_some(fd_, std::as_writable_bytes(std::span(buf, sizeof(buf) - 1)));

    if (!got)
        return std::unexpected(got.error().os_errno().refusal(Errc::os, ERR_SITE()));

    if (!got->has_value())
        return 0u;
    const std::size_t len = (*got)->size();
    if (len == 0)
        return 0u;
    stats_.reads.add();

    std::string_view rest{buf, len};
    unsigned routed = 0;

    while (!rest.empty()) {
        const std::size_t nl = rest.find('\n');
        const std::string_view line = (nl == std::string_view::npos) ? rest : rest.substr(0, nl);
        rest = (nl == std::string_view::npos) ? std::string_view{} : rest.substr(nl + 1);

        if (line.empty())
            continue;
        stats_.lines.add();

        switch (deliver_cmd_line(line, route_.get())) {
            case CmdLineOutcome::Routed:
                routed_.add();
                ++routed;
                break;
            case CmdLineOutcome::Unrouted:
                stats_.unrouted.add();
                break;
            case CmdLineOutcome::Unrecognised:

                stats_.unrecognised.add();
                (void)last_bad_.assign(line);
                break;
        }
    }
    return routed;
}

}
