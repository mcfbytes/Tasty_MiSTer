// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cores/mac/sonic_pair.h"
#include "cores/mac/sonic_word.h"
#include "infra/seat.h"

namespace mister::cores::mac {

enum class SonicReg : std::uint8_t {
    Cr = 0x00,
    Dcr,
    Rcr,
    Tcr,
    Imr,
    Isr,
    Utda,
    Ctda,
    Tps,
    Tfc,
    Tsa0,
    Tsa1,
    Tfs,
    Urda,
    Crda,
    Crba0,
    Crba1,
    Rbwc0,
    Rbwc1,
    Eobc,
    Urra,
    Rsa,
    Rea,
    Rrp,
    Rwp,
    Trba0,
    Trba1,
    Tbwc0,
    Tbwc1,
    Addr0,
    Addr1,
    Llfa,
    Ttda,
    Cep,
    Cap2,
    Cap1,
    Cap0,
    Ce,
    Cdp,
    Cdc,
    Sr,
    Wt0,
    Wt1,
    Rsc,
    Crct,
    Faet,
    Mpt,
    Mdt,
    Dcr2 = 0x3F,
};

inline constexpr std::size_t kSonicRegisters = 64;

struct SonicBits {
    struct Cr {
        static constexpr SonicWord kHtx{0x0001};
        static constexpr SonicWord kTxp{0x0002};
        static constexpr SonicWord kRxdis{0x0004};
        static constexpr SonicWord kRxen{0x0008};
        static constexpr SonicWord kStp{0x0010};
        static constexpr SonicWord kSt{0x0020};
        static constexpr SonicWord kRst{0x0080};
        static constexpr SonicWord kRrra{0x0100};
        static constexpr SonicWord kLcam{0x0200};
    };

    struct Dcr {
        static constexpr SonicWord kDw{0x0020};
        static constexpr SonicWord kLbr{0x2000};
        static constexpr SonicWord kExbus{0x8000};
    };

    struct Rcr {
        static constexpr SonicWord kPrx{0x0001};
        static constexpr SonicWord kLbk{0x0002};
        static constexpr SonicWord kFaer{0x0004};
        static constexpr SonicWord kCrcr{0x0008};
        static constexpr SonicWord kLpkt{0x0040};
        static constexpr SonicWord kBc{0x0080};
        static constexpr SonicWord kMc{0x0100};
        static constexpr SonicWord kLb{0x0600};
        static constexpr SonicWord kAmc{0x0800};
        static constexpr SonicWord kPro{0x1000};
        static constexpr SonicWord kBrd{0x2000};
        static constexpr SonicWord kRnt{0x4000};
    };

    struct Tcr {
        static constexpr SonicWord kPtx{0x0001};
        static constexpr SonicWord kBcm{0x0002};
        static constexpr SonicWord kTps{0x07FF};
        static constexpr SonicWord kNcrs{0x0100};
        static constexpr SonicWord kTpc{0xF000};
        static constexpr SonicWord kPint{0x8000};
    };

    struct Isr {
        static constexpr SonicWord kRbe{0x0020};
        static constexpr SonicWord kRde{0x0040};
        static constexpr SonicWord kTc{0x0080};
        static constexpr SonicWord kTxdn{0x0200};
        static constexpr SonicWord kPktrx{0x0400};
        static constexpr SonicWord kPint{0x0800};
        static constexpr SonicWord kLcd{0x1000};

        static constexpr SonicWord kLine{0x7FFF};
    };

    static constexpr SonicWord kEndOfList{0x0001};
};

inline constexpr std::array<std::uint16_t, kSonicRegisters> kSonicWriteMask{
    0x03bf, 0xbfff, 0xfe00, 0xf000, 0x7fff, 0x7fff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xfffe,
    0xfffe, 0xfffe, 0xfffe, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
    0x000f, 0x0000, 0x0000, 0x0000, 0xffff, 0xfffe, 0x001f, 0x0000, 0xffff, 0xffff, 0xffff,
    0xffff, 0xffff, 0xffff, 0x0000, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
    0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xf017,
};

using SonicShadows = std::array<SonicWord, kSonicRegisters>;

class SonicRegisterFile {
    TASTY_SEAT_RESIDENT(Nic);

public:
    [[nodiscard]] SonicWord operator[](SonicReg r) const noexcept { return words_[place(r)]; }

    void set(SonicReg r, SonicWord w) noexcept { words_[place(r)] = w; }

    void set_bits(SonicReg r, SonicWord bits) noexcept { set(r, (*this)[r].with(bits)); }

    void clear_bits(SonicReg r, SonicWord bits) noexcept { set(r, (*this)[r].without(bits)); }

    void write_masked(SonicReg r, SonicWord data) noexcept {
        const SonicWord mask = mask_of(r);
        set(r, (*this)[r].without(mask).with(data.masked(mask)));
    }

    [[nodiscard]] static constexpr SonicWord mask_of(SonicReg r) noexcept {
        return SonicWord{kSonicWriteMask[place(r)]};
    }

    [[nodiscard]] SonicPair pair(SonicReg low, SonicReg high) const noexcept {
        return SonicPair{.low = (*this)[low], .high = (*this)[high]};
    }

    void set_pair(SonicReg low, SonicReg high, SonicPair p) noexcept {
        set(low, p.low);
        set(high, p.high);
    }

    void clear() noexcept { words_ = SonicShadows{}; }

    [[nodiscard]] const SonicShadows& words() const noexcept { return words_; }

private:
    [[nodiscard]] static constexpr std::size_t place(SonicReg r) noexcept {
        return static_cast<std::size_t>(r) % kSonicRegisters;
    }

    SonicShadows words_{};
};

}
