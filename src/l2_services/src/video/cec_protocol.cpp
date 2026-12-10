// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/cec_protocol.h"

#include <linux/input-event-codes.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <utility>

#include "infra/byte_view.h"
#include "svc/video/edid_store.h"

namespace mister::svc::video {

namespace {

constexpr std::array<std::byte, 8> kEdidHeader = {
    std::byte{0x00},
    std::byte{0xFF},
    std::byte{0xFF},
    std::byte{0xFF},
    std::byte{0xFF},
    std::byte{0xFF},
    std::byte{0xFF},
    std::byte{0x00}
};

constexpr std::array<std::byte, edid::kOuiBytes> kHdmiOui =
    {std::byte{0x03}, std::byte{0x0C}, std::byte{0x00}};

[[nodiscard]] bool oui_at(std::span<const std::byte> at) noexcept {
    return std::ranges::equal(at.first(kHdmiOui.size()), kHdmiOui);
}

[[nodiscard]] CecPhysicalAddress address_after(std::span<const std::byte> oui) noexcept {
    return CecPhysicalAddress::of_wire(
        oui.subspan(edid::kOuiBytes).first<sizeof(CecPhysicalAddress)>()
    );
}

[[nodiscard]] std::optional<CecPhysicalAddress> strict_address(
    std::span<const std::byte> e
) noexcept {
    if (e.size() < kEdidSegmentBytes)
        return std::nullopt;
    if (!std::ranges::equal(e.first(kEdidHeader.size()), kEdidHeader))
        return std::nullopt;
    const std::size_t extensions = std::to_integer<std::size_t>(e[edid::kExtensionCountAt]);
    for (std::size_t ext = 0; ext < extensions; ++ext) {
        const std::size_t off = edid::kBlockBytes * (ext + 1);
        if (off + edid::kBlockBytes > e.size())
            break;
        const std::span<const std::byte> blk = e.subspan(off, edid::kBlockBytes);
        if (edid::extension_tag_of(blk[0]) != edid::ExtensionTag::Cta)
            continue;
        const std::size_t dtd = std::to_integer<std::size_t>(blk[edid::kCtaDtdOffsetAt]);
        if (dtd < edid::kCtaFirstDataBlock || dtd >= edid::kBlockBytes)
            continue;

        const std::span<const std::byte> data = blk.first(edid::kBlockBytes - 1);
        std::size_t pos = edid::kCtaFirstDataBlock;
        while (pos < dtd) {
            const edid::DataBlockHeader head = edid::DataBlockHeader::of(data[pos]);
            const std::optional<std::span<const std::byte>> payload = head.payload_in(
                data.subspan(pos + 1)
            );
            if (!payload)
                break;

            if (head.tag() == edid::DataBlockTag::VendorSpecific
                && payload->size() >= edid::kOuiBytes + sizeof(CecPhysicalAddress)
                && oui_at(*payload)) {
                return address_after(*payload);
            }
            pos += payload->size() + 1;
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<CecPhysicalAddress> loose_address(
    std::span<const std::byte> e
) noexcept {
    constexpr std::size_t kMinBytes = 8;
    constexpr std::size_t kLastFromOui = 4;
    if (e.size() < kMinBytes)
        return std::nullopt;
    for (std::size_t i = 0; i + kLastFromOui < e.size(); ++i) {
        const std::span<const std::byte> at = e.subspan(i);
        if (!oui_at(at))
            continue;
        const CecPhysicalAddress addr = address_after(at);
        if (addr.valid() && !addr.is_root())
            return addr;
    }
    return std::nullopt;
}

struct KeyRow {
    CecUserControl code;
    EvdevCode with_menu;
    EvdevCode without_menu;
};

constexpr KeyRow same(CecUserControl code, EvdevCode key) noexcept {
    return {code, key, key};
}

using Uc = CecUserControl;
constexpr KeyRow kKeys[] = {
    same(Uc::Up, EvdevCode{KEY_UP}),
    same(Uc::Down, EvdevCode{KEY_DOWN}),
    same(Uc::Left, EvdevCode{KEY_LEFT}),
    same(Uc::Right, EvdevCode{KEY_RIGHT}),
    same(Uc::Select, EvdevCode{KEY_ENTER}),
    {Uc::RootMenu, EvdevCode{KEY_BACK}, EvdevCode{KEY_MENU}},
    {Uc::Exit, EvdevCode{KEY_BACK}, EvdevCode{KEY_MENU}},
    same(Uc::Play, EvdevCode{KEY_SPACE}),
    same(Uc::Pause, EvdevCode{KEY_SPACE}),
    same(Uc::Stop, EvdevCode{KEY_ESC}),
    same(Uc::Rewind, EvdevCode{KEY_BACKSPACE}),
    same(Uc::FastForward, EvdevCode{KEY_TAB}),
    same(Uc::Number0, EvdevCode{KEY_0}),
    same(Uc::Number1, EvdevCode{KEY_1}),
    same(Uc::Number2, EvdevCode{KEY_2}),
    same(Uc::Number3, EvdevCode{KEY_3}),
    same(Uc::Number4, EvdevCode{KEY_4}),
    same(Uc::Number5, EvdevCode{KEY_5}),
    same(Uc::Number6, EvdevCode{KEY_6}),
    same(Uc::Number7, EvdevCode{KEY_7}),
    same(Uc::Number8, EvdevCode{KEY_8}),
    same(Uc::Number9, EvdevCode{KEY_9}),
    {Uc::F1Blue, EvdevCode{KEY_F11}, EvdevCode{KEY_F1}},
    {Uc::F2Red, EvdevCode{KEY_MENU}, EvdevCode{KEY_F2}},
    {Uc::F3Green, EvdevCode{KEY_MINUS}, EvdevCode{KEY_F3}},
    {Uc::F4Yellow, EvdevCode{KEY_EQUAL}, EvdevCode{KEY_F4}},
    {Uc::ChannelUp, EvdevCode{KEY_EQUAL}, EvdevCode{KEY_PAGEUP}},
    {Uc::ChannelDown, EvdevCode{KEY_MINUS}, EvdevCode{KEY_PAGEDOWN}},
};

[[nodiscard]] CecMessage frame(
    CecRoute r,
    CecOpcode op,
    std::initializer_list<std::uint8_t> payload
) noexcept {
    CecMessage m{};
    m.route = r;
    m.opcode = op;
    const std::size_t n = std::min(payload.size(), m.data.size());
    std::copy_n(payload.begin(), n, m.data.begin());
    m.length = CecLength::with_payload(n);
    return m;
}

enum class DeviceType : std::uint8_t { Playback = 4 };
enum class Version : std::uint8_t { Cec14 = 5 };
enum class PowerStatus : std::uint8_t { On = 0 };
enum class MenuState : std::uint8_t { Activated = 0 };

[[nodiscard]] constexpr std::uint8_t operand_of(DeviceType t) noexcept {
    return std::to_underlying(t);
}

[[nodiscard]] constexpr std::uint8_t operand_of(Version v) noexcept {
    return std::to_underlying(v);
}

[[nodiscard]] constexpr std::uint8_t operand_of(PowerStatus s) noexcept {
    return std::to_underlying(s);
}

[[nodiscard]] constexpr std::uint8_t operand_of(MenuState s) noexcept {
    return std::to_underlying(s);
}

constexpr std::array<std::uint8_t, 3> kVendorId = {0x00, 0x0C, 0x03};

}

CecPhysicalAddress cec_physical_address(std::span<const std::byte> edid) noexcept {
    if (const auto pa = strict_address(edid))
        return *pa;
    return loose_address(edid).value_or(CecPhysicalAddress::none());
}

CecLogicalAddress cec_logical_address(CecPhysicalAddress pa) noexcept {
    return pa.playback_address();
}

std::optional<CecKeyChoice> cec_key_of(CecUserControl code) noexcept {
    for (const KeyRow& row : kKeys) {
        if (row.code == code)
            return CecKeyChoice{row.with_menu, row.without_menu};
    }
    return std::nullopt;
}

namespace cec_frames {

CecMessage active_source(CecRoute r, CecPhysicalAddress pa) noexcept {
    const auto [high, low] = pa.wire();
    return frame(r, CecOpcode::ActiveSource, {high, low});
}

CecMessage request_active_source(CecRoute r) noexcept {
    return frame(r, CecOpcode::RequestActiveSource, {});
}

CecMessage image_view_on(CecRoute r) noexcept {
    return frame(r, CecOpcode::ImageViewOn, {});
}

CecMessage standby(CecRoute r) noexcept {
    return frame(r, CecOpcode::Standby, {});
}

CecMessage report_physical_address(CecRoute r, CecPhysicalAddress pa) noexcept {
    const auto [high, low] = pa.wire();
    return frame(
        r,
        CecOpcode::ReportPhysicalAddress,
        {high, low, operand_of(DeviceType::Playback)}
    );
}

CecMessage set_osd_name(CecRoute r, std::string_view name) noexcept {
    CecMessage m = frame(r, CecOpcode::SetOsdName, {});
    const std::span<const std::uint8_t> bytes = infra::text_bytes<const std::uint8_t>(name);
    const std::size_t n = std::min(bytes.size(), m.data.size());
    std::ranges::copy(bytes.first(n), m.data.begin());
    m.length = CecLength::with_payload(n);
    return m;
}

CecMessage device_vendor_id(CecRoute r) noexcept {
    CecMessage m = frame(r, CecOpcode::DeviceVendorId, {});
    std::ranges::copy(kVendorId, m.data.begin());
    m.length = CecLength::with_payload(kVendorId.size());
    return m;
}

CecMessage cec_version(CecRoute r) noexcept {
    return frame(r, CecOpcode::CecVersion, {operand_of(Version::Cec14)});
}

CecMessage report_power_status(CecRoute r) noexcept {
    return frame(r, CecOpcode::ReportPowerStatus, {operand_of(PowerStatus::On)});
}

CecMessage menu_status(CecRoute r) noexcept {
    return frame(r, CecOpcode::MenuStatus, {operand_of(MenuState::Activated)});
}

}

}
