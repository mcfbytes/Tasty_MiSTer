// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/hd/page_description.h"
#include "app/romset_alias_reader.h"
#include "app/session_identity.h"
#include "cores/host_policy.h"
#include "infra/ascii.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "ui/arc_label.h"
#include "ui/cycle_value.h"
#include "ui/hd_label.h"
#include "ui/option_host.h"
#include "ui/option_item.h"
#include "ui/option_items/addon_item.h"
#include "ui/option_items/cfg_ver_item.h"
#include "ui/option_items/cheats_item.h"
#include "ui/option_items/cycle_item.h"
#include "ui/option_items/def_mra_item.h"
#include "ui/option_items/dip_item.h"
#include "ui/option_items/exit_item.h"
#include "ui/option_items/file_item.h"
#include "ui/option_items/image_item.h"
#include "ui/option_items/info_item.h"
#include "ui/option_items/joy_names_item.h"
#include "ui/option_items/manual_item.h"
#include "ui/option_items/no_osd_item.h"
#include "ui/option_items/page_item.h"
#include "ui/option_items/separator_item.h"
#include "ui/option_items/toggle_close_item.h"
#include "ui/option_items/toggle_item.h"
#include "ui/option_items/unknown_item.h"
#include "ui/option_items/version_item.h"
#include "ui/osd_renderer.h"
#include "ui/slot_labels.h"

namespace mister::ui {
namespace {

constexpr const char kStdExit[] = "            exit";
constexpr const char kStdBack[] = "            back";

std::string dip_row_label() {
    std::string s = " DIP Switches";
    s.resize(kArrowColumn, ' ');
    s.push_back(glyph_char(Glyph::SubmenuArrow));
    return s;
}

constexpr unsigned kFirstValueField = 2;

const proto::Item& source_item(const OptionItem::Source& in) {
    const auto rows = in.table->table();
    return rows[in.item];
}

std::string_view field(const OptionItem::Source& in, unsigned n) {
    return in.table->subfield(source_item(in), n);
}

std::string with_chd(std::string ext) {
    constexpr std::size_t kFieldWidth = 3;
    while (ext.size() % kFieldWidth != 0)
        ext.push_back(' ');
    constexpr std::string_view kChd = "CHD";
    if (!infra::icontains(ext, kChd))
        ext.append(kChd);
    return ext;
}

std::string ext_display(std::string_view ext) {
    constexpr std::size_t kFieldWidth = 3;
    std::string out;
    while (!ext.empty()) {
        std::string_view g = ext.substr(0, kFieldWidth);
        while (!g.empty() && g.back() == ' ')
            g.remove_suffix(1);
        if (!out.empty())
            out.push_back(',');
        out.append(g);
        if (ext.size() <= kFieldWidth)
            break;
        ext.remove_prefix(kFieldWidth);
    }
    return out;
}

class SlotLabels final : public ISlotLabels {
public:
    explicit SlotLabels(const std::vector<std::string>& v) noexcept : values_(&v) {}

    bool has_label(proto::FieldValue v) const noexcept override {
        return count_().holds(v) && !infra::at_index(*values_, v).empty();
    }

    std::string_view label(proto::FieldValue v) const noexcept {
        return count_().holds(v) ? std::string_view{infra::at_index(*values_, v)}
                                 : std::string_view{};
    }

private:
    [[nodiscard]] proto::FieldCount count_() const noexcept {
        return proto::FieldCount::saturating(values_->size());
    }

    const std::vector<std::string>* values_;
};

Transition refused(IOptionHost& host) {
    host.refuse();
    return Transition{};
}

app::hd::PageDescription::Row described(
    app::hd::PageDescription::RowKind kind,
    std::string_view label
) {
    app::hd::PageDescription::Row row{};
    row.kind = kind;
    (void)row.label.assign(label);
    return row;
}

OptionItem::Carry plain_label(OptionItem& it, const OptionItem::Source& in) {
    it.label = std::string{field(in, 1)};
    return in.carry;
}

proto::IoIndex io_index_after(RowCount taken) noexcept {
    return taken.next_io_index();
}

OptionItem::Carry build_slot(
    OptionItem& it,
    const OptionItem::Source& in,
    proto::IoIndex default_index
) {
    it.label = std::string{field(in, 2)};
    it.ext_list = std::string{field(in, 1)};
    it.store_name = source_item(in).store_name;
    it.addon_ext = std::string{in.carry.addon};
    it.addon_after = in.carry.addon_after;
    const proto::Item& src = source_item(in);
    it.ioctl_index = src.digit ? src.digit->io_index() : default_index;
    OptionItem::Carry next = in.carry;
    next.addon = {};
    next.addon_after = false;
    return next;
}

std::string compose_slot(const OptionItem& it, std::string_view verb) {
    const std::string ext = ext_display(it.ext_list);
    if (!it.label.empty())
        return " " + it.label + " *." + ext;
    return std::string{verb} + ext;
}

std::string held_slot(const OptionItem& it, std::string_view held) {
    return " " + it.label + " " + std::string{held};
}

bool pulse_one_bit(const OptionItem& it, IOptionHost& host, PageCall& at) {
    if (it.bits.width != 1) {
        host.refuse();
        return false;
    }
    host.toggle(it.bits, it.ext_word, at);
    return true;
}

}

std::unique_ptr<OptionItem> OptionItem::make(Kind k) {
    switch (k) {
        case Kind::Page:
            return std::make_unique<PageItem>();
        case Kind::File:
            return std::make_unique<FileItem>();
        case Kind::Image:
            return std::make_unique<ImageItem>();
        case Kind::Cheats:
            return std::make_unique<CheatsItem>();
        case Kind::Manual:
            return std::make_unique<ManualItem>();
        case Kind::Dip:
            return std::make_unique<DipItem>();
        case Kind::Toggle:
            return std::make_unique<ToggleItem>();
        case Kind::ToggleClose:
            return std::make_unique<ToggleCloseItem>();
        case Kind::Cycle:
            return std::make_unique<CycleItem>();
        case Kind::Separator:
            return std::make_unique<SeparatorItem>();
        case Kind::Addon:
            return std::make_unique<AddonItem>();
        case Kind::DefMra:
            return std::make_unique<DefMraItem>();
        case Kind::JoyNames:
            return std::make_unique<JoyNamesItem>();
        case Kind::Info:
            return std::make_unique<InfoItem>();
        case Kind::Version:
            return std::make_unique<VersionItem>();
        case Kind::CfgVer:
            return std::make_unique<CfgVerItem>();
        case Kind::NoOsd:
            return std::make_unique<NoOsdItem>();
        case Kind::Unknown:
        case Kind::kCount:
            return std::make_unique<UnknownItem>();
        case Kind::Exit:
            return std::make_unique<ExitItem>();
    }
    return std::make_unique<UnknownItem>();
}

OptionItem::Carry OptionItem::build(const Source& in, const BuildEnv& env) {
    TASTY_SEAT_BODY(OptionItem);
    return on_build(in, env);
}

std::string OptionItem::compose(const Look& look) const {
    TASTY_SEAT_BODY(OptionItem);
    return on_compose(look);
}

std::optional<app::hd::PageDescription::Row> OptionItem::describe(const Look& look) const {
    TASTY_SEAT_BODY(OptionItem);
    std::optional<app::hd::PageDescription::Row> row = on_describe(look);
    if (!row)
        return std::nullopt;
    row->enabled = !disabled;
    row->selected = false;
    return row;
}

Transition OptionItem::select(IOptionHost& host, PageCall& at) const {
    TASTY_SEAT_BODY(OptionItem);
    return on_select(host, at);
}

Transition OptionItem::step(
    CycleDir dir,
    proto::FieldValue value,
    IOptionHost& host,
    PageCall& at
) const {
    TASTY_SEAT_BODY(OptionItem);
    return on_step(dir, value, host, at);
}

std::optional<RowKey> OptionItem::key() const {
    TASTY_SEAT_BODY(OptionItem);
    return RowKey::ordinal(item);
}

app::hd::PageDescription::Row OptionItem::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(OptionItem);
    const Look look{
        .flat = false,
        .value = cx.host.has_value() ? cx.host->field(bits, cx.at) : proto::FieldValue{}
    };
    const std::optional<app::hd::PageDescription::Row> described = describe(look);

    if (!described)
        return app::hd::PageDescription::Row{};
    app::hd::PageDescription::Row row = *described;
    (void)row.label.assign(hd_label(row.label.view()));
    return row;
}

Transition OptionItem::select(const RowCx& cx) {
    TASTY_SEAT_BODY(OptionItem);
    if (!cx.host.has_value())
        return Transition{};
    if (disabled)
        return refused(*cx.host);
    return select(*cx.host, cx.at);
}

Transition OptionItem::step(CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(OptionItem);
    if (!cx.host.has_value())
        return Transition{};
    if (disabled)
        return refused(*cx.host);
    return step(dir, cx.host->field(bits, cx.at.view()), *cx.host, cx.at);
}

OptionItem::Carry PageItem::on_build(const Source& in, const BuildEnv&) {

    target_page = source_item(in).declared_page.digit_page_or_root();
    return plain_label(*this, in);
}

std::string PageItem::on_compose(const Look& look) const {
    std::string s;
    if (look.flat) {

        s = " ";
        s.push_back(glyph_char(Glyph::SubmenuArrow));
        s += " ";
        s += label;
        s.resize(28, ' ');
    } else {

        s = " " + label;
        s.resize(27, ' ');
        s.push_back(glyph_char(Glyph::SubmenuArrow));
    }
    return s;
}

std::optional<app::hd::PageDescription::Row> PageItem::on_describe(const Look&) const {
    return described(app::hd::PageDescription::RowKind::Submenu, label);
}

Transition PageItem::on_select(IOptionHost& host, PageCall&) const {
    if (target_page == proto::kRootSubmenu)
        return refused(host);

    return Transition::push(host.core_page(CorePage::SubPage), PageArg{target_page});
}

Transition PageItem::on_step(CycleDir, proto::FieldValue, IOptionHost&, PageCall&) const {
    return Transition{};
}

BrowserSession::Request FileItem::on_shape_browse(
    BrowserSession::Request req,
    const BrowseFacts& f
) const {
    TASTY_SEAT_BODY(FileItem);
    for (const cores::FileSlot& s : f.slots) {
        if (s.index != ioctl_index)
            continue;
        req.scan.no_enter = s.no_enter;
        if (s.romset_browse.has_value()) {
            req.scan.archive_browse = *s.romset_browse;
            if (f.romsets) {
                f.romsets->bind(s);
                req.aliases = infra::opt_ref_of<app::IRomsetAliases>(&*f.romsets);
            }
        }
        break;
    }
    req.policy.clear_on_backspace = store_name;

    req.policy.eject_on_backspace = f.unloads;
    return req;
}

BrowserSession::Request ImageItem::on_shape_browse(
    BrowserSession::Request req,
    const BrowseFacts& f
) const {
    const cores::SlotRole role = cores::role_of(f.slots, ioctl_index);
    const bool disc_row = role == cores::SlotRole::Disc;
    req.policy.saves_home = role == cores::SlotRole::Save;
    if (disc_row)
        req.extensions = with_chd(std::move(req.extensions));
    req.cd_descend = disc_row;
    bool opens_zip = false;
    for (const cores::FileSlot& s : f.slots)
        if (s.index == ioctl_index)
            opens_zip = s.opens_zip;

    const bool no_zip = f.image_no_zip || disc_row;
    req.scan.no_zip = no_zip && !opens_zip;

    req.lone_start_opens_parent = no_zip && !req.policy.saves_home;
    req.policy.eject_on_backspace = true;
    return req;
}

OptionItem::Carry FileItem::on_build(const Source& in, const BuildEnv&) {
    TASTY_SEAT_BODY(FileItem);
    return build_slot(*this, in, io_index_after(in.taken));
}

std::string FileItem::on_compose(const Look& look) const {
    TASTY_SEAT_BODY(FileItem);
    return look.held.empty() ? compose_slot(*this, " Load *.") : held_slot(*this, look.held);
}

std::optional<app::hd::PageDescription::Row> FileItem::on_describe(const Look&) const {
    TASTY_SEAT_BODY(FileItem);
    const std::string text = compose_slot(*this, " Load *.");
    return described(app::hd::PageDescription::RowKind::Action, std::string_view{text}.substr(1));
}

Transition FileItem::on_select(IOptionHost& host, PageCall& at) const {
    TASTY_SEAT_BODY(FileItem);
    return host.open_browser(*this, at);
}

Transition FileItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    TASTY_SEAT_BODY(FileItem);
    return refused(host);
}

OptionItem::Carry ImageItem::on_build(const Source& in, const BuildEnv&) {
    return build_slot(*this, in, proto::IoIndex{});
}

std::string ImageItem::on_compose(const Look& look) const {
    return look.held.empty() ? compose_slot(*this, " Mount *.") : held_slot(*this, look.held);
}

std::optional<app::hd::PageDescription::Row> ImageItem::on_describe(const Look&) const {
    const std::string text = compose_slot(*this, " Mount *.");
    return described(app::hd::PageDescription::RowKind::Action, std::string_view{text}.substr(1));
}

Transition ImageItem::on_select(IOptionHost& host, PageCall& at) const {
    return host.open_browser(*this, at);
}

Transition ImageItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry CheatsItem::on_build(const Source& in, const BuildEnv& env) {
    disabled = disabled || !env.cheats_available;
    return plain_label(*this, in);
}

std::string CheatsItem::on_compose(const Look&) const {
    return label.empty() ? std::string{" Cheats"} : " " + label;
}

std::optional<app::hd::PageDescription::Row> CheatsItem::on_describe(const Look&) const {
    return described(app::hd::PageDescription::RowKind::Submenu, label);
}

Transition CheatsItem::on_select(IOptionHost& host, PageCall&) const {
    return Transition::push(host.core_page(CorePage::Cheats));
}

Transition CheatsItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry ManualItem::on_build(const Source& in, const BuildEnv& env) {
    TASTY_SEAT_BODY(ManualItem);
    label = " Manual";
    rel_ = std::string{env.manual.view()};
    return in.carry;
}

std::string ManualItem::on_compose(const Look&) const {
    TASTY_SEAT_BODY(ManualItem);
    return label;
}

std::optional<app::hd::PageDescription::Row> ManualItem::on_describe(const Look&) const {
    TASTY_SEAT_BODY(ManualItem);
    return described(app::hd::PageDescription::RowKind::Action, label);
}

Transition ManualItem::on_select(IOptionHost& host, PageCall& at) const {
    TASTY_SEAT_BODY(ManualItem);
    return host.open_manual(rel_, at);
}

Transition ManualItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    TASTY_SEAT_BODY(ManualItem);
    return refused(host);
}

OptionItem::Carry DipItem::on_build(const Source& in, const BuildEnv&) {
    label = dip_row_label();
    return in.carry;
}

std::string DipItem::on_compose(const Look&) const {
    return label;
}

std::optional<app::hd::PageDescription::Row> DipItem::on_describe(const Look&) const {
    return described(app::hd::PageDescription::RowKind::Submenu, label);
}

Transition DipItem::on_select(IOptionHost& host, PageCall&) const {
    return Transition::push(host.core_page(CorePage::Dips));
}

Transition DipItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry ToggleItem::on_build(const Source& in, const BuildEnv&) {
    return plain_label(*this, in);
}

std::string ToggleItem::on_compose(const Look&) const {
    return " " + label;
}

std::optional<app::hd::PageDescription::Row> ToggleItem::on_describe(const Look&) const {
    return described(app::hd::PageDescription::RowKind::Action, label);
}

Transition ToggleItem::on_select(IOptionHost& host, PageCall& at) const {
    (void)pulse_one_bit(*this, host, at);
    return Transition{};
}

Transition ToggleItem::on_step(CycleDir, proto::FieldValue, IOptionHost&, PageCall&) const {
    return Transition{};
}

OptionItem::Carry ToggleCloseItem::on_build(const Source& in, const BuildEnv& env) {
    answers_later = env.host && env.host->save_row == bits.start;
    return plain_label(*this, in);
}

std::string ToggleCloseItem::on_compose(const Look&) const {
    return " " + label;
}

std::optional<app::hd::PageDescription::Row> ToggleCloseItem::on_describe(const Look&) const {
    return described(app::hd::PageDescription::RowKind::Action, label);
}

Transition ToggleCloseItem::on_select(IOptionHost& host, PageCall& at) const {
    if (!pulse_one_bit(*this, host, at))
        return Transition{};
    return Transition::close_all();
}

Transition ToggleCloseItem::on_step(CycleDir, proto::FieldValue, IOptionHost&, PageCall&) const {
    return Transition{};
}

OptionItem::Carry CycleItem::on_build(const Source& in, const BuildEnv& env) {
    for (unsigned n = kFirstValueField; n < source_item(in).subfield_count; ++n) {
        values.push_back(resolve_arc(field(in, n), env.custom_aspect_ratio));
    }
    return plain_label(*this, in);
}

std::string_view CycleItem::shown_value(const Look& look) const {
    const SlotLabels labels{values};
    return labels.label(
        choice_slot(labels, look.value, proto::FieldCount::saturating(values.size()))
    );
}

std::string CycleItem::on_compose(const Look& look) const {
    return std::string{format_key_value(label, shown_value(look)).view()};
}

std::optional<app::hd::PageDescription::Row> CycleItem::on_describe(const Look& look) const {
    app::hd::PageDescription::Row row = described(app::hd::PageDescription::RowKind::Value, label);
    row.steps = true;
    (void)row.value.assign(shown_value(look));
    return row;
}

Transition CycleItem::on_select(IOptionHost& host, PageCall& at) const {

    return on_step(CycleDir::Next, host.field(bits, at.view()), host, at);
}

Transition CycleItem::on_step(
    CycleDir dir,
    proto::FieldValue value,
    IOptionHost& host,
    PageCall& at
) const {
    if (!bits.valid())
        return refused(host);
    const SlotLabels labels{values};
    const proto::FieldValue
        next = cycle_value(bits, value, dir, infra::OptRef<const ISlotLabels>{labels});

    host.write_status(bits, next, at);
    return Transition{};
}

OptionItem::Carry SeparatorItem::on_build(const Source& in, const BuildEnv&) {
    if (in.table != nullptr)
        label = std::string{field(in, 1)};
    Carry next = in.carry;
    next.last_space = label.empty();
    return next;
}

std::string SeparatorItem::on_compose(const Look&) const {
    return " " + label;
}

std::optional<app::hd::PageDescription::Row> SeparatorItem::on_describe(const Look&) const {
    return described(app::hd::PageDescription::RowKind::Separator, {});
}

Transition SeparatorItem::on_select(IOptionHost& host, PageCall&) const {
    return refused(host);
}

Transition SeparatorItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry AddonItem::on_build(const Source& in, const BuildEnv&) {
    const std::string_view head = field(in, 0);
    Carry next = in.carry;
    next.addon = field(in, 1);
    next.addon_after = (head.size() >= 2 && head[1] == '1');
    ext_list = std::string{next.addon};
    addon_after = next.addon_after;
    return next;
}

std::string AddonItem::on_compose(const Look&) const {
    return {};
}

std::optional<app::hd::PageDescription::Row> AddonItem::on_describe(const Look&) const {
    return std::nullopt;
}

Transition AddonItem::on_select(IOptionHost& host, PageCall&) const {
    return refused(host);
}

Transition AddonItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry DefMraItem::on_build(const Source& in, const BuildEnv&) {
    return plain_label(*this, in);
}

std::string DefMraItem::on_compose(const Look&) const {
    return {};
}

std::optional<app::hd::PageDescription::Row> DefMraItem::on_describe(const Look&) const {
    return std::nullopt;
}

Transition DefMraItem::on_select(IOptionHost& host, PageCall&) const {
    return refused(host);
}

Transition DefMraItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry JoyNamesItem::on_build(const Source& in, const BuildEnv&) {
    return plain_label(*this, in);
}

std::string JoyNamesItem::on_compose(const Look&) const {
    return {};
}

std::optional<app::hd::PageDescription::Row> JoyNamesItem::on_describe(const Look&) const {
    return std::nullopt;
}

Transition JoyNamesItem::on_select(IOptionHost& host, PageCall&) const {
    return refused(host);
}

Transition JoyNamesItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry InfoItem::on_build(const Source& in, const BuildEnv&) {
    return plain_label(*this, in);
}

std::string InfoItem::on_compose(const Look&) const {
    return {};
}

std::optional<app::hd::PageDescription::Row> InfoItem::on_describe(const Look&) const {
    return std::nullopt;
}

Transition InfoItem::on_select(IOptionHost& host, PageCall&) const {
    return refused(host);
}

Transition InfoItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry VersionItem::on_build(const Source& in, const BuildEnv&) {
    return plain_label(*this, in);
}

std::string VersionItem::on_compose(const Look&) const {
    return {};
}

std::optional<app::hd::PageDescription::Row> VersionItem::on_describe(const Look&) const {
    return std::nullopt;
}

Transition VersionItem::on_select(IOptionHost& host, PageCall&) const {
    return refused(host);
}

Transition VersionItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry CfgVerItem::on_build(const Source& in, const BuildEnv&) {
    return plain_label(*this, in);
}

std::string CfgVerItem::on_compose(const Look&) const {
    return {};
}

std::optional<app::hd::PageDescription::Row> CfgVerItem::on_describe(const Look&) const {
    return std::nullopt;
}

Transition CfgVerItem::on_select(IOptionHost& host, PageCall&) const {
    return refused(host);
}

Transition CfgVerItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry NoOsdItem::on_build(const Source& in, const BuildEnv&) {
    return plain_label(*this, in);
}

std::string NoOsdItem::on_compose(const Look&) const {
    return {};
}

std::optional<app::hd::PageDescription::Row> NoOsdItem::on_describe(const Look&) const {
    return std::nullopt;
}

Transition NoOsdItem::on_select(IOptionHost& host, PageCall&) const {
    return refused(host);
}

Transition NoOsdItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry UnknownItem::on_build(const Source& in, const BuildEnv&) {
    return plain_label(*this, in);
}

std::string UnknownItem::on_compose(const Look&) const {
    return {};
}

std::optional<app::hd::PageDescription::Row> UnknownItem::on_describe(const Look&) const {
    return std::nullopt;
}

Transition UnknownItem::on_select(IOptionHost& host, PageCall&) const {
    return refused(host);
}

Transition UnknownItem::on_step(CycleDir, proto::FieldValue, IOptionHost& host, PageCall&) const {
    return refused(host);
}

OptionItem::Carry ExitItem::on_build(const Source& in, const BuildEnv& env) {
    label = (env.page == proto::kRootSubmenu) ? kStdExit : kStdBack;
    return in.carry;
}

std::string ExitItem::on_compose(const Look&) const {
    return label;
}

std::optional<app::hd::PageDescription::Row> ExitItem::on_describe(const Look&) const {
    const std::string_view text{label};
    return described(
        app::hd::PageDescription::RowKind::Action,
        text.substr(std::min(text.find_first_not_of(' '), text.size()))
    );
}

Transition ExitItem::on_select(IOptionHost&, PageCall&) const {
    return page == proto::kRootSubmenu ? Transition::leave() : Transition::pop();
}

Transition ExitItem::on_step(CycleDir, proto::FieldValue, IOptionHost&, PageCall&) const {
    return Transition{};
}

}
