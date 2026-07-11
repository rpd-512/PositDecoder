#include "cgp_utils.h"

#include <thread>
#include <mutex>
#include <atomic>
#include <vector>
#include <random>
#include <chrono>

// ============================================================================
// CGP search for a small LOD8 (8-bit leading-one detector) circuit.
// Target behavior, generalizing the original LOD4 casez:
//
//   casez (in)
//       8'b1???????: out = 3'b111;
//       8'b01??????: out = 3'b110;
//       8'b001?????: out = 3'b101;
//       8'b0001????: out = 3'b100;
//       8'b00001???: out = 3'b011;
//       8'b000001??: out = 3'b010;
//       8'b0000001?: out = 3'b001;
//       8'b00000001: out = 3'b000;
//       default:     out = 3'b000; // in == 8'b00000000
//   endcase
//
// i.e. out is independent of in[0]; only in[7:1] determine the result.
//
// The search additionally requires (via the inputs_used tier of Fitness,
// see cgp_utils.h) that the evolved circuit structurally depend on every
// one of in[7:1]. in[0] stays exempt since the spec above is a genuine
// don't-care on it -- forcing it to be "used" would only produce a
// functionally-vacuous wiring, since no correct circuit can actually
// depend on a bit the truth table never varies on.
//
// ----------------------------------------------------------------------
// PARALLELIZATION NOTE
// ----------------------------------------------------------------------
// This version runs an *island model*: N independent (1+4)-ES populations
// evolve concurrently on separate threads, each with its own RNG seed.
// Every MIGRATION_INTERVAL generations, each island compares its own
// parent against the best genome found so far *anywhere*, and adopts it
// if it's strictly better -- a cheap one-way migration that lets good
// building blocks spread without serializing the whole search. At the
// end, the best individual across all islands is reported.
//
// This relies on random_individual()/mutate() drawing from the
// thread_local mt19937 `gen` declared in random_utils.h, which self-seeds
// from std::random_device the first time each thread touches it -- so
// every island's RNG stream is already independent with no extra setup.
// ============================================================================

static std::vector<TestVector> build_truth_table()
{
    std::vector<TestVector> table;
    table.reserve(256);

    for (int combo = 0; combo < 256; ++combo)
    {
        std::array<bool, NUM_INPUTS> in_bits;
        for (int k = 0; k < 8; ++k)
            in_bits[k] = (combo >> k) & 1;

        // Find highest set bit among in[7:1]; in[0] is ignored, same as
        // the original LOD4 treated in[0] as a don't-care that still
        // produces the all-zero default output.
        int highest = 0; // 0 means "none of in[7:1] set"
        for (int k = 7; k >= 1; --k)
        {
            if (in_bits[k]) { highest = k; break; }
        }

        bool out2 = (highest >> 2) & 1;
        bool out1 = (highest >> 1) & 1;
        bool out0 = (highest >> 0) & 1;

        TestVector tv;
        tv.in = in_bits;
        tv.expected = { out2, out1, out0 }; // expected[0]=out[2], [1]=out[1], [2]=out[0]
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

    std::cout << "  out[2] = " << signal_name(circuit.outputs[0]) << "\n";
    std::cout << "  out[1] = " << signal_name(circuit.outputs[1]) << "\n";
    std::cout << "  out[0] = " << signal_name(circuit.outputs[2]) << "\n";
}

// Reports which primary inputs the final circuit structurally depends on,
// so it's obvious at a glance whether the inputs_used constraint was
// actually satisfied by the winning individual.
static void print_input_usage(const Individual& best)
{
    std::array<bool, NUM_NODES> active = mark_active(best);
    std::array<bool, NUM_INPUTS> used  = mark_used_inputs(best, active);

    std::cout << "\n--- Primary input usage ---\n";
    for (int k = NUM_INPUTS - 1; k >= 0; --k)
    {
        bool required = (k >= REQUIRED_INPUT_LO && k <= REQUIRED_INPUT_HI);
        std::cout << "  in" << k << ": " << (used[k] ? "used" : "UNUSED")
                   << (required ? "  (required)" : "  (exempt)") << "\n";
    }
}

// Brute-force re-check of the *evolved* individual against all 256 input
// combinations, independent of the fitness bookkeeping used during search.
// This is the thing that actually matters: fitness scores can't be trusted
// blindly, so we re-simulate from scratch and print PASS/FAIL per row.
static bool verify(const Individual& best, const std::vector<TestVector>& table)
{
    bool all_pass = true;
    std::cout << "\n--- Verification against all 256 input combinations ---\n";
    std::cout << "in7 in6 in5 in4 in3 in2 in1 in0 | out2 out1 out0 | expected | \n";

    for (const auto& tv : table)
    {
        std::array<bool, NUM_OUTPUTS> actual = get_outputs(best, tv.in);
        bool pass = (actual[0] == tv.expected[0]) &&
                    (actual[1] == tv.expected[1]) &&
                    (actual[2] == tv.expected[2]);
        all_pass &= pass;

        std::cout << "  " << tv.in[7] << "   " << tv.in[6] << "   "
                  << tv.in[5] << "   " << tv.in[4] << "   "
                  << tv.in[3] << "   " << tv.in[2] << "   "
                  << tv.in[1] << "   " << tv.in[0] << "   |   "
                  << actual[0] << "    " << actual[1] << "    " << actual[2] << "   |    "
                  << tv.expected[0] << tv.expected[1] << tv.expected[2]
                  << "    | " << (pass ? "PASS" : "FAIL") << "\n";
    }
    return all_pass;
}

// ----------------------------------------------------------------------
// Shared cross-island best-so-far, protected by a mutex. Reads/writes are
// infrequent (once per MIGRATION_INTERVAL generations per island) so a
// plain mutex is fine here -- no need for anything fancier.
// ----------------------------------------------------------------------
struct GlobalBest
{
    std::mutex   mtx;
    bool         have_one = false;
    Individual   individual;
    Fitness      fitness;
};

static void maybe_publish(GlobalBest& gb, const Individual& ind, const Fitness& fit)
{
    std::lock_guard<std::mutex> lock(gb.mtx);
    if (!gb.have_one || is_better(fit, gb.fitness))
    {
        gb.have_one  = true;
        gb.individual = ind;
        gb.fitness    = fit;
    }
}

// Returns true and fills out/out_fit if the global best is strictly better
// than `fit`, so the caller can adopt it (one-way migration).
static bool maybe_adopt(GlobalBest& gb, const Fitness& fit, Individual& out, Fitness& out_fit)
{
    std::lock_guard<std::mutex> lock(gb.mtx);
    if (gb.have_one && is_better(gb.fitness, fit))
    {
        out     = gb.individual;
        out_fit = gb.fitness;
        return true;
    }
    return false;
}

// Serializes stdout writes across islands so progress lines don't interleave.
static std::mutex g_cout_mtx;

struct IslandResult
{
    Individual parent;
    Fitness    parent_fit;
    int        last_improvement_gen = 0;
};

static void run_island(int island_id,
                        int num_generations,
                        int lambda,
                        double mutation_rate,
                        int migration_interval,
                        const std::vector<TestVector>& truth_table,
                        GlobalBest& gb,
                        IslandResult& result)
{
    // No manual seeding needed: the thread_local `gen` in random_utils.h
    // self-seeds from std::random_device the first time this thread calls
    // randint()/uniform() (i.e. inside random_individual()/mutate() below),
    // so each island already gets its own independent RNG stream.
    Individual parent     = random_individual();
    Fitness    parent_fit = evaluate_fitness(parent, truth_table);

    int last_improvement_gen = 0;

    for (int gen = 1; gen <= num_generations; ++gen)
    {
        for (int l = 0; l < lambda; ++l)
        {
            Individual child     = mutate(parent, mutation_rate);
            Fitness    child_fit = evaluate_fitness(child, truth_table);

            bool tie = (child_fit.correct_bits == parent_fit.correct_bits) &&
                       (child_fit.inputs_used  == parent_fit.inputs_used) &&
                       (child_fit.area == parent_fit.area);

            if (is_better(child_fit, parent_fit) || tie)
            {
                if (is_better(child_fit, parent_fit))
                    last_improvement_gen = gen;
                parent     = child;
                parent_fit = child_fit;
            }
        }

        // Periodic migration: publish our best if it's the global best,
        // and adopt the global best if someone else has beaten us.
        if (gen % migration_interval == 0)
        {
            maybe_publish(gb, parent, parent_fit);

            Individual adopted;
            Fitness    adopted_fit;
            if (maybe_adopt(gb, parent_fit, adopted, adopted_fit))
            {
                parent     = adopted;
                parent_fit = adopted_fit;
            }
        }

        if (gen % 5000 == 0 || gen == num_generations)
        {
            std::lock_guard<std::mutex> lock(g_cout_mtx);
            const int total_bits = NUM_OUTPUTS * static_cast<int>(truth_table.size());
            std::cout << "[island " << island_id << "] gen " << gen
                      << "  correct=" << parent_fit.correct_bits << "/" << total_bits
                      << "  inputs_used=" << parent_fit.inputs_used << "/" << NUM_REQUIRED_INPUTS
                      << "  area=" << parent_fit.area
                      << "  (last improvement: gen " << last_improvement_gen << ")\n";
        }
    }

    maybe_publish(gb, parent, parent_fit);

    result.parent               = parent;
    result.parent_fit           = parent_fit;
    result.last_improvement_gen = last_improvement_gen;
}

int main(int argc, char** argv)
{
    const int    NUM_GENERATIONS     = (argc > 1) ? std::atoi(argv[1]) : 400000;
    const int    LAMBDA              = 8;     // classic CGP (1+4)-ES ... actually lambda=8 offspring
    const double MUTATION_RATE       = 0.1;   // per-gene mutation probability
    const int    MIGRATION_INTERVAL  = 500;   // generations between cross-island migration checks

    unsigned hw = std::thread::hardware_concurrency();
    const int NUM_ISLANDS = (argc > 2) ? std::atoi(argv[2])
                                        : (hw > 0 ? static_cast<int>(hw) : 4);

    std::vector<TestVector> truth_table = build_truth_table();
    const int total_bits = NUM_OUTPUTS * static_cast<int>(truth_table.size()); // 768

    std::cout << "Running " << NUM_ISLANDS << " parallel islands for "
              << NUM_GENERATIONS << " generations each...\n";

    GlobalBest gb;
    std::vector<IslandResult> results(NUM_ISLANDS);
    std::vector<std::thread>  threads;
    threads.reserve(NUM_ISLANDS);

    for (int i = 0; i < NUM_ISLANDS; ++i)
    {
        threads.emplace_back(run_island, i, NUM_GENERATIONS, LAMBDA, MUTATION_RATE,
                              MIGRATION_INTERVAL, std::cref(truth_table), std::ref(gb),
                              std::ref(results[i]));
    }

    for (auto& t : threads)
        t.join();

    // Pick the best individual across all islands (the global best tracker
    // already holds it, but re-deriving from `results` keeps this main()
    // self-contained and easy to follow).
    int best_idx = 0;
    for (int i = 1; i < NUM_ISLANDS; ++i)
    {
        if (is_better(results[i].parent_fit, results[best_idx].parent_fit))
            best_idx = i;
    }

    Individual best     = results[best_idx].parent;
    Fitness    best_fit  = results[best_idx].parent_fit;

    std::cout << "\n============================================\n";
    std::cout << "Best island: " << best_idx << "\n";
    std::cout << "Best fitness: " << best_fit.correct_bits << "/" << total_bits
              << " correct, inputs_used = " << best_fit.inputs_used << "/" << NUM_REQUIRED_INPUTS
              << ", area = " << best_fit.area << "\n";

    if (best_fit.correct_bits != total_bits)
    {
        std::cout << "WARNING: search did not find a fully correct circuit. "
                     "Try increasing NUM_GENERATIONS, NUM_NODES, or NUM_ISLANDS.\n";
    }
    if (best_fit.inputs_used != NUM_REQUIRED_INPUTS)
    {
        std::cout << "WARNING: search did not use all required input bits. "
                     "Try increasing NUM_GENERATIONS, NUM_NODES, or NUM_ISLANDS.\n";
    }

    print_circuit(best);
    print_input_usage(best);
    bool ok = verify(best, truth_table);

    std::cout << "\nOverall: " << (ok ? "ALL 256 COMBINATIONS PASS" : "MISMATCHES FOUND") << "\n";
    std::cout << "Evolved circuit area: " << best_fit.area << "\n";

    return ok ? 0 : 1;
}