// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "cores/n64/n64_system_type.h"
#include "svc/types.h"

namespace mister::cores::n64 {

struct Ipl3Row {
    svc::Crc32 crc{};
    Cic ntsc = Cic::Unknown;
    Cic pal = Cic::Unknown;
    SystemType force = SystemType::Unknown;
    std::string_view provenance{};
};

inline constexpr std::array<Ipl3Row, 48> kIpl3Table = {{
    {svc::Crc32{0x90bb6cb5}, Cic::Nus6102, Cic::Nus7101, SystemType::Unknown, "CIC-6102/7101 IPL3"},
    {svc::Crc32{0x51b6203c},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "NOP:ed out CRC check"},
    {svc::Crc32{0xb98ced9a},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "HW1 IPL3 (Mirror House, iQue)"},
    {svc::Crc32{0xcd19fef1},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "IPL3 re-assembled with the GNU assembler (iQue)"},
    {svc::Crc32{0x65f63844},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "hcs64's CIC-6102 IPL3 replacement"},
    {svc::Crc32{0xd47bcc94},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_prod r0"},
    {svc::Crc32{0x2e264bdf},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_dev r0"},
    {svc::Crc32{0x607478f4},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_prod r1"},
    {svc::Crc32{0x8cc97201},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_prod r2"},
    {svc::Crc32{0x1bf5705a},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_prod r3"},
    {svc::Crc32{0xb364bc58},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_compat r4"},
    {svc::Crc32{0x9a5bb9aa},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_prod r5"},
    {svc::Crc32{0x02cdea0e},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_compat r5"},
    {svc::Crc32{0xf332e111},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_prod r6"},
    {svc::Crc32{0xc36199c4},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_compat r6"},
    {svc::Crc32{0xb531bde6},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_prod r7"},
    {svc::Crc32{0xaabeb54e},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_compat r7"},
    {svc::Crc32{0x345e1229},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_prod r8"},
    {svc::Crc32{0x9dda2d36},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_compat r8"},
    {svc::Crc32{0xef76c372},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_prod r9"},
    {svc::Crc32{0x498b2f65},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_compat r9"},
    {svc::Crc32{0x86472013},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_prod r10"},
    {svc::Crc32{0x971e77d3},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_dev r10"},
    {svc::Crc32{0xe2d9b974},
     Cic::Nus6102,
     Cic::Nus7101,
     SystemType::Unknown,
     "Libdragon ipl3_compat r10"},
    {svc::Crc32{0x6d089c64}, Cic::Nus6102, Cic::Nus7101, SystemType::Unknown, "Homebrew / Hack"},
    {svc::Crc32{0xb3b8ab39}, Cic::Nus6102, Cic::Nus7101, SystemType::Unknown, "Homebrew / Hack"},
    {svc::Crc32{0xb814477b}, Cic::Nus6102, Cic::Nus7101, SystemType::Unknown, "Homebrew / Hack"},
    {svc::Crc32{0xcfb39b3c}, Cic::Nus6102, Cic::Nus7101, SystemType::Unknown, "Homebrew / Hack"},
    {svc::Crc32{0xc59d2f67}, Cic::Nus6102, Cic::Nus7101, SystemType::Unknown, "Homebrew / Hack"},
    {svc::Crc32{0x009e9ea3},
     Cic::Nus7102,
     Cic::Nus7102,
     SystemType::Pal,
     "CIC-7102 IPL3 (Lylat Wars)"},
    {svc::Crc32{0x3c283826}, Cic::Nus7102, Cic::Nus7102, SystemType::Pal, "NOP:ed out CRC check"},
    {svc::Crc32{0x6170a4a1},
     Cic::Nus6101,
     Cic::Nus6101,
     SystemType::Ntsc,
     "CIC-6101 IPL3 (Star Fox)"},
    {svc::Crc32{0x67ee130d}, Cic::Nus6101, Cic::Nus6101, SystemType::Ntsc, "NOP:ed out CRC check"},
    {svc::Crc32{0x0b050ee0}, Cic::Nus6103, Cic::Nus7103, SystemType::Unknown, "CIC-x103 IPL3"},
    {svc::Crc32{0x9ce7c6e5},
     Cic::Nus6103,
     Cic::Nus7103,
     SystemType::Unknown,
     "NOP:ed out CRC check"},
    {svc::Crc32{0xe71c2766},
     Cic::Nus6103,
     Cic::Nus7103,
     SystemType::Unknown,
     "All zeros bar font (iQue Paper Mario)"},
    {svc::Crc32{0x98bc2c86}, Cic::Nus6105, Cic::Nus7105, SystemType::Unknown, "CIC-x105 IPL3"},
    {svc::Crc32{0x5f8df1aa},
     Cic::Nus6105,
     Cic::Nus7105,
     SystemType::Unknown,
     "NOP:ed out CRC check"},
    {svc::Crc32{0xacc8580a}, Cic::Nus6106, Cic::Nus7106, SystemType::Unknown, "CIC-x106 IPL3"},
    {svc::Crc32{0x0e018159},
     Cic::Nus5167,
     Cic::Nus5167,
     SystemType::Unknown,
     "Zoinkity's 64DD hacks"},
    {svc::Crc32{0x0c965795},
     Cic::Nus8303,
     Cic::Nus8303,
     SystemType::Unknown,
     "NDDJ2: Retail 64DD v1.2"},
    {svc::Crc32{0xbc605d0a}, Cic::Nus8303, Cic::Nus8303, SystemType::Unknown, "Beta 1.0"},
    {svc::Crc32{0x502c4466}, Cic::Nus8303, Cic::Nus8303, SystemType::Unknown, "Beta 1.1"},
    {svc::Crc32{0x10c68b18}, Cic::Nus8401, Cic::Nus8401, SystemType::Unknown, "NDXJ0: Dev 64DD"},
    {svc::Crc32{0x8feba21e},
     Cic::NusDdus,
     Cic::NusDdus,
     SystemType::Unknown,
     "NDDE0: Dev 64DD (USA, Prototype)"},
    {svc::Crc32{0x587bd543}, Cic::Nus5101, Cic::Nus5101, SystemType::Unknown, "CIC-5101 IPL3"},
    {svc::Crc32{0xe351f733},
     Cic::Nus5101,
     Cic::Nus5101,
     SystemType::Unknown,
     "Kuru Kuru Fever etc."},
    {svc::Crc32{0x3b46348c}, Cic::Nus5101, Cic::Nus5101, SystemType::Unknown, "Tower & Shaft"},
}};

consteval bool ipl3_signatures_are_distinct() {
    for (std::size_t i = 0; i < kIpl3Table.size(); ++i) {
        if (!kIpl3Table[i].crc.declared())
            return false;
        for (std::size_t j = i + 1; j < kIpl3Table.size(); ++j)
            if (kIpl3Table[i].crc == kIpl3Table[j].crc)
                return false;
    }
    return true;
}

static_assert(ipl3_signatures_are_distinct(), "an IPL3 signature names one CIC, and is never zero");

inline constexpr Ipl3Row kIpl3Default{
    {},
    Cic::Nus6102,
    Cic::Nus7101,
    SystemType::Unknown,
    "unknown signature, uses default"
};

[[nodiscard]] constexpr const Ipl3Row* find_ipl3(svc::Crc32 crc) noexcept {
    for (const auto& row : kIpl3Table)
        if (row.crc == crc)
            return &row;
    return nullptr;
}

}
