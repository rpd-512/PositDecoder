#ifndef GATE_INFO_H
#define GATE_INFO_H

#include "types.h"
#include "random_utils.h"

enum class GateType
{
    AND,
    OR,
    XOR,
    NAND,
    NOR,
    XNOR,
    INV,
    MUX2
};

struct GateInfo
{
    GateType type;
    std::string name;
    std::uint8_t inputs;
    double area;              // Filled from Liberty/SKY130 later
};

inline const std::unordered_map<GateType, GateInfo> GateLibrary =
{
    {
        GateType::AND,
        { GateType::AND, "AND", 2, 6.2560000000 }
    },
    {
        GateType::OR,
        { GateType::OR, "OR", 2, 6.2560000000 }
    },
    {
        GateType::XOR,
        { GateType::XOR, "XOR", 2, 8.7584000000 }
    },
    {
        GateType::NAND,
        { GateType::NAND, "NAND", 2, 3.7536000000 }
    },
    {
        GateType::NOR,
        { GateType::NOR, "NOR", 2, 3.7536000000 }
    },
    {
        GateType::XNOR,
        { GateType::XNOR, "XNOR", 2, 8.7584000000 }
    },
    {
        GateType::INV,
        { GateType::INV, "INV", 1, 3.7536000000 }
    },
    {
        GateType::MUX2,
        { GateType::MUX2, "MUX2", 3, 11.260800000 }
    }
};

inline const GateInfo& GetGateInfo(GateType type)
{
    return GateLibrary.at(type);
}

// Fixed vs. the original stub:
//   - `std::vector<int, 3> inputs;` is not valid C++: a vector's second
//     template parameter is an Allocator type, not a fixed size. This is
//     replaced with std::array<int, 3>, matching the connection-slot
//     representation used by Node in cgp_utils.h (max arity is 3, for MUX2).
//   - `string gate_id;` relied on the ambient `using namespace std;` now
//     centralized in types.h; left as-is since that convention is now
//     established there, but written as std::string here for clarity.
//
// NOTE ON USAGE: Gate is the *phenotype* representation used only when
// printing/exporting a finished circuit (its constructor calls
// random_string(6) to mint a gate_id every time it's built, which is far
// too costly to do millions of times during CGP evolution). The genotype
// used during the actual search is the lighter-weight Node struct in
// cgp_utils.h, which carries no id and does no allocation beyond a fixed
// array. Only the *active* nodes of a finished, evolved individual get
// converted into Gate objects, once, at the end.
class Gate
{
public:
    std::string gate_id;
    GateType type;
    std::array<int, 3> inputs;

    Gate(GateType gateType, const std::array<int, 3>& gateInputs)
        : type(gateType),
          inputs(gateInputs)
    {
        gate_id = random_string(6);
    }

    bool evaluate(const std::vector<bool>& signals) const
    {
        switch (type)
        {
        case GateType::AND:
            return signals[inputs[0]] &&
                   signals[inputs[1]];

        case GateType::OR:
            return signals[inputs[0]] ||
                   signals[inputs[1]];

        case GateType::XOR:
            return signals[inputs[0]] ^
                   signals[inputs[1]];

        case GateType::NAND:
            return !(signals[inputs[0]] &&
                     signals[inputs[1]]);

        case GateType::NOR:
            return !(signals[inputs[0]] ||
                     signals[inputs[1]]);

        case GateType::XNOR:
            return !(signals[inputs[0]] ^
                     signals[inputs[1]]);

        case GateType::INV:
            return !signals[inputs[0]];

        case GateType::MUX2:
        {
            bool a   = signals[inputs[0]];
            bool b   = signals[inputs[1]];
            bool sel = signals[inputs[2]];

            return sel ? b : a;
        }

        default:
            throw std::runtime_error("Unknown gate type.");
        }
    }
};

#endif // GATE_INFO_H