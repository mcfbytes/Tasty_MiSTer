// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>

#include "infra/affine.h"
#include "infra/indexed_array.h"
#include "proto/disk_poll_step.h"
#include "proto/disk_step_types.h"
#include "proto/types.h"
#include "proto/user_io/condition.h"
#include "proto/user_io/poll_frame.h"
#include "proto/user_io/poll_frame_shape.h"

namespace mister::proto {

void malformed_disk_poll_program();

class DiskPollProgram {
public:
    using Steps = std::span<const DiskPollStep>;

    struct WordsForm {
        Steps steps{};
    };

    static constexpr FioWordCount kMaxWords{64};

    consteval explicit DiskPollProgram(std::span<const DiskPollStep> steps) : steps_(steps) {
        if (!well_formed(steps) || reads_words(steps))
            malformed_disk_poll_program();
    }

    consteval DiskPollProgram(Steps steps, WordsForm words) : steps_(steps), words_(words.steps) {
        if (!well_formed(steps)
            || reads_words(steps)
            || !well_formed(words_)
            || !reads_words(words_)
            || kept_of(words_) != kept_of(steps))
            malformed_disk_poll_program();
    }

    [[nodiscard]] static constexpr bool well_formed(std::span<const DiskPollStep> steps) noexcept {
        if (steps.empty())
            return false;
        const user_io::PollFrameShape& head = steps.front().frame;
        if (head.unguarded() || steps.front().gate.any())
            return false;

        if (steps.front().reads_twice
            && (steps.front().word
                || steps.front().pops
                || head.row().guard.condition != user_io::Condition::NonZero))
            return false;
        for (DiskStepIndex i = kHeadStep.next(); i < end_of_(steps); i = i.next()) {
            const DiskPollStep& step = infra::at_index(steps, i);
            if (step.reads_twice)
                return false;
            if (!step.frame.unguarded() || !step.gate.any())
                return false;
            if (step.alternate && !shares_with_prior(steps, i))
                return false;
            if (!step.gate.within(head.row().guard.mask))
                return false;

            if (step.pops && head.row().guard.condition != user_io::Condition::NonZero)
                return false;
            if (step.repeats != ReplyCount{} && &step != &steps.back())
                return false;
        }

        if (head_is_stale_(steps))
            return false;

        for (const DiskPollStep& step : steps)
            if (step.word
                && (kWordStepReplies < step.frame.kept()
                    || step.pops
                    || step.repeats != ReplyCount{}))
                return false;
        return kept_of(steps) <= user_io::kMaxPollFrameReplies && words_of(steps) <= kMaxWords;
    }

    [[nodiscard]] static constexpr bool reads_words(std::span<const DiskPollStep> steps) noexcept {
        for (const DiskPollStep& step : steps)
            if (step.word)
                return true;
        return false;
    }

    [[nodiscard]] constexpr ReplyCount spare() const noexcept {
        return infra::affine::saturating_sub(user_io::kMaxPollFrameReplies, kept());
    }

    [[nodiscard]] static constexpr ReplyCount windows_after_first(
        std::span<const DiskPollStep> steps,
        DiskStepIndex at
    ) noexcept {
        return windows_after_first_(infra::at_index(steps, at), room_(steps, at));
    }

    [[nodiscard]] static constexpr bool shares_with_prior(
        std::span<const DiskPollStep> steps,
        DiskStepIndex at
    ) noexcept {
        if (at <= kHeadStep.next() || at >= end_of_(steps))
            return false;
        const DiskPollStep& prior = infra::at_index(steps, at.prior());
        const DiskPollStep& step = infra::at_index(steps, at);
        return !prior.alternate
            && !prior.word
            && !step.word
            && step.frame.kept() <= prior.frame.kept();
    }

    [[nodiscard]] constexpr const user_io::PollFrameShape& head() const noexcept {
        return steps_.front().frame;
    }

    [[nodiscard]] constexpr std::span<const DiskPollStep> gated() const noexcept {
        return steps_.subspan(1);
    }

    [[nodiscard]] constexpr std::span<const DiskPollStep> steps() const noexcept { return steps_; }

    [[nodiscard]] constexpr std::span<const DiskPollStep> words_form() const noexcept {
        return words_;
    }

    [[nodiscard]] constexpr ReplyCount kept() const noexcept { return kept_of(steps_); }

    [[nodiscard]] constexpr FioWordCount max_words() const noexcept { return words_of(steps_); }

private:
    [[nodiscard]] static constexpr DiskStepIndex end_of_(Steps steps) noexcept {
        return infra::affine::end_of<DiskStepIndex>(DiskStepCount::of(steps));
    }

    [[nodiscard]] static constexpr bool head_is_stale_(
        std::span<const DiskPollStep> steps
    ) noexcept {
        if (!steps.front().word)
            return false;
        for (const DiskPollStep& step : steps)
            if (step.pops || step.repeats != ReplyCount{})
                return true;
        return false;
    }

    [[nodiscard]] static constexpr ReplyCount kept_of(std::span<const DiskPollStep> s) noexcept {
        ReplyCount kept{};
        for (const DiskPollStep& step : s) {

            if (kept > user_io::kMaxPollFrameReplies)
                break;

            if (!step.alternate)
                kept += step.frame.kept();
        }
        return kept;
    }

    [[nodiscard]] static constexpr FioWordCount link_words_of_(const DiskPollStep& step) noexcept {
        return step.word ? FioWordCount{} : step.frame.max_words();
    }

    [[nodiscard]] static constexpr FioWordCount words_of(std::span<const DiskPollStep> s) noexcept {
        FioWordCount words{};

        for (DiskStepIndex i = kHeadStep; i < end_of_(s); i = i.next()) {
            const DiskPollStep& step = infra::at_index(s, i);
            words += link_words_of_(step);

            if (step.reads_twice)
                words += link_words_of_(step);

            const ReplyCount again = windows_after_first(s, i);
            for (ReplyCount n{}; n < again; n += ReplyCount{1})
                words += link_words_of_(s.front()) + link_words_of_(step);
        }
        return words;
    }

    [[nodiscard]] static constexpr ReplyCount room_(
        std::span<const DiskPollStep> s,
        DiskStepIndex at
    ) noexcept {
        const ReplyCount spare = infra::affine::saturating_sub(
            user_io::kMaxPollFrameReplies,
            kept_of(s)
        );
        const DiskPollStep& step = infra::at_index(s, at);
        if (!step.alternate || at == kHeadStep)
            return spare;
        return spare
            + infra::affine::saturating_sub(
                   infra::at_index(s, at.prior()).frame.kept(),
                   step.frame.kept()
            );
    }

    [[nodiscard]] static constexpr ReplyCount windows_after_first_(
        const DiskPollStep& step,
        ReplyCount spare
    ) noexcept {
        ReplyCount windows{};
        ReplyCount used{};
        const ReplyCount each = step.frame.kept();
        while (windows < step.repeats && each != ReplyCount{} && used + each <= spare) {
            used += each;
            windows += ReplyCount{1};
        }
        return windows;
    }

    std::span<const DiskPollStep> steps_;
    std::span<const DiskPollStep> words_{};
};

}
