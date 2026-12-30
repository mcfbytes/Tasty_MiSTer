// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/nvram_upload.h"

#include <string_view>
#include <utility>

#include "app/config_rel.h"
#include "app/log_clock.h"
#include "app/save_upload_relay.h"
#include "cores/core.h"
#include "cores/save_home.h"
#include "cores/save_upload.h"
#include "app/log_rec.h"
#include "infra/prelude.h"
#include "proto/save_request.h"
#include "proto/link/link.h"
#include "proto/link/link_ops.h"
#include "proto/link/spi_fio_queue.h"

namespace mister::app {

bool NvramUpload::saves_drained() const noexcept {
    return saves_.drained();
}

bool NvramUpload::settle_step(proto::link::Wire& wire, bool fio_free) {
    TASTY_SEAT_BODY(NvramUpload);
    if (saves_.settled())
        return false;

    if (!fio_free && !wire.line().uploading())
        return false;
    saves_.service_rt(wire, proto::FioWordCount{proto::link::SpiFioQueue::kUnbudgeted}, fio_free);
    return true;
}

namespace {

[[nodiscard]] FixedStr<kConfigRelCap, StrFit::Reject> save_rel(
    const cores::ISaveUpload& up,
    std::string_view folder
) {
    const std::string_view name = up.save_file_name();
    switch (up.save_home()) {
        case cores::SaveHome::ConfigNvram:
            return config_rel("nvram/", name);
        case cores::SaveHome::CoreSaves: {
            auto rel = core_saves_dir(folder);
            if (rel.empty() || name.empty() || !rel.append(name))
                rel.clear();
            return rel;
        }
    }
    return {};
}

}

Ex<std::size_t> NvramUpload::write_save_upload_(cores::ISaveUpload& up, const SaveCtx& ctx) {

    if (saves_.lost() == lost_told_)
        home_ = up.save_home();
    const auto rel = save_rel(
        up,
        ctx.folder.empty() ? ctx.core->profile().name : ctx.folder.view()
    );
    if (rel.empty())
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 1});

    const std::optional<cores::mra::NvramSave> image = up.save_image();
    if (!image || !saves_.order(*image, rel.view(), up.save_shape())) {
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }
    return image->size.file_word<std::size_t>();
}

Ex<std::size_t> NvramUpload::flush_save_upload(hal::ISpiTransport& link, const SaveCtx& ctx) {
    TASTY_SEAT_BODY(NvramUpload);
    const infra::OptRef<cores::Core> current = ctx.core;
    if (!current)
        return std::size_t{0};
    if (ctx.fenced)
        return std::size_t{0};

    const auto up = current->save_upload();
    if (!up)
        return std::size_t{0};
    if (!vfs_) {
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    }
    if (up->save_file_name().empty()) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }
    proto::link::Link probe{link};
    proto::link::LinkOps ops{probe};
    auto req = ops.read_save_request();
    if (!req)
        return std::unexpected(req.error());
    if (!req->requested())
        return std::size_t{0};

    auto ordered = write_save_upload_(*up, ctx);
    if (!ordered)
        ask_refused_ = true;
    return ordered;
}

std::optional<InfoId> NvramUpload::take_lost_notice() noexcept {
    TASTY_SEAT_BODY(NvramUpload);
    const bool refused = std::exchange(ask_refused_, false);
    const infra::Tally lost = saves_.lost();
    if (lost == lost_told_ && !refused)
        return std::nullopt;
    lost_told_ = lost;
    switch (home_) {
        case cores::SaveHome::CoreSaves:
            return InfoId::CartSaveFailed;
        case cores::SaveHome::ConfigNvram:
            return InfoId::SaveFailed;
    }
    return std::nullopt;
}

bool NvramUpload::save_upload_counted(const SaveCtx& ctx) noexcept {
    TASTY_SEAT_BODY(NvramUpload);
    auto s = save_upload_now(ctx);
    if (!s) {
        tally_.save_upload_errors.add();
        log_lane_.push(LogRec::Refusal{s.error().code, s.error().site}, log_stamp(log_now()));
        return false;
    }
    return true;
}

Ex<std::size_t> NvramUpload::save_upload_now(const SaveCtx& ctx) {
    TASTY_SEAT_BODY(NvramUpload);
    const infra::OptRef<cores::Core> current = ctx.core;
    if (!current)
        return std::size_t{0};
    if (ctx.fenced)
        return std::size_t{0};
    const auto up = current->save_upload();
    if (!up || !up->saved_with_settings())
        return std::size_t{0};
    if (!vfs_)
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    if (up->save_file_name().empty()) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    }

    auto ordered = write_save_upload_(*up, ctx);
    if (!ordered)
        ask_refused_ = true;
    return ordered;
}

}
