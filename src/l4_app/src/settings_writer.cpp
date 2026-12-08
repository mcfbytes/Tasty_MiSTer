// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/settings_writer.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/core_ini.h"
#include "app/ini_parse.h"
#include "infra/byte_view.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "svc/config/setting_traits.h"
#include "svc/config/unwired_value.h"
#include "svc/config_parser.h"
#include "svc/config_snapshot.h"
#include "svc/ini_catalog.h"
#include "svc/vfs.h"

namespace mister::app {
namespace {

using svc::SettingVerdict;

constexpr std::string_view kBackupSuffix = ".bak";
constexpr std::string_view kGlobalHeader = "[MiSTer]\n";

[[nodiscard]] svc::ConfigSnapshot raw_parse(
    std::string_view text,
    const svc::config_parser::PassNames& names
) {
    svc::ConfigBuilder into{svc::ConfigSnapshot{}};
    if (!text.empty())
        (void)svc::config_parser::parse_two_pass(text, names, into);
    return into.finish();
}

[[nodiscard]] std::span<const std::byte> bytes_of_text(std::string_view text) noexcept {
    return std::as_bytes(std::span<const char>(text.data(), text.size()));
}

[[nodiscard]] bool unwired(const svc::IniEdit& edit) {
    if (!svc::is_wired(edit.id))
        return true;
    const std::optional<svc::SettingValue> asked = edit.edit.value();
    for (const svc::UnwiredValue& u : svc::kUnwiredValues) {
        if (u.id != edit.id)
            continue;
        if (u.form == svc::UnwiredValue::Form::Absent
            && edit.edit.kind() == svc::SettingEdit::Kind::Remove)
            return true;
        if (u.form != svc::UnwiredValue::Form::Number || !asked)
            continue;
        const auto held = svc::ini_value_text(u.id, svc::SettingValue::number(u.number));
        const auto text = svc::ini_value_text(edit.id, *asked);
        if (held && text && held->view() == text->view())
            return true;
    }
    return false;
}

[[nodiscard]] std::optional<std::vector<std::string>> expected_entries(
    const svc::IniDocument& before,
    const svc::IniEdit& edit
) {
    using Kind = svc::SettingEdit::Kind;
    std::vector<std::string> out;
    for (const std::string_view e : before.entries(edit.id, edit.scope))
        out.emplace_back(e);
    std::string value;
    if (const std::optional<svc::SettingValue> v = edit.edit.value()) {
        const auto text = svc::ini_value_text(edit.id, *v);
        if (!text)
            return std::nullopt;
        value = text->view();
    }
    switch (edit.edit.kind()) {
        case Kind::Assign:
            if (out.empty())
                out.push_back(value);
            else
                out.back() = value;
            break;
        case Kind::Remove:
            out.clear();
            break;
        case Kind::AddEntry:
            out.push_back(value);
            break;
        case Kind::RemoveEntry: {
            const svc::SettingEdit::EntryIndex at = edit.edit.entry().value_or(
                svc::SettingEdit::EntryIndex{}
            );
            if (!at.within(out))
                return std::nullopt;
            out.erase(at.from(out.begin()));
            break;
        }
        case Kind::kCount:
            return std::nullopt;
    }
    return out;
}

[[nodiscard]] svc::ConfigSnapshot probe_of(
    svc::SettingId id,
    const std::vector<std::string>& entries,
    const svc::config_parser::PassNames& names
) {
    std::string text{kGlobalHeader};
    const std::string_view key = svc::option_of(id).name;
    for (const std::string& e : entries) {
        text += key;
        text += '=';
        text += e;
        text += '\n';
    }
    return raw_parse(text, names);
}

[[nodiscard]] xthread::Counter& counter_for(OwnerTally& t, SettingVerdict v) noexcept {
    switch (v) {
        case SettingVerdict::Written:
            return t.settings_written;
        case SettingVerdict::WrittenShadowed:
            return t.settings_written_shadowed;
        case SettingVerdict::Unchanged:
            return t.settings_unchanged;
        case SettingVerdict::RefusedStale:
            return t.settings_refused_stale;
        case SettingVerdict::RefusedVerify:
            return t.settings_refused_verify;
        case SettingVerdict::RefusedRange:
            return t.settings_refused_range;
        case SettingVerdict::RefusedUnwired:
            return t.settings_refused_unwired;
        case SettingVerdict::RefusedScope:
            return t.settings_refused_scope;
        case SettingVerdict::WriteFailed:
        case SettingVerdict::kCount:
            break;
    }
    return t.settings_write_failed;
}

}

SettingsWriter::SettingsWriter(const Wiring& w) noexcept
    : vfs_(w.vfs),
      card_(w.vfs),
      ini_(w.ini),
      core_ini_(w.core_ini),
      tally_(w.tally),
      owner_events_(w.owner_events.producer()) {}

svc::SettingVerdict SettingsWriter::on(
    const UiRequest::SetIniKey& req,
    const UiRequest::Head& head
) {
    TASTY_SEAT_BODY(SettingsWriter);
    const svc::SettingVerdict verdict = written_(req.edit);
    answer_(req.edit.id, verdict, head.tag);
    return verdict;
}

svc::SettingVerdict SettingsWriter::written_(const svc::IniEdit& edit) {
    if (infra::ordinal(edit.id) >= svc::kSettingCount)
        return SettingVerdict::RefusedRange;

    const svc::IniCatalog cat = ini_.sample().value;
    const std::string_view name = cat.active_name();
    if (name.empty())
        return SettingVerdict::WriteFailed;
    std::string text;
    bool existed = false;
    if (auto bytes = read_ini_whole(vfs_, name)) {
        text.assign(infra::as_text(std::span(*bytes)));
        existed = true;
    } else if (bytes.error().code != Errc::not_found) {
        return SettingVerdict::WriteFailed;
    }
    const svc::IniDocument before = svc::IniDocument::of(text);

    if (!(before.stamp() == core_ini_.parsed_stamp())) {
        core_ini_.republish(before);
        return SettingVerdict::RefusedStale;
    }
    if (unwired(edit))
        return SettingVerdict::RefusedUnwired;

    if (!edit.scope.is_global())
        return SettingVerdict::RefusedScope;

    const auto after = verified_(before, edit);
    if (!after)
        return after.error();

    const auto made = std::ranges::find(backed_up_, name, &svc::IniFileName::view);
    if (existed && made == backed_up_.end()) {
        std::string bak{name};
        bak += kBackupSuffix;
        if (!card_.replace_file(bak, bytes_of_text(before.text())))
            return SettingVerdict::WriteFailed;
        backed_up_.push_back(svc::ini_file_name(name));
    }

    if (!card_.replace_file(name, bytes_of_text(after->text())))
        return SettingVerdict::WriteFailed;

    core_ini_.republish(*after);

    const svc::IniDocument::Source src = after->source_of(edit.id, core_ini_.pass_names());
    const bool target_holds = !after->entries(edit.id, edit.scope).empty();
    const bool shadowed = target_holds ? src.kind != svc::SettingSource::Kind::Global
                                       : src.kind != svc::SettingSource::Kind::Default;
    return shadowed ? SettingVerdict::WrittenShadowed : SettingVerdict::Written;
}

std::expected<svc::IniDocument, svc::SettingVerdict> SettingsWriter::verified_(
    const svc::IniDocument& before,
    const svc::IniEdit& edit
) const {
    auto after = before.applied(edit);
    if (!after)
        return after;
    if (after->text() == before.text())
        return std::unexpected(SettingVerdict::Unchanged);

    const svc::config_parser::PassNames names = core_ini_.pass_names();
    const svc::ConfigSnapshot was = raw_parse(before.text(), names);
    const svc::ConfigSnapshot now = raw_parse(after->text(), names);

    for (const svc::SettingTraits& t : svc::kSettingTraits) {
        if (t.id == edit.id)
            continue;
        if (!svc::reads_alike(t.id, was.values(), now.values()))
            return std::unexpected(SettingVerdict::RefusedVerify);
    }

    const std::optional<std::vector<std::string>> want = expected_entries(before, edit);
    if (!want)
        return std::unexpected(SettingVerdict::RefusedRange);
    const std::vector<std::string_view> got = after->entries(edit.id, edit.scope);
    if (!std::ranges::equal(got, *want))
        return std::unexpected(SettingVerdict::RefusedVerify);
    if (want->empty())
        return after;

    const bool in_force = after->source_of(edit.id, names).kind == svc::SettingSource::Kind::Global;
    const svc::ConfigSnapshot expect = in_force ? probe_of(edit.id, *want, names) : was;
    if (!svc::reads_alike(edit.id, expect.values(), now.values()))
        return std::unexpected(SettingVerdict::RefusedVerify);
    return after;
}

void SettingsWriter::answer_(
    svc::SettingId id,
    svc::SettingVerdict verdict,
    CorrelationTag tag
) noexcept {
    counter_for(tally_, verdict).add();
    owner_events_.push(
        Event::SettingWritten{.id = id, .verdict = verdict},
        Event::Head{ERR_SITE(), {}, tag}
    );
}

}
