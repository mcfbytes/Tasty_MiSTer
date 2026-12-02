// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <type_traits>
#include <vector>

#include "hal/core_capabilities.h"
#include "hal/core_signals.h"
#include "hal/pin_sample_source.h"
#include "hal/spi_transport.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "wire_log.h"

namespace mister::testing {

class RecordingTransport : public hal::ISpiTransport,
                           public hal::ICoreSignals,
                           public hal::IPinSampleSource {
public:
    struct Txn {
        hal::ChipSelect cs = hal::ChipSelect::None;
        std::vector<std::uint16_t> words;
    };

    using Burst = Txn;

    struct BurstHook {
        virtual ~BurstHook() = default;
        virtual void on_transfer(unsigned n) = 0;
    };

    WireLog log;
    std::deque<std::uint16_t> replies;
    hal::LinkWord idle_reply{0};
    hal::CoreTypeByte identity{0xA4};
    hal::CoreCapabilities caps{};
    hal::Width fio_width = hal::Width::Byte;
    hal::IoVersion io_ver{};
    bool record_blocks = false;
    std::vector<std::vector<std::uint8_t>> blocks;

    std::vector<Txn> bursts;
    std::size_t selects = 0;
    std::size_t deselects = 0;
    std::size_t transfers = 0;
    std::size_t unacked_beats = 0;
    std::size_t block_calls = 0;
    std::size_t nested_selects = 0;
    std::size_t unpaired_deselects = 0;
    std::size_t unpaired_transfers = 0;

    std::size_t identify_calls = 0;
    std::size_t gpo_clears = 0;
    std::size_t reset_asserts = 0;
    std::size_t reset_releases = 0;

    std::uint16_t button_level = 0;

    RecordingTransport() = default;

    explicit RecordingTransport(std::nullptr_t) {}

    template <typename Inner>
    explicit RecordingTransport(Inner* inner) {
        if constexpr (std::is_base_of_v<hal::ISpiTransport, Inner>)
            inner_ = inner;
        if constexpr (std::is_base_of_v<hal::ICoreSignals, Inner>)
            inner_sig_ = inner;
        if constexpr (std::is_base_of_v<hal::IPinSampleSource, Inner>)
            inner_samples_ = inner;
    }

    void fail_after(std::size_t transfers_from_now, Errc code = Errc::spi_timeout) {
        fail_after_at_ = transfers_from_now + 1;
        fail_code_ = code;
        fail_armed_ = true;
        transfers = 0;
    }

    void fail_transfer_at(unsigned n) noexcept { fail_at_ = n; }

    void hook_transfer_at(unsigned n, BurstHook* hook) noexcept {
        hook_at_ = n;
        hook_ = hook;
    }

    void reset_counts() noexcept { transfers = 0; }

    [[nodiscard]] bool pairing_ok() const noexcept {
        return nested_selects == 0 && unpaired_deselects == 0 && unpaired_transfers == 0;
    }

    void reset() {
        log.clear();
        bursts.clear();
        blocks.clear();
        open_ = false;
        selects = deselects = transfers = unacked_beats = block_calls = 0;
        nested_selects = unpaired_deselects = unpaired_transfers = 0;
    }

    void clear() { reset(); }

    void select(hal::ChipSelect cs) override {
        ++selects;
        if (open_)
            ++nested_selects;
        log.select(cs);
        bursts.push_back(Txn{cs, {}});
        open_ = true;
        if (inner_ != nullptr)
            inner_->select(cs);
    }

    void deselect() override {
        ++deselects;
        if (!open_)
            ++unpaired_deselects;
        log.deselect();
        open_ = false;
        if (inner_ != nullptr)
            inner_->deselect();
    }

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"

    [[nodiscard]] Ex<hal::LinkWord> transfer(hal::LinkWord out) override {
        ++transfers;
        if (open_ && !bursts.empty()) {
            bursts.back().words.push_back(out.v);
        } else {
            ++unpaired_transfers;
        }
        if (hook_at_ != 0 && transfers == hook_at_ && hook_ != nullptr) {
            BurstHook* const hook = hook_;
            hook_ = nullptr;
            hook->on_transfer(static_cast<unsigned>(transfers));
        }
        if (fail_armed_ && transfers == fail_after_at_) {
            fail_armed_ = false;
            log.word(WireKind::Word, out, std::nullopt);
            return std::unexpected(Error{fail_code_, ERR_SITE(), out.v});
        }
        if (fail_at_ != 0 && transfers == fail_at_) {
            log.word(WireKind::Word, out, std::nullopt);
            return std::unexpected(Error{Errc::spi_timeout, ERR_SITE(), out.v});
        }
        if (inner_ != nullptr) {
            const Ex<hal::LinkWord> reply = inner_->transfer(out);
            if (reply.has_value()) {
                log.word(WireKind::Word, out, *reply);
            } else {
                log.word(WireKind::Word, out, std::nullopt);
            }
            return reply;
        }
        const hal::LinkWord reply = answer(out);
        log.word(WireKind::Word, out, reply);
        return reply;
    }

#pragma GCC diagnostic pop

    [[nodiscard]] hal::Width width() const noexcept override {
        return inner_ != nullptr ? inner_->width() : fio_width;
    }

    [[nodiscard]] hal::IoVersion io_version() const noexcept override {
        return inner_ != nullptr ? inner_->io_version() : io_ver;
    }

    [[nodiscard]] Ex<void> block_write(std::span<const std::uint8_t> data) override {
        blocks.emplace_back(data.begin(), data.end());
        ++block_calls;
        unacked_beats += data.size();
        if (open_ && !bursts.empty()) {
            for (const std::uint8_t b : data)
                bursts.back().words.push_back(b);
        }
        if (record_blocks) {
            const WireKind kind = fio_width == hal::Width::Word ? WireKind::Fast : WireKind::Blk;
            for (std::size_t i = 0; i < data.size(); i += 2) {
                const auto lo = static_cast<std::uint16_t>(data[i]);
                const auto hi = static_cast<std::uint16_t>(i + 1 < data.size() ? data[i + 1] : 0);
                const auto word = static_cast<std::uint16_t>(lo | (hi << 8));
                log.word(kind, hal::LinkWord{word}, std::nullopt);
            }
        }
        if (inner_ != nullptr)
            return inner_->block_write(data);
        return {};
    }

    [[nodiscard]] Ex<void> block_read(std::span<std::uint8_t> data) override {
        ++block_calls;
        if (inner_ != nullptr)
            return inner_->block_read(data);
        return {};
    }

    [[nodiscard]] Ex<void> post(hal::LinkWord out) override {

        if (inner_ != nullptr) {
            return transfer(out).transform([](hal::LinkWord) noexcept {});
        }
        if (open_ && !bursts.empty())
            bursts.back().words.push_back(out.v);
        log.word(WireKind::Post, out, answer(out));
        return {};
    }

    [[nodiscard]] hal::PinSample sample() const noexcept override {
        return hal::PinSample{
            .ready = inner_samples_ != nullptr ? inner_samples_->sample().ready : true,
            .buttons = hal::ButtonMask{button_level},
            .hdmi = false,
        };
    }

    [[nodiscard]] Ex<hal::CoreTypeByte> identify() override {
        ++identify_calls;
        if (inner_sig_ != nullptr)
            return inner_sig_->identify();
        return identity;
    }

    hal::CoreCapabilities latch_capabilities() override {
        return inner_sig_ != nullptr ? inner_sig_->latch_capabilities() : caps;
    }

    void set_core_reset(bool asserted) override {
        if (asserted) {
            ++reset_asserts;
        } else {
            ++reset_releases;
        }
        if (inner_sig_ != nullptr)
            inner_sig_->set_core_reset(asserted);
    }

    void clear_signals() override {
        ++gpo_clears;
        if (inner_sig_ != nullptr)
            inner_sig_->clear_signals();
    }

    [[nodiscard]] const std::vector<Txn>& txns() const { return bursts; }

    [[nodiscard]] std::vector<std::vector<std::uint16_t>> payloads(
        hal::ChipSelect cs,
        std::uint16_t opcode
    ) const {
        std::vector<std::vector<std::uint16_t>> out;
        for (const Txn& b : bursts) {
            if (b.cs != cs || b.words.empty() || b.words[0] != opcode)
                continue;
            out.emplace_back(b.words.begin() + 1, b.words.end());
        }
        return out;
    }

    static constexpr std::uint16_t kNoOp = 0xFFFFu;

    [[nodiscard]] std::uint16_t op(std::size_t i) const {
        return i < bursts.size() && !bursts[i].words.empty() ? bursts[i].words[0] : kNoOp;
    }

    [[nodiscard]] std::vector<std::size_t> find_op(std::uint16_t o) const {
        std::vector<std::size_t> out;
        for (std::size_t i = 0; i < bursts.size(); ++i) {
            if (op(i) == o)
                out.push_back(i);
        }
        return out;
    }

    [[nodiscard]] std::size_t next_op(std::size_t from, std::uint16_t o, int arg = -1) const {
        for (std::size_t i = from; i < bursts.size(); ++i) {
            if (op(i) != o)
                continue;
            if (arg >= 0
                && (bursts[i].words.size() < 2
                    || bursts[i].words[1] != static_cast<std::uint16_t>(arg))) {
                continue;
            }
            return i;
        }
        return bursts.size();
    }

protected:
    virtual hal::LinkWord answer(hal::LinkWord out) {
        (void)out;
        if (replies.empty())
            return idle_reply;
        const std::uint16_t reply = replies.front();
        replies.pop_front();
        return hal::LinkWord{reply};
    }

private:
    hal::ISpiTransport* inner_ = nullptr;
    hal::ICoreSignals* inner_sig_ = nullptr;
    hal::IPinSampleSource* inner_samples_ = nullptr;
    bool open_ = false;
    std::size_t fail_after_at_ = 0;
    bool fail_armed_ = false;
    Errc fail_code_ = Errc::spi_timeout;
    unsigned fail_at_ = 0;
    unsigned hook_at_ = 0;
    BurstHook* hook_ = nullptr;
};

}
