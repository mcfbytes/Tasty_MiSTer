// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/bitstream_resolve.h"
#include "infra/span_cut.h"

#include <algorithm>
#include <cstring>
#include <span>
#include <string>

#include "app/rbf_resolve.h"
#include "cores/registry.h"
#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/card_dirs.h"
#include "svc/vfs.h"
#include "svc/xml_scan.h"

namespace mister::app {
namespace {

[[nodiscard]] std::string_view manifest_root_of(std::string_view rel) noexcept {
    const auto role = cores::manifest_doc_role();
    return role ? role->root_of(rel) : std::string_view{};
}

[[nodiscard]] Ex<std::string> read_manifest_at(
    const svc::Vfs& vfs,
    std::string_view rel,
    svc::OpenMode mode
) {
    auto mra = vfs.resolve(rel, svc::SearchPolicy{svc::search::kRootOnly, true});
    if (!mra)
        return std::unexpected(mra.error());
    auto f = vfs.open(*mra, mode);
    if (!f)
        return std::unexpected(f.error());
    const auto sz = (*f)->size();
    if (!sz)
        return std::unexpected(sz.error());
    const auto role = cores::manifest_doc_role();
    const proto::FileSize doc_max{role ? role->doc_max() : 0};
    if (sz->empty() || *sz > doc_max) {
        return std::unexpected(sz->refusal(Errc::bad_format, ERR_SITE()));
    }
    std::string doc = sz->zeroed<std::string>();
    proto::FileOffset at = proto::kFileStart;
    while (sz->holds(at)) {
        auto r = (*f)->read_at(
            at,
            std::as_writable_bytes(infra::affine::from(std::span<char>(doc), at))
        );
        if (!r)
            return std::unexpected(r.error());
        if (r->empty())
            break;
        at += proto::FileSize::of(*r);
    }
    (at - proto::kFileStart).resize_in(doc);
    return doc;
}

void fill_facts(MraFacts& facts, std::string_view doc) {
    const auto role = cores::manifest_doc_role();
    if (!role)
        return;
    cores::ManifestDocFacts parsed = role->facts_of(doc);
    facts.vertical = parsed.vertical;
    facts.rotation = parsed.rotation;
    (void)facts.setname.assign(parsed.setname);
    facts.setname_same_dir = parsed.setname_same_dir;
}

}

bool same_image_name(std::string_view rel, std::string_view image) noexcept {
    return !rel.empty() && infra::ieq(infra::basename(rel), infra::basename(image));
}

bool names_front_end_image(std::string_view rel, XmlKind kind) noexcept {
    return kind == XmlKind::Rbf && infra::ieq(infra::basename(rel), kFrontEndImage);
}

bool names_sd_root_front_end(std::string_view resolved) noexcept {
    if (!infra::ieq(infra::basename(resolved), kFrontEndImage))
        return false;

    const std::optional<std::string_view> dir = infra::dirname(resolved);
    return !dir || *dir == svc::kSdRoot;
}

[[nodiscard]] Ex<std::string> resolve_bitstream(
    const svc::Vfs& vfs,
    std::string_view rel,
    XmlKind kind
) {
    if (kind != XmlKind::Mra) {
        const svc::SearchPolicy policy = infra::ieq(infra::basename(rel), kFrontEndImage)
            ? svc::SearchPolicy{svc::search::kSdRootOnly, true}
            : svc::SearchPolicy{svc::search::kRootOnly, true};
        return vfs.resolve(rel, policy);
    }
    auto doc_r = read_manifest_at(vfs, rel, svc::OpenMode::ReadWhole);
    if (!doc_r)
        return std::unexpected(doc_r.error());
    const std::string_view frag = svc::xml::rbf_text(*doc_r);
    if (frag.empty())
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    std::string dir(manifest_root_of(rel));
    if (!dir.empty())
        dir.push_back('/');
    dir.append("cores");
    auto name = resolve_rbf_name(vfs, dir, frag, true);
    if (!name)
        return std::unexpected(name.error());
    dir.push_back('/');
    dir.append(*name);
    return vfs.resolve(dir, svc::SearchPolicy{svc::search::kRootOnly, true});
}

std::optional<LoadEstimate> forecast_load(const svc::Vfs& vfs, const UiRequest::LoadCore& req) {
    if (req.path.empty())
        return std::nullopt;
    const auto rbf = resolve_bitstream(vfs, req.path.view(), req.xml);
    if (!rbf)
        return std::nullopt;
    auto f = vfs.open(*rbf, svc::OpenMode::Read);
    const auto size = f ? (*f)->size() : Ex<svc::FileSize>{std::unexpected(f.error())};
    if (!size)
        return std::nullopt;
    const LoadEstimate program = LoadEstimate::of(*size, LoadEstimate::kBitstreamPerMiB);
    if (req.xml != XmlKind::Mra)
        return program;
    const auto role = cores::manifest_doc_role();
    if (!role)
        return program;
    const svc::FileSize archives = role->archive_bytes(req.path.view(), vfs);
    return program.plus(LoadEstimate::of(archives, LoadEstimate::kRomSetPerMiB));
}

bool validate_load(const svc::Vfs& vfs, const UiRequest::LoadCore& req) {
    if (req.path.empty())
        return true;
    auto p = resolve_bitstream(vfs, req.path.view(), req.xml);
    if (!p)
        return false;
    auto f = vfs.open(*p, svc::OpenMode::Read);
    return f.has_value();
}

MraFacts mra_facts_at(const svc::Vfs& vfs, std::string_view rel) {
    MraFacts facts{};
    facts.is_arcade = true;
    auto doc = read_manifest_at(vfs, rel, svc::OpenMode::ReadWhole);
    if (!doc)
        return facts;
    fill_facts(facts, *doc);
    return facts;
}

MraFacts mgl_facts_of(std::string_view doc) {
    MraFacts facts{};
    fill_facts(facts, doc);
    return facts;
}

cores::ManifestDocFacts build_doc_facts(
    const svc::Vfs& vfs,
    std::string_view text,
    std::string_view path
) {
    const auto role = cores::manifest_doc_role();
    return role ? role->facts_at(text, path, vfs) : cores::ManifestDocFacts{};
}

}
