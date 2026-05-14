#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <optional>
#include <mutex>
#include <chrono>
#include <functional>
#include <memory>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <random>
#include <cstdint>

namespace demon::dns {

// ─────────────────────────────────────────────
//  Types
// ─────────────────────────────────────────────

using UniqueID   = std::string;   // e.g. "dmn_a3f9c1b2"
using HostName   = std::string;   // e.g. "my-device" or "my_device" or "mydevice"
using Score      = double;        // fuzzy match score [0.0 – 1.0]

struct DnsRecord {
    UniqueID    id;               // generated unique ID tied to this name
    HostName    canonical_name;   // normalised name stored in the registry
    std::string demon_host_id;    // maps back to SessionManager key
    std::chrono::steady_clock::time_point registered_at;
};

struct MatchResult {
    DnsRecord   record;
    Score       score;            // 1.0 = exact, lower = fuzzy
    bool        exact;
};

// ─────────────────────────────────────────────
//  ID Generator
// ─────────────────────────────────────────────

class IDGenerator {
public:
    static IDGenerator& instance();

    // Generates a unique ID like "dmn_a3f9c1b2e4d7"
    UniqueID generate(const HostName& name);

private:
    IDGenerator();

    uint64_t             counter_  = 0;
    std::mt19937_64      rng_;
    std::mutex           mutex_;

    std::string hash_name(const HostName& name, uint64_t salt);
};

// ─────────────────────────────────────────────
//  Name Normaliser
// ─────────────────────────────────────────────

// Strips punctuation, lowercases, collapses spaces/dashes/underscores
// "My Device!"  →  "mydevice"
// "my-device"   →  "mydevice"
HostName normalise(std::string_view raw);

// ─────────────────────────────────────────────
//  Fuzzy Matcher  (trigram + edit distance)
// ─────────────────────────────────────────────

class FuzzyMatcher {
public:
    // Returns a score in [0.0, 1.0]; 1.0 = identical
    static Score score(std::string_view a, std::string_view b);

private:
    static Score trigram_similarity(std::string_view a, std::string_view b);
    static Score normalised_edit_distance(std::string_view a, std::string_view b);
    static std::size_t edit_distance(std::string_view a, std::string_view b);
};

// ─────────────────────────────────────────────
//  DnsRegistry  (the name-server itself)
// ─────────────────────────────────────────────

class DnsRegistry {
public:
    static DnsRegistry& instance();

    // Register a new host name → returns the generated UniqueID
    // If the name already exists, returns the existing record's ID
    UniqueID register_name(const HostName& raw_name,
                           const std::string& demon_host_id);

    // Deregister by demon_host_id
    bool deregister(const std::string& demon_host_id);

    // Exact lookup by canonical name
    std::optional<DnsRecord> lookup(const HostName& raw_name) const;

    // Exact lookup by unique ID
    std::optional<DnsRecord> lookup_by_id(const UniqueID& id) const;

    // Fuzzy resolve: returns best match above threshold, or nullopt
    std::optional<MatchResult> resolve(const HostName& raw_name,
                                       Score threshold = 0.6) const;

    // Resolve and return top-N candidates (sorted best-first)
    std::vector<MatchResult> resolve_top(const HostName& raw_name,
                                         std::size_t n         = 5,
                                         Score       threshold  = 0.4) const;

    // List all registered records
    std::vector<DnsRecord> all() const;

private:
    DnsRegistry() = default;

    mutable std::mutex mutex_;

    // canonical_name → record
    std::unordered_map<HostName, DnsRecord> by_name_;

    // unique_id → canonical_name  (reverse index)
    std::unordered_map<UniqueID, HostName>  by_id_;

    // demon_host_id → canonical_name  (reverse index)
    std::unordered_map<std::string, HostName> by_host_;
};

} // namespace demon::dns