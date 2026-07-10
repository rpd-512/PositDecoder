#ifndef GATE_INFO_H
#define GATE_INFO_H

#include "types.h"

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

class Gate
{
public:

    GateType type;
    std::vector<int> inputs;

    Gate(GateType gateType,
         const std::vector<int>& gateInputs)
        : type(gateType),
          inputs(gateInputs)
    {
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