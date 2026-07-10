#include <iomanip>
#include <iostream>
#include <vector>

#include <verilated.h>
#include <verilated_vcd_c.h>

#include "VPosit_16_2_Decoder.h"

#include <bitset>

vluint64_t sim_time = 0;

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
          << "S "
          << "Z "
          << "N "
          << "Regime(15)        "
          << "Exp "
          << "Fraction(12)\n";

    std::cout << "------------------------------------------------------------\n";

    for (auto value : tests)
    {
        dut.posit_in = value;

        dut.eval();
        trace.dump(sim_time++);

        std::cout
            << std::bitset<16>(value) << "  "
            << int(dut.sign)    << "  "
            << int(dut.isZero)  << "  "
            << int(dut.isNaR)   << "  "
            << std::bitset<15>(dut.regime) << "  "
            << std::bitset<2>(dut.exponent) << "  "
            << std::bitset<12>(dut.fraction)
            << '\n';
    }

    trace.close();

    return 0;
}