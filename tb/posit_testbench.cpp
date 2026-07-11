#include <iomanip>
#include <iostream>
#include <vector>
#include <cstdint>

#include <verilated.h>
#include <verilated_vcd_c.h>

#include "VPosit_16_2_Decoder.h"

#include <bitset>

vluint64_t sim_time = 0;

// -----------------------------------------------------------------------
// Golden reference model (independent, straightforward bit-scan — not
// reusing the RTL's LOD structure) for posit16,2 decoding.
// -----------------------------------------------------------------------
struct Expected {
    bool     sign;
    bool     isZero;
    bool     isNaR;
    uint16_t regime;    // 15-bit value
    uint8_t  exponent;  // 2-bit value
    uint16_t fraction;  // 12-bit value
};

Expected golden_decode(uint16_t value)
{
    Expected e{};

    e.sign   = (value >> 15) & 0x1;
    e.isZero = (value == 0x0000);
    e.isNaR  = (value == 0x8000);

    bool run_bit = (value >> 14) & 0x1;

    // Scan bits 13 downto 0 for the first bit that differs from run_bit
    bool    terminated = false;
    int     term_pos    = -1;
    for (int i = 13; i >= 0; --i) {
        bool b = (value >> i) & 0x1;
        if (b != run_bit) {
            terminated = true;
            term_pos   = i;
            break;
        }
    }

    int run_len = terminated ? (14 - term_pos) : 15;

    int16_t k;
    if (run_bit)
        k = static_cast<int16_t>(run_len - 1);
    else
        k = static_cast<int16_t>(-run_len);

    int regime_len = terminated ? (run_len + 1) : run_len;

    // regime = {{3{k[15]}}, k[11:0]}  -> sign-extended 15-bit result.
    // k is always small enough (-16..14) to fit in 12 signed bits, so this
    // is just k's low 15 bits in two's complement form.
    e.regime = static_cast<uint16_t>(k) & 0x7FFF;

    uint16_t remainder = value & 0x7FFF;              // posit_in[14:0]
    uint16_t shifted   = static_cast<uint16_t>((remainder << regime_len) & 0x7FFF);

    e.exponent = (shifted >> 13) & 0x3;
    e.fraction = (shifted >> 1) & 0xFFF;

    return e;
}

// -----------------------------------------------------------------------

int main(int argc, char **argv)
{
    Verilated::commandArgs(argc, argv);
    Verilated::traceEverOn(true);

    VPosit_16_2_Decoder dut;

    VerilatedVcdC trace;
    dut.trace(&trace, 5);
    trace.open("posit_decoder.vcd");

    std::vector<uint16_t> tests = {
        0x0000,
        0x8000,
        0x4000,
        0x2000,
        0x1000,
        0x0800,
        0x7FFF,
        0xFFFF,
        0x5555,
        0xAAAA,
        0x1234,
        0xFEDC,
        0b0110011000011000
    };

    std::cout << "Input (16 bits)      "
              << "S Z N "
              << "Regime(15)        "
              << "Exp "
              << "Fraction(12)      "
              << "Result\n";

    std::cout << "----------------------------------------------------------------------\n";

    int pass_count = 0;
    int fail_count = 0;

    for (auto value : tests)
    {
        dut.posit_in = value;

        dut.eval();
        trace.dump(sim_time++);

        Expected exp = golden_decode(value);

        bool sign_ok     = (int(dut.sign)     == int(exp.sign));
        bool zero_ok     = (int(dut.isZero)   == int(exp.isZero));
        bool nar_ok      = (int(dut.isNaR)    == int(exp.isNaR));
        bool regime_ok   = (uint16_t(dut.regime)   == exp.regime);
        bool exponent_ok = (uint8_t(dut.exponent)  == exp.exponent);
        bool fraction_ok = (uint16_t(dut.fraction) == exp.fraction);

        bool all_ok = sign_ok && zero_ok && nar_ok &&
                      regime_ok && exponent_ok && fraction_ok;

        if (all_ok) ++pass_count; else ++fail_count;

        std::cout
            << std::bitset<16>(value) << "  "
            << int(dut.sign)    << " "
            << int(dut.isZero)  << " "
            << int(dut.isNaR)   << " "
            << std::bitset<15>(dut.regime) << "  "
            << std::bitset<2>(dut.exponent) << "  "
            << std::bitset<12>(dut.fraction) << "  "
            << (all_ok ? "PASS" : "FAIL")
            << '\n';

        if (!all_ok) {
            std::cout << "    -> mismatch details:";
            if (!sign_ok)     std::cout << " sign(exp="     << exp.sign     << ")";
            if (!zero_ok)     std::cout << " isZero(exp="   << exp.isZero   << ")";
            if (!nar_ok)      std::cout << " isNaR(exp="    << exp.isNaR    << ")";
            if (!regime_ok)   std::cout << " regime(exp="   << std::bitset<15>(exp.regime)   << ")";
            if (!exponent_ok) std::cout << " exponent(exp=" << std::bitset<2>(exp.exponent)  << ")";
            if (!fraction_ok) std::cout << " fraction(exp=" << std::bitset<12>(exp.fraction) << ")";
            std::cout << '\n';
        }
    }

    std::cout << "----------------------------------------------------------------------\n";
    std::cout << "Total: " << tests.size()
              << "  Passed: " << pass_count
              << "  Failed: " << fail_count << '\n';

    trace.close();

    return fail_count == 0 ? 0 : 1;
}