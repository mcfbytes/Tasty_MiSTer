// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/seat.h"
#include "svc/types.h"
#include "ui/blob_word.h"
#include "ui/joymap_prompt.h"

namespace mister::ui {

enum class WordHalf : std::uint8_t { Primary, Alternative };

class JoyMapBlob {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr std::size_t kWords = 32;

    static constexpr BlobWord kCntOk{21};
    static constexpr BlobWord kCntEsc{22};
    static constexpr BlobWord kMenuFuncWord{23};
    static constexpr BlobWord kMenuButton{20};

    static constexpr BlobWord kTestAxes{24};
    static constexpr BlobWord kStickX{28};
    static constexpr BlobWord kStickY{29};

    static constexpr BlobWord kMouseRight{12};
    static constexpr BlobWord kMouseLeft{13};
    static constexpr BlobWord kMouseDown{14};
    static constexpr BlobWord kMouseUp{15};
    static constexpr BlobWord kMouseX{30};
    static constexpr BlobWord kMouseY{31};

    static constexpr BlobWord kSegment{12};

    [[nodiscard]] svc::EvdevCode code(BlobWord word) const noexcept;

    void store(BlobWord word, svc::EvdevCode code) noexcept;

    [[nodiscard]] bool duplicate_in(
        BlobWord word,
        svc::EvdevCode code,
        MapScope scope
    ) const noexcept;

    [[nodiscard]] svc::EvdevCode half(BlobWord word, WordHalf which) const noexcept;
    void store_half(BlobWord word, WordHalf which, svc::EvdevCode code) noexcept;

    void clear_half(WordHalf which) noexcept;

    [[nodiscard]] bool half_holds_before(
        BlobWord word,
        WordHalf which,
        svc::EvdevCode code
    ) const noexcept;

    [[nodiscard]] std::span<const std::uint32_t> words() const noexcept { return blob_; }

    [[nodiscard]] static JoyMapBlob of(std::span<const std::uint32_t> words) noexcept;

    [[nodiscard]] bool holds(BlobWord word) const noexcept;

    void store_axis(BlobWord word, svc::EvdevCode axis) noexcept;

    void store_mouse_axis(BlobWord word) noexcept;

    void clear_test_axes() noexcept;
    [[nodiscard]] JoyMapBlob test_axes_only() const noexcept;

    using MenuPair = std::array<svc::EvdevCode, 2>;
    void store_menu(MenuPair pair) noexcept;
    [[nodiscard]] MenuPair menu() const noexcept;

    void clear(BlobWord word) noexcept;

    void clear_menu() noexcept;

private:
    std::array<std::uint32_t, kWords> blob_{};
};

}
