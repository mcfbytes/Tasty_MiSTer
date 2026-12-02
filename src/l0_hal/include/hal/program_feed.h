// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/fact_field.h"
#include "hal/loader_decl.h"
#include "hal/program_geometry.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"

namespace mister::hal {

class ProgramFeed {
public:
    [[nodiscard]] static constexpr ProgramFeed data_port(ProgramGeometry g) noexcept {
        ProgramFeed f;
        f.geometry_.emplace(g);
        return f;
    }

    [[nodiscard]] static constexpr ProgramFeed kernel_loader(LoaderDecl l) noexcept {
        ProgramFeed f;
        f.loader_.emplace(l);
        return f;
    }

    [[nodiscard]] static constexpr ProgramFeed unsourced() noexcept { return ProgramFeed{}; }

    [[nodiscard]] constexpr infra::OptRef<const ProgramGeometry> geometry() const noexcept {
        return geometry_ ? infra::OptRef<const ProgramGeometry>{*geometry_}
                         : infra::OptRef<const ProgramGeometry>{};
    }

    [[nodiscard]] constexpr infra::OptRef<const LoaderDecl> loader() const noexcept {
        return loader_ ? infra::OptRef<const LoaderDecl>{*loader_}
                       : infra::OptRef<const LoaderDecl>{};
    }

    [[nodiscard]] Ex<ChunkBytes> chunk(
        infra::ErrorSite site,
        ChunkBytes buffer_limit
    ) const noexcept {
        if (!geometry_)
            return buffer_limit;
        const auto g = ProgramGeometryValues::resolve(*geometry_, site);
        if (!g)
            return std::unexpected(g.error());
        return g->chunk_bytes;
    }

    [[nodiscard]] constexpr FactStanding standing(FactField f) const noexcept {
        if (geometry_) {
            if (f == FactField::ProgramChunkBytes)
                return geometry_->chunk_bytes.standing();
            if (f == FactField::ProgramQuantum)
                return geometry_->quantum.standing();
            if (f == FactField::ProgramAlign)
                return geometry_->align.standing();
        }
        if (loader_) {
            if (f == FactField::LoadQuiesceMs)
                return loader_->quiesce.standing();
            if (f == FactField::LoadSettleMs)
                return loader_->settle.standing();
        }
        return FactStanding::Measured;
    }

    [[nodiscard]] constexpr bool measured(FactField f) const noexcept {
        return standing(f) == FactStanding::Measured;
    }

private:
    constexpr ProgramFeed() noexcept = default;
    std::optional<ProgramGeometry> geometry_;
    std::optional<LoaderDecl> loader_;
};

}
