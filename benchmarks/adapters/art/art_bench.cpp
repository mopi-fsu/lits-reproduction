// ART baseline benchmark. Usage and CSV columns: benchmarks/adapters/art/README.md.

#include "art_index.hpp"
#include "common/workload.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef LITS_BUILD_TYPE
#define LITS_BUILD_TYPE "unknown"
#endif
#ifndef LITS_ART_COMMIT
#define LITS_ART_COMMIT "unknown"
#endif

namespace {

using lits::Record;
using lits::bench::ArtIndex;
using Clock = std::chrono::steady_clock;

struct Options {
    std::string keys_path;
    std::string dataset = "unnamed";
    std::string workload = "all";
    std::string output;
    std::string lits_commit = "unknown";
    std::string machine = "unknown";
    std::uint64_t seed = 42;
    std::size_t trials = 3;
    std::size_t lookups = 1'000'000;
};

[[noreturn]] void usage(const std::string& error) {
    std::cerr << "error: " << error << "\n"
              << "usage: lits_art_bench --keys FILE [--dataset NAME] [--workload "
                 "bulkload|lookup|insert|all]\n"
              << "       [--trials N] [--lookups N] [--seed N] [--output CSV]\n"
              << "       [--lits-commit SHA] [--machine TEXT]\n";
    std::exit(2);
}

std::uint64_t parse_number(const std::string& flag, const std::string& text) {
    try {
        std::size_t used = 0;
        const auto value = std::stoull(text, &used, 10);
        if (used == text.size() && text[0] != '-') return value;
    } catch (const std::exception&) {
    }
    usage(flag + " needs a nonnegative integer, got '" + text + "'");
}

Options parse(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        if (flag == "--help" || flag == "-h") usage("help requested");
        if (i + 1 >= argc) usage(flag + " needs a value");
        const std::string value = argv[++i];
        if (flag == "--keys") options.keys_path = value;
        else if (flag == "--dataset") options.dataset = value;
        else if (flag == "--workload") options.workload = value;
        else if (flag == "--output") options.output = value;
        else if (flag == "--lits-commit") options.lits_commit = value;
        else if (flag == "--machine") options.machine = value;
        else if (flag == "--seed") options.seed = parse_number(flag, value);
        else if (flag == "--trials") options.trials = parse_number(flag, value);
        else if (flag == "--lookups") options.lookups = parse_number(flag, value);
        else usage("unknown flag " + flag);
    }
    if (options.keys_path.empty()) usage("--keys is required");
    if (options.trials == 0) usage("--trials must be positive");
    if (options.workload != "all" && options.workload != "bulkload" &&
        options.workload != "lookup" && options.workload != "insert") {
        usage("unknown workload " + options.workload);
    }
    for (const auto* text : {&options.dataset, &options.lits_commit, &options.machine}) {
        if (text->find_first_of(",\"\n") != std::string::npos) {
            usage("--dataset, --lits-commit, and --machine must not contain , \" or newline");
        }
    }
    return options;
}

std::string compiler() {
#if defined(__clang__)
    return std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("gcc ") + __VERSION__;
#else
    return "unknown";
#endif
}

double seconds_since(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

std::vector<Record> records_for(const std::vector<std::string>& keys,
                                const std::vector<std::size_t>& ranks) {
    std::vector<Record> records;
    records.reserve(ranks.size());
    for (const auto rank : ranks) records.push_back(Record{keys[rank], rank});
    return records;
}

// Untimed check after a trial: every key maps to its rank.
void verify(const ArtIndex& index, const std::vector<std::string>& keys,
            std::size_t expected_size) {
    if (index.size() != expected_size) throw std::runtime_error("ART: wrong size");
    for (std::size_t rank = 0; rank < keys.size(); ++rank) {
        const auto value = index.lookup(keys[rank]);
        if (!value || *value != rank) throw std::runtime_error("ART: wrong lookup result");
    }
}

class CsvWriter {
public:
    CsvWriter(const Options& options, std::size_t key_count)
        : options_(options), key_count_(key_count) {
        if (!options.output.empty()) {
            std::ifstream existing(options.output, std::ios::ate);
            const bool fresh = !existing || existing.tellg() == 0; // Missing or empty.
            file_.open(options.output, std::ios::app);
            if (!file_) throw std::runtime_error("cannot open " + options.output);
            if (fresh) file_ << header() << '\n';
        } else {
            std::cout << header() << '\n';
        }
    }

    void row(const std::string& workload, std::size_t trial, std::size_t ops,
             double seconds, const lits::bench::ArtMemory& memory, std::uint64_t checksum) {
        std::ostream& out = options_.output.empty() ? std::cout : file_;
        out << "art," << LITS_ART_COMMIT << ',' << options_.lits_commit << ','
            << options_.dataset << ',' << key_count_ << ',' << workload << ','
            << options_.seed << ',' << trial << ',' << ops << ',' << seconds << ','
            << (seconds > 0 ? static_cast<double>(ops) / seconds / 1e6 : 0.0) << ','
            << memory.leaves << ',' << memory.structure_bytes() << ','
            << memory.inner_node_bytes << ',' << memory.leaf_header_bytes << ','
            << memory.terminator_bytes << ',' << memory.key_bytes << ',' << checksum
            << ",\"" << compiler() << "\"," << LITS_BUILD_TYPE << ','
            << options_.machine << '\n';
        out.flush();
    }

private:
    static const char* header() {
        return "index,index_commit,lits_commit,dataset,dataset_keys,workload,seed,trial,"
               "ops,seconds,mops_per_sec,stored_keys,structure_bytes,inner_node_bytes,"
               "leaf_header_bytes,terminator_bytes,key_bytes,checksum,compiler,"
               "build_type,machine";
    }

    const Options& options_;
    std::size_t key_count_;
    std::ofstream file_;
};

// Timed region: inserting every key, in sorted order, into an empty index
// (libart has no bulk build). Key validation happened when the file was loaded.
void run_bulkload(const std::vector<std::string>& keys, CsvWriter& csv, std::size_t trial) {
    auto index = std::make_unique<ArtIndex>();
    std::size_t rejected = 0;
    const auto start = Clock::now();
    for (std::size_t rank = 0; rank < keys.size(); ++rank) {
        if (!index->insert_unchecked(keys[rank], rank)) ++rejected;
    }
    const double seconds = seconds_since(start);
    if (rejected != 0) throw std::runtime_error("ART: bulkload rejected a key");
    verify(*index, keys, keys.size());
    csv.row("bulkload", trial, keys.size(), seconds, index->memory(), index->size());
}

void run_lookup(const Options& options, const std::vector<std::string>& keys,
                CsvWriter& csv, std::size_t trial) {
    std::vector<std::size_t> all(keys.size());
    for (std::size_t i = 0; i < all.size(); ++i) all[i] = i;
    auto index = std::make_unique<ArtIndex>(); // Untimed setup.
    index->bulkload(records_for(keys, all));
    const auto ranks = lits::bench::uniform_lookup_ranks(keys.size(), options.lookups,
                                                         options.seed);
    std::uint64_t checksum = 0;
    std::size_t misses = 0;
    const auto start = Clock::now();
    for (const auto rank : ranks) {
        const auto value = index->lookup_unchecked(keys[rank]);
        if (value) checksum += *value;
        else ++misses;
    }
    const double seconds = seconds_since(start);
    if (misses != 0) throw std::runtime_error("ART: lookup missed a stored key");
    std::uint64_t expected = 0; // Every lookup must return the key's rank.
    for (const auto rank : ranks) expected += rank;
    if (checksum != expected) throw std::runtime_error("ART: lookup returned a wrong value");
    csv.row("lookup", trial, ranks.size(), seconds, index->memory(), checksum);
}

void run_insert(const Options& options, const std::vector<std::string>& keys,
                CsvWriter& csv, std::size_t trial) {
    const auto split = lits::bench::split_for_insert(keys.size(), options.seed);
    auto index = std::make_unique<ArtIndex>(); // Untimed setup: the bulkload half.
    index->bulkload(records_for(keys, split.bulkload_ranks));
    std::size_t rejected = 0;
    const auto start = Clock::now();
    for (const auto rank : split.insert_ranks) {
        if (!index->insert_unchecked(keys[rank], rank)) ++rejected;
    }
    const double seconds = seconds_since(start);
    if (rejected != 0) throw std::runtime_error("ART: insert rejected a new key");
    verify(*index, keys, keys.size());
    csv.row("insert", trial, split.insert_ranks.size(), seconds, index->memory(),
            index->size());
}

} // namespace

int main(int argc, char** argv) {
    const Options options = parse(argc, argv);
    try {
        const auto keys = lits::bench::load_sorted_keys(options.keys_path);
        if (std::string(LITS_BUILD_TYPE) != "Release") {
            std::cerr << "warning: build type is " << LITS_BUILD_TYPE
                      << "; use Release for reported measurements\n";
        }
        CsvWriter csv(options, keys.size());
        for (std::size_t trial = 1; trial <= options.trials; ++trial) {
            if (options.workload == "all" || options.workload == "bulkload")
                run_bulkload(keys, csv, trial);
            if (options.workload == "all" || options.workload == "lookup")
                run_lookup(options, keys, csv, trial);
            if (options.workload == "all" || options.workload == "insert")
                run_insert(options, keys, csv, trial);
        }
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
