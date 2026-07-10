#include "cgp_utils.h"

// ============================================================================
// CGP search for a smaller LOD4 than the hand-derived NOR+INV+AND+OR
// circuit (area 20.0192, see chat derivation). Target behavior, from the
// original Verilog:
//
//   casez (in)
//       4'b1???: out = 2'b11;
//       4'b01??: out = 2'b10;
//       4'b001?: out = 2'b01;
//       4'b0001: out = 2'b00;
//       default: out = 2'b00; // in == 4'b0000
//   endcase
//
// i.e. out is independent of in[0]; only in[3:1] determine the result.
// ============================================================================

// Signal index convention used everywhere in cgp_utils.h: index k < 4 is
// primary input in[k]. We map k=0->in[0], k=1->in[1], k=2->in[2], k=3->in[3],
// so a combo counter c in 0..15 gives in[k] = bit k of c directly.
static std::vector<TestVector> build_truth_table()
{
    std::vector<TestVector> table;
    table.reserve(16);

    for (int combo = 0; combo < 16; ++combo)
    {
        bool in0 = (combo >> 0) & 1;
        bool in1 = (combo >> 1) & 1;
        bool in2 = (combo >> 2) & 1;
        bool in3 = (combo >> 3) & 1;

        bool out1, out0;
        if (in3)            { out1 = true;  out0 = true;  }
        else if (in2)       { out1 = true;  out0 = false; }
        else if (in1)       { out1 = false; out0 = true;  }
        else /* in0 or 0 */ { out1 = false; out0 = false; }

        TestVector tv;
        tv.in       = { in0, in1, in2, in3 };
        tv.expected = { out1, out0 }; // expected[0]=out[1], expected[1]=out[0]
        table.push_back(tv);
    }
    return table;
}

static std::string signal_name(int signal_idx)
{
    if (signal_idx < NUM_INPUTS)
        return "in" + std::to_string(signal_idx);
    return "n" + std::to_string(signal_idx - NUM_INPUTS);
}

static void print_circuit(const Individual& best)
{
    ExtractedCircuit circuit = extract_circuit(best);

    std::cout << "\n--- Evolved circuit (" << circuit.gates.size()
              << " active gate" << (circuit.gates.size() == 1 ? "" : "s")
              << ", area = " << circuit.area << ") ---\n";

    for (size_t j = 0; j < circuit.gates.size(); ++j)
    {
        const Gate& g = circuit.gates[j];
        int arity = gate_arity(g.type);
        std::string out_name = signal_name(circuit.gate_signal[j]);

        std::cout << "  " << out_name << " = " << GetGateInfo(g.type).name << "(";
        for (int k = 0; k < arity; ++k)
        {
            std::cout << signal_name(g.inputs[k]);
            if (k + 1 < arity) std::cout << ", ";
        }
        std::cout << ")\n";
    }

    std::cout << "  out[1] = " << signal_name(circuit.outputs[0]) << "\n";
    std::cout << "  out[0] = " << signal_name(circuit.outputs[1]) << "\n";
}

// Brute-force re-check of the *evolved* individual against all 16 input
// combinations, independent of the fitness bookkeeping used during search.
// This is the thing that actually matters: fitness scores can't be trusted
// blindly, so we re-simulate from scratch and print PASS/FAIL per row.
static bool verify(const Individual& best, const std::vector<TestVector>& table)
{
    bool all_pass = true;
    std::cout << "\n--- Verification against all 16 input combinations ---\n";
    std::cout << "in3 in2 in1 in0 | out1 out0 | expected | \n";

    for (const auto& tv : table)
    {
        std::array<bool, NUM_OUTPUTS> actual = get_outputs(best, tv.in);
        bool pass = (actual[0] == tv.expected[0]) && (actual[1] == tv.expected[1]);
        all_pass &= pass;

        std::cout << "  " << tv.in[3] << "   " << tv.in[2] << "   "
                  << tv.in[1] << "   " << tv.in[0] << "   |   "
                  << actual[0] << "    " << actual[1] << "   |    "
                  << tv.expected[0] << tv.expected[1]
                  << "    | " << (pass ? "PASS" : "FAIL") << "\n";
    }
    return all_pass;
}

int main(int argc, char** argv)
{
    const int    NUM_GENERATIONS = (argc > 1) ? std::atoi(argv[1]) : 200000;
    const int    LAMBDA          = 4;     // classic CGP (1+4)-ES
    const double MUTATION_RATE   = 0.06;  // per-gene mutation probability

    std::vector<TestVector> truth_table = build_truth_table();

    Individual parent      = random_individual();
    Fitness    parent_fit  = evaluate_fitness(parent, truth_table);

    const int total_bits = NUM_OUTPUTS * static_cast<int>(truth_table.size()); // 32

    int last_improvement_gen = 0;

    for (int gen = 1; gen <= NUM_GENERATIONS; ++gen)
    {
        for (int l = 0; l < LAMBDA; ++l)
        {
            Individual child     = mutate(parent, MUTATION_RATE);
            Fitness    child_fit = evaluate_fitness(child, truth_table);

            // Prefer strictly better offspring; on an exact tie, still take
            // the offspring (neutral drift). This is standard CGP practice:
            // neutral genetic drift across equally-fit genotypes is what
            // lets the search wander into new areas of the search space and
            // is a major reason CGP works better with it than without.
            bool tie = (child_fit.correct_bits == parent_fit.correct_bits) &&
                       (child_fit.area == parent_fit.area);

            if (is_better(child_fit, parent_fit) || tie)
            {
                if (is_better(child_fit, parent_fit))
                    last_improvement_gen = gen;
                parent     = child;
                parent_fit = child_fit;
            }
        }

        if (gen % 5000 == 0 || gen == NUM_GENERATIONS)
        {
            std::cout << "gen " << gen
                      << "  correct=" << parent_fit.correct_bits << "/" << total_bits
                      << "  area=" << parent_fit.area
                      << "  (last improvement: gen " << last_improvement_gen << ")\n";
        }
    }

    std::cout << "\n============================================\n";
    std::cout << "Best fitness: " << parent_fit.correct_bits << "/" << total_bits
              << " correct, area = " << parent_fit.area << "\n";

    if (parent_fit.correct_bits != total_bits)
    {
        std::cout << "WARNING: search did not find a fully correct circuit. "
                     "Try increasing NUM_GENERATIONS or NUM_NODES.\n";
    }

    print_circuit(parent);
    bool ok = verify(parent, truth_table);

    std::cout << "\nOverall: " << (ok ? "ALL 16 COMBINATIONS PASS" : "MISMATCHES FOUND") << "\n";
    std::cout << "Baseline (hand-derived NOR+INV+AND+OR): 20.0192\n";
    std::cout << "Evolved circuit area:                   " << parent_fit.area << "\n";

    return ok ? 0 : 1;
}