#include "demon_dns.h"

#include <cctype>
#include <numeric>
#include <set>
#include <stdexcept>

namespace demon::dns {

// ═══════════════════════════════════════════════════════════
//  Helpers
// ═══════════════════════════════════════════════════════════

HostName normalise(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());

    for (unsigned char c : raw) {
        if (std::isalnum(c)) {
            out += static_cast<char>(std::tolower(c));
        }
        // spaces, dashes, underscores, dots → collapsed (omitted)
    }
    return out;
}

// ═══════════════════════════════════════════════════════════
//  IDGenerator
// ═══════════════════════════════════════════════════════════

IDGenerator& IDGenerator::instance() {
    static IDGenerator inst;
    return inst;
}

IDGenerator::IDGenerator() {
    std::random_device rd;
    rng_.seed(rd());
}

std::string IDGenerator::hash_name(const HostName& name, uint64_t salt) {
    // Simple but effective: FNV-1a on name bytes XOR'd with salt
    constexpr uint64_t FNV_OFFSET = 14695981039346656037ULL;
    constexpr uint64_t FNV_PRIME  = 1099511628211ULL;

    uint64_t h = FNV_OFFSET ^ salt;
    for (unsigned char c : name) {
        h ^= c;
        h *= FNV_PRIME;
    }
    // Mix in some randomness
    uint64_t r = rng_();
    h ^= (r >> 32) ^ (r << 32);

    // Format as hex string
    std::ostringstream oss;
    oss << std::hex << std::setfill('0') << std::setw(16) << h;
    return oss.str().substr(0, 12);   // 12 hex chars → 48-bit entropy
}

UniqueID IDGenerator::generate(const HostName& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    uint64_t salt = ++counter_;
    return "dmn_" + hash_name(normalise(name), salt);
}

// ═══════════════════════════════════════════════════════════
//  FuzzyMatcher
// ═══════════════════════════════════════════════════════════

std::size_t FuzzyMatcher::edit_distance(std::string_view a, std::string_view b) {
    const std::size_t m = a.size(), n = b.size();
    std::vector<std::size_t> prev(n + 1), curr(n + 1);

    std::iota(prev.begin(), prev.end(), 0);

    for (std::size_t i = 1; i <= m; ++i) {
        curr[0] = i;
        for (std::size_t j = 1; j <= n; ++j) {
            if (a[i - 1] == b[j - 1])
                curr[j] = prev[j - 1];
            else
                curr[j] = 1 + std::min({ prev[j], curr[j - 1], prev[j - 1] });
        }
        std::swap(prev, curr);
    }
    return prev[n];
}

Score FuzzyMatcher::normalised_edit_distance(std::string_view a, std::string_view b) {
    if (a.empty() && b.empty()) return 1.0;
    std::size_t max_len = std::max(a.size(), b.size());
    std::size_t dist    = edit_distance(a, b);
    return 1.0 - (static_cast<double>(dist) / static_cast<double>(max_len));
}

Score FuzzyMatcher::trigram_similarity(std::string_view a, std::string_view b) {
    auto make_trigrams = [](std::string_view s) -> std::multiset<std::string> {
        std::multiset<std::string> tg;
        if (s.size() < 3) {
            tg.insert(std::string(s));   // treat whole string as one gram
            return tg;
        }
        for (std::size_t i = 0; i + 2 < s.size(); ++i)
            tg.insert(std::string(s.substr(i, 3)));
        return tg;
    };

    auto ta = make_trigrams(a);
    auto tb = make_trigrams(b);

    if (ta.empty() || tb.empty()) return 0.0;

    // Intersection count
    std::vector<std::string> inter;
    std::set_intersection(ta.begin(), ta.end(),
                          tb.begin(), tb.end(),
                          std::back_inserter(inter));

    double intersection = static_cast<double>(inter.size());
    double total        = static_cast<double>(ta.size() + tb.size());

    return (2.0 * intersection) / total;   // Sørensen–Dice coefficient
}

Score FuzzyMatcher::score(std::string_view a, std::string_view b) {
    if (a == b) return 1.0;

    // Weighted blend: trigram is good for substring matches,
    // edit distance handles typos/transpositions well.
    double tg = trigram_similarity(a, b);
    double ed = normalised_edit_distance(a, b);

    // Exact prefix bonus
    double prefix_bonus = 0.0;
    std::size_t plen = std::min(a.size(), b.size());
    std::size_t match = 0;
    while (match < plen && a[match] == b[match]) ++match;
    if (plen > 0)
        prefix_bonus = 0.05 * (static_cast<double>(match) / static_cast<double>(plen));

    return std::min(1.0, 0.5 * tg + 0.45 * ed + prefix_bonus);
}

// ═══════════════════════════════════════════════════════════
//  DnsRegistry
// ═══════════════════════════════════════════════════════════

DnsRegistry& DnsRegistry::instance() {
    static DnsRegistry inst;
    return inst;
}

UniqueID DnsRegistry::register_name(const HostName& raw_name,
                                     const std::string& demon_host_id) {
    HostName canonical = normalise(raw_name);
    if (canonical.empty())
        throw std::invalid_argument("demon::dns — name normalises to empty string");

    std::lock_guard<std::mutex> lock(mutex_);

    // Already registered under this canonical name?
    if (auto it = by_name_.find(canonical); it != by_name_.end())
        return it->second.id;

    UniqueID id = IDGenerator::instance().generate(canonical);

    DnsRecord rec{
        .id              = id,
        .canonical_name  = canonical,
        .demon_host_id   = demon_host_id,
        .registered_at   = std::chrono::steady_clock::now(),
    };

    by_name_[canonical]    = rec;
    by_id_[id]             = canonical;
    by_host_[demon_host_id] = canonical;

    return id;
}

bool DnsRegistry::deregister(const std::string& demon_host_id) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto hit = by_host_.find(demon_host_id);
    if (hit == by_host_.end()) return false;

    const HostName& canonical = hit->second;

    auto nit = by_name_.find(canonical);
    if (nit != by_name_.end()) {
        by_id_.erase(nit->second.id);
        by_name_.erase(nit);
    }

    by_host_.erase(hit);
    return true;
}

std::optional<DnsRecord> DnsRegistry::lookup(const HostName& raw_name) const {
    HostName canonical = normalise(raw_name);
    std::lock_guard<std::mutex> lock(mutex_);

    if (auto it = by_name_.find(canonical); it != by_name_.end())
        return it->second;
    return std::nullopt;
}

std::optional<DnsRecord> DnsRegistry::lookup_by_id(const UniqueID& id) const {
    std::lock_guard<std::mutex> lock(mutex_);

    if (auto it = by_id_.find(id); it != by_id_.end())
        if (auto nit = by_name_.find(it->second); nit != by_name_.end())
            return nit->second;
    return std::nullopt;
}

std::optional<MatchResult> DnsRegistry::resolve(const HostName& raw_name,
                                                  Score threshold) const {
    auto results = resolve_top(raw_name, 1, threshold);
    if (results.empty()) return std::nullopt;
    return results.front();
}

std::vector<MatchResult> DnsRegistry::resolve_top(const HostName& raw_name,
                                                    std::size_t n,
                                                    Score       threshold) const {
    HostName query = normalise(raw_name);
    std::vector<MatchResult> candidates;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        candidates.reserve(by_name_.size());

        for (const auto& [canonical, record] : by_name_) {
            Score s = FuzzyMatcher::score(query, canonical);
            if (s >= threshold) {
                candidates.push_back(MatchResult{
                    .record = record,
                    .score  = s,
                    .exact  = (query == canonical),
                });
            }
        }
    }

    // Sort best-first
    std::sort(candidates.begin(), candidates.end(),
              [](const MatchResult& a, const MatchResult& b) {
                  return a.score > b.score;
              });

    if (candidates.size() > n)
        candidates.resize(n);

    return candidates;
}

std::vector<DnsRecord> DnsRegistry::all() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<DnsRecord> out;
    out.reserve(by_name_.size());
    for (const auto& [_, rec] : by_name_)
        out.push_back(rec);
    return out;
}

} // namespace demon::dns