#ifndef CGP_UTILS_H
#define CGP_UTILS_H

#include "gate_info.h"

// ============================================================================
// CGP (Cartesian Genetic Programming) representation for evolving small
// combinational circuits, applied here to searching for a smaller LOD4
// (4-input leading-one/leading-digit detector, 2-bit priority-encoded
// output) than the 4-gate hand-derived version (NOR+INV+AND+OR, 20.0192
// area units).
//
// Signal indexing convention (used throughout this file):
//   Signals 0 .. NUM_INPUTS-1            = primary circuit inputs
//   Signals NUM_INPUTS .. NUM_INPUTS+NUM_NODES-1
//                                         = outputs of node (i - NUM_INPUTS)
// A node at genotype position i may only reference signals with index
// < NUM_INPUTS + i (i.e. primary inputs or strictly earlier nodes), which
// guarantees the genotype is always a feed-forward, acyclic circuit and can
// be simulated by evaluating nodes in index order with no separate
// topological sort.
// ============================================================================

constexpr int NUM_INPUTS  = 4;   // in[3], in[2], in[1], in[0]
constexpr int NUM_OUTPUTS = 2;   // out[1], out[0]

// Number of candidate gates available to the search. This is deliberately
// larger than the 4 gates needed by the hand-derived circuit so evolution
// has room to find a smaller (or equal) solution; unused nodes simply end
// up inactive and cost zero area (see mark_active / compute_area below).
constexpr int NUM_NODES = 12;

constexpr int GENOTYPE_INPUT_SLOTS = 3; // max gate arity in GateLibrary (MUX2)

// ----------------------------------------------------------------------
// Genotype element. Deliberately lightweight (no string id, no dynamic
// allocation) because millions of these get created/copied/mutated over
// the course of a run. Gate (in gate_info.h) is the corresponding
// *phenotype* object, built only once at the end for the winning circuit.
// ----------------------------------------------------------------------
struct Node
{
    GateType type;
    std::array<int, GENOTYPE_INPUT_SLOTS> inputs;
};

// A full candidate circuit: NUM_NODES genes plus NUM_OUTPUTS output genes,
// each output gene naming which signal (primary input or node output)
// drives that circuit output.
struct Individual
{
    std::array<Node, NUM_NODES> nodes;
    std::array<int, NUM_OUTPUTS> outputs;
};

// Fitness is compared lexicographically: correctness first (maximize),
// area second (minimize) -- so evolution only starts trading away
// correctness-improving mutations for area once it is already 100% correct.
struct Fitness
{
    int    correct_bits; // out of NUM_OUTPUTS * (number of test vectors)
    double area;
};

// true if `a` should be preferred over `b`.
inline bool is_better(const Fitness& a, const Fitness& b)
{
    if (a.correct_bits != b.correct_bits)
        return a.correct_bits > b.correct_bits;
    return a.area < b.area;
}

// ----------------------------------------------------------------------
// Gate arity / random gate helpers
// ----------------------------------------------------------------------
inline int gate_arity(GateType type)
{
    return GetGateInfo(type).inputs;
}

inline GateType random_gate_type()
{
    static const std::array<GateType, 8> kAllTypes = {
        GateType::AND, GateType::OR,  GateType::XOR, GateType::NAND,
        GateType::NOR, GateType::XNOR, GateType::INV, GateType::MUX2
    };
    return kAllTypes[randint(0, static_cast<int>(kAllTypes.size()) - 1)];
}

// A valid connection for node at genotype position `node_pos` is any
// signal strictly earlier than it: a primary input, or an earlier node's
// output. This is what keeps the circuit acyclic without extra bookkeeping.
inline int random_connection(int node_pos)
{
    int max_signal_exclusive = NUM_INPUTS + node_pos; // upper bound, exclusive
    return randint(0, max_signal_exclusive - 1);
}

// A valid connection for an *output* gene: anything in the whole circuit.
inline int random_output_connection()
{
    return randint(0, NUM_INPUTS + NUM_NODES - 1);
}

// ----------------------------------------------------------------------
// Random individual generation
// ----------------------------------------------------------------------
inline Individual random_individual()
{
    Individual ind{};
    for (int i = 0; i < NUM_NODES; ++i)
    {
        ind.nodes[i].type = random_gate_type();
        for (int k = 0; k < GENOTYPE_INPUT_SLOTS; ++k)
            ind.nodes[i].inputs[k] = random_connection(i);
    }
    for (int o = 0; o < NUM_OUTPUTS; ++o)
        ind.outputs[o] = random_output_connection();
    return ind;
}

// ----------------------------------------------------------------------
// Simulation
//
// evaluate_gate mirrors Gate::evaluate's truth-table logic, but works
// directly on bool values instead of indexing into a signals vector and
// instead of requiring a fully-constructed Gate object (which would mint
// a random gate_id on every call -- fine once for a final report, far too
// costly for the inner loop of an evolutionary search).
// ----------------------------------------------------------------------
inline bool evaluate_gate(GateType type, bool a, bool b, bool c)
{
    switch (type)
    {
        case GateType::AND:  return a && b;
        case GateType::OR:   return a || b;
        case GateType::XOR:  return a ^ b;
        case GateType::NAND: return !(a && b);
        case GateType::NOR:  return !(a || b);
        case GateType::XNOR: return !(a ^ b);
        case GateType::INV:  return !a;
        case GateType::MUX2: return c ? b : a;
        default:
            throw std::runtime_error("Unknown gate type.");
    }
}

// Simulates the whole circuit for one input vector and returns the full
// signal array (primary inputs followed by every node's output), so
// callers can look up any node or output by its signal index.
inline std::vector<bool> simulate(const Individual& ind,
                                   const std::array<bool, NUM_INPUTS>& in)
{
    std::vector<bool> signals(NUM_INPUTS + NUM_NODES, false);
    for (int i = 0; i < NUM_INPUTS; ++i)
        signals[i] = in[i];

    for (int i = 0; i < NUM_NODES; ++i)
    {
        const Node& n = ind.nodes[i];
        bool a = signals[n.inputs[0]];
        bool b = signals[n.inputs[1]];
        bool c = signals[n.inputs[2]];
        signals[NUM_INPUTS + i] = evaluate_gate(n.type, a, b, c);
    }
    return signals;
}

inline std::array<bool, NUM_OUTPUTS> get_outputs(const Individual& ind,
                                                  const std::array<bool, NUM_INPUTS>& in)
{
    std::vector<bool> signals = simulate(ind, in);
    std::array<bool, NUM_OUTPUTS> out{};
    for (int o = 0; o < NUM_OUTPUTS; ++o)
        out[o] = signals[ind.outputs[o]];
    return out;
}

// ----------------------------------------------------------------------
// Active-gate marking and area costing.
//
// CGP genotypes routinely contain nodes that no output gene depends on
// (evolutionary "junk"), and those nodes must not count toward area: they
// would never actually be present in a synthesized netlist. This does a
// simple backward reachability walk from the output genes.
// ----------------------------------------------------------------------
inline std::array<bool, NUM_NODES> mark_active(const Individual& ind)
{
    std::array<bool, NUM_NODES> active{};
    active.fill(false);

    std::vector<int> stack;
    for (int o : ind.outputs)
        if (o >= NUM_INPUTS)
            stack.push_back(o - NUM_INPUTS);

    while (!stack.empty())
    {
        int idx = stack.back();
        stack.pop_back();
        if (active[idx])
            continue;
        active[idx] = true;

        int arity = gate_arity(ind.nodes[idx].type);
        for (int k = 0; k < arity; ++k)
        {
            int in_idx = ind.nodes[idx].inputs[k];
            if (in_idx >= NUM_INPUTS)
                stack.push_back(in_idx - NUM_INPUTS);
        }
    }
    return active;
}

inline double compute_area(const Individual& ind)
{
    std::array<bool, NUM_NODES> active = mark_active(ind);
    double area = 0.0;
    for (int i = 0; i < NUM_NODES; ++i)
        if (active[i])
            area += GetGateInfo(ind.nodes[i].type).area;
    return area;
}

// ----------------------------------------------------------------------
// Fitness evaluation against a truth table.
//
// The truth table is passed in as a list of (input vector, expected
// output vector) pairs so main.cpp owns the LOD4-specific target function;
// cgp_utils.h itself stays circuit-generic.
// ----------------------------------------------------------------------
struct TestVector
{
    std::array<bool, NUM_INPUTS>  in;
    std::array<bool, NUM_OUTPUTS> expected;
};

inline Fitness evaluate_fitness(const Individual& ind,
                                 const std::vector<TestVector>& truth_table)
{
    int correct = 0;
    for (const auto& tv : truth_table)
    {
        std::array<bool, NUM_OUTPUTS> actual = get_outputs(ind, tv.in);
        for (int o = 0; o < NUM_OUTPUTS; ++o)
            if (actual[o] == tv.expected[o])
                ++correct;
    }
    // Area is only meaningful once a circuit is fully correct, but it's
    // cheap enough (bounded by NUM_NODES) to compute unconditionally and
    // let is_better() decide whether it matters yet.
    double area = compute_area(ind);
    return Fitness{correct, area};
}

// ----------------------------------------------------------------------
// Mutation. Point-mutates each gene (gate type, connections, and output
// genes) independently with probability `mutation_rate`. Connection
// mutations always produce a structurally valid (acyclic) gene, since
// random_connection()/random_output_connection() already respect the
// signal-index constraints described at the top of this file.
// ----------------------------------------------------------------------
inline Individual mutate(const Individual& parent, double mutation_rate)
{
    Individual child = parent;

    for (int i = 0; i < NUM_NODES; ++i)
    {
        if (uniform(0.0, 1.0) < mutation_rate)
            child.nodes[i].type = random_gate_type();

        for (int k = 0; k < GENOTYPE_INPUT_SLOTS; ++k)
            if (uniform(0.0, 1.0) < mutation_rate)
                child.nodes[i].inputs[k] = random_connection(i);
    }

    for (int o = 0; o < NUM_OUTPUTS; ++o)
        if (uniform(0.0, 1.0) < mutation_rate)
            child.outputs[o] = random_output_connection();

    return child;
}

// ----------------------------------------------------------------------
// Extracts the *active* portion of an evolved individual as a list of
// real Gate objects (with generated ids), suitable for printing/exporting
// a finished netlist. This is the one place Gate (from gate_info.h) gets
// constructed -- once, for the final answer, not during the search.
// ----------------------------------------------------------------------
struct ExtractedCircuit
{
    std::vector<Gate>      gates;        // active gates only, in evaluation order
    std::vector<int>       gate_signal;  // gate_signal[j] = signal index of gates[j]'s output
    std::array<int, NUM_OUTPUTS> outputs; // signal indices of the circuit outputs (unchanged)
    double                 area;
};

inline ExtractedCircuit extract_circuit(const Individual& ind)
{
    std::array<bool, NUM_NODES> active = mark_active(ind);

    ExtractedCircuit result;
    result.outputs = ind.outputs;
    result.area    = 0.0;

    for (int i = 0; i < NUM_NODES; ++i)
    {
        if (!active[i])
            continue;
        result.gates.emplace_back(ind.nodes[i].type, ind.nodes[i].inputs);
        result.gate_signal.push_back(NUM_INPUTS + i);
        result.area += GetGateInfo(ind.nodes[i].type).area;
    }
    return result;
}

#endif