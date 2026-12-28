// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/probe_ops.h"

#include <array>

#include "infra/prelude.h"
#include "svc/video/filter_resend.h"
#include "svc/video/filter_store.h"
#include "svc/video/geometry_gate.h"
#include "svc/video/scaling_words.h"
#include "video_service_detail.h"

namespace mister::svc::video {

Ex<hal::LinkWord> ProbeOps::emit_filter_mode(ScalerSlotMode mode) {
    auto op = link_.command(proto::UioOp::SetFltNum);
    if (!op)
        return std::unexpected(op.error());

    if (*op == hal::LinkWord{}) {
        link_.close();
        return hal::LinkWord{};
    }

    if (auto r = mode.write_to(link_); !r) {
        return std::unexpected(r.error());
    }
    link_.close();
    return *op;
}

Ex<void> ShadowMaskWord::write_to(proto::link::Link& link) const {
    return link.word(hal::LinkWord{static_cast<std::uint16_t>(v)});
}

Ex<hal::LinkWord> ProbeOps::emit_shadow_mask(ShadowMaskWord flag) {
    auto op = link_.command(proto::UioOp::ShadowMask);
    if (!op)
        return std::unexpected(op.error());

    if (*op == hal::LinkWord{}) {
        link_.close();
        return hal::LinkWord{};
    }
    if (auto r = flag.write_to(link_); !r) {
        return std::unexpected(r.error());
    }

    if (auto r = link_.word(hal::LinkWord{}); !r) {
        return std::unexpected(r.error());
    }
    link_.close();
    return *op;
}

Ex<hal::LinkWord> ProbeOps::emit_hdmi_int_probe() {
    auto op = link_.command(proto::UioOp::HdmiInt);
    if (!op)
        return std::unexpected(op.error());
    link_.close();
    return *op;
}

Ex<hal::LinkWord> ProbeOps::emit_gamma_probe() {
    auto op = link_.command(proto::UioOp::SetGamma);
    if (!op)
        return std::unexpected(op.error());
    link_.close();
    return *op;
}

Ex<void> ProbeOps::emit_table_chunk(TableOp op, std::span<const hal::LinkWord> words) {
    if (!table_admits(op, words))
        return err(Errc::slot_range, ERR_SITE());
    const TableOpRow& row = kTableOps[infra::ordinal(op)];
    const auto beat = link_.command(row.opcode);
    if (!beat)
        return std::unexpected(beat.error());

    if (row.gate == TableGate::ReplyNonZero && *beat == hal::LinkWord{}) {
        link_.close();
        return {};
    }
    for (const hal::LinkWord w : words) {
        if (auto r = link_.word(w); !r) {
            link_.close();
            return r;
        }
    }
    link_.close();
    return {};
}

Ex<PlaceReport> ProbeOps::read_place_report() {
    PlaceReport out{};
    if (auto op = link_.command(proto::UioOp::GetVmode); !op)
        return std::unexpected(op.error());
    for (hal::LinkWord& w : out.w) {
        const auto r = link_.read();
        if (!r) {
            link_.close();
            return std::unexpected(r.error());
        }
        w = *r;
    }
    link_.close();
    return out;
}

Ex<GeometryResult> ProbeOps::sample_video_geometry(
    bool force,
    const GeometryGate& gate,
    IFilterResend& filters
) {
    const auto vres = read_vres_(gate, force);
    if (!vres)
        return std::unexpected(vres.error());
    const auto fb = read_fb_par_(gate, force, vres->res_changed, vres->sample);
    if (!fb)
        return std::unexpected(fb.error());
    const bool changed = vres->vi_seen && (vres->res_changed || fb->fb_changed);

    const auto yc = send_yc_(force || changed, gate.policy.yc);
    if (!yc)
        return std::unexpected(yc.error());
    const bool resend = changed && !gate.policy.front_end;
    const auto flt = send_vfilter_(gate, resend, filters, fb->sample);
    if (!flt)
        return std::unexpected(flt.error());
    if (resend && !flt->tail_deferred) {
        if (auto r = send_scaling_(gate.policy, flt->sample); !r)
            return std::unexpected(r.error());
    }

    GeometryResult out{};
    out.gate = gate;
    out.gate.last_res = vres->res;
    out.gate.last_fb_crc = fb->crc;
    out.gate.last_flt_flags = flt->flags;
    out.gate.vi_seen = vres->vi_seen;
    out.gate.last = flt->sample;
    out.pass.sample = flt->sample;
    out.pass.res_changed = vres->res_changed;
    out.pass.fb_changed = fb->fb_changed;
    out.pass.changed = changed;
    out.pass.resent = flt->resent;
    out.pass.yc_sent = *yc;
    link_.close();
    return out;
}

Ex<ProbeOps::VresStep> ProbeOps::read_vres_(const GeometryGate& gate, bool force) {
    VresStep out{};
    out.vi_seen = gate.vi_seen;
    out.sample = gate.last;
    if (auto op = link_.command(proto::UioOp::GetVres); !op) {
        return std::unexpected(op.error());
    }
    auto res = link_.read();
    if (!res)
        return std::unexpected(res.error());
    out.res = ResWord::of(*res);
    out.res_changed = (out.res != gate.last_res);
    out.sample.res = out.res;
    if (!out.res_changed && !force)
        return out;
    if (out.res_changed)
        out.vi_seen = true;
    std::array<hal::LinkWord, VideoSample::kVresRunWords> run{};
    for (hal::LinkWord& w : run) {
        auto r = link_.read();
        if (!r)
            return std::unexpected(r.error());
        w = *r;
    }
    out.sample = out.sample.with_vres_run(run);
    return out;
}

Ex<ProbeOps::FbParStep> ProbeOps::read_fb_par_(
    const GeometryGate& gate,
    bool force,
    bool res_changed,
    const VideoSample& base
) {
    FbParStep out{};
    out.sample = base;
    auto op = link_.command(proto::UioOp::GetFbPar);
    if (!op)
        return std::unexpected(op.error());
    out.crc = FbParCrc::of(*op);
    out.fb_changed = (out.crc != gate.last_fb_crc);
    out.sample.fb_crc = out.crc;
    if (!out.fb_changed && !force && !res_changed && !gate.policy.fb_par_every_pass)
        return out;
    std::array<hal::LinkWord, VideoSample::kFbParRunWords> run{};
    for (hal::LinkWord& w : run) {
        auto r = link_.read();
        if (!r)
            return std::unexpected(r.error());
        w = *r;
    }
    out.sample = out.sample.with_fb_par_run(run);
    out.fb_changed = out.fb_changed || !out.sample.same_fb_par(gate.last);
    return out;
}

Ex<bool> ProbeOps::send_yc_(bool needed, const YcPars& yc) {
    if (!needed)
        return false;
    if (!yc.words) {

        if (auto r = link_.command(
                proto::LinkSel::Io,
                hal::LinkWord{proto::byte(proto::UioOp::SetYcPar)}
            );
            !r) {
            return std::unexpected(r.error());
        }
        if (auto r = link_.write_byte(0x00); !r) {
            return std::unexpected(r.error());
        }
        link_.close();
        return true;
    }

    if (auto r = link_.command(proto::UioOp::SetYcPar); !r)
        return std::unexpected(r.error());
    for (const hal::LinkWord w : *yc.words) {
        if (auto r = link_.word(w); !r) {
            link_.close();
            return std::unexpected(r.error());
        }
    }
    link_.close();
    return true;
}

Ex<ProbeOps::VfilterStep> ProbeOps::send_vfilter_(
    const GeometryGate& gate,
    bool resend,
    IFilterResend& filters,
    const VideoSample& base
) {
    VfilterStep out{};
    out.flags = gate.last_flt_flags;
    out.sample = base;
    auto op = link_.command(proto::UioOp::SetFltNum);
    if (!op)
        return std::unexpected(op.error());
    const FltFlags flt = FltFlags::of(*op);
    out.sample.flt_flags = flt;
    bool gate_open = false;
    if (flt.present() && (resend || gate.last_flt_flags != flt)) {
        out.flags = flt;
        if (auto r = gate.policy.filter_mode.write_to(link_); !r) {
            return std::unexpected(r.error());
        }
        out.resent = true;
        gate_open = true;
    }

    if (gate_open)
        out.tail_deferred = filters.plan_filter_send(out.sample, resend);

    if (gate_open && !out.tail_deferred) {
        if (auto r = link_.command(proto::UioOp::SetFltCoef); !r) {
            return std::unexpected(r.error());
        }
    }
    return out;
}

Ex<void> ProbeOps::send_scaling_(const ScalingPolicy& policy, const VideoSample& sample) {
    const ScalingWords sw = scaling_words(sample, policy);

    if (auto r = link_.command(proto::UioOp::SetHeight); !r)
        return std::unexpected(r.error());
    if (auto r = link_.word(sw.height); !r)
        return std::unexpected(r.error());
    if (auto r = link_.command(proto::UioOp::SetWidth); !r)
        return std::unexpected(r.error());

    return link_.word(sw.width);
}

Ex<hal::LinkWord> ProbeOps::emit_afilter_probe() {

    auto op = link_.command(proto::UioOp::SetAfilter);
    if (!op)
        return std::unexpected(op.error());
    link_.close();
    return *op;
}

}
