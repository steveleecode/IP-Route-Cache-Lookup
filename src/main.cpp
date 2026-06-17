#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "route_cache.h"
#include "routing_table.h"

using IpV4 = uint32_t;
using IpV6 = unsigned __int128;

template <typename Type>
struct RouteEntry
{
    Type address;
    int len;
    int value;
};

static_assert(sizeof(IpV4) == 4, "Expected 32-bit IPv4 type");
static_assert(sizeof(IpV6) == 16, "Expected 128-bit IPv6 type");

static IpV4 ip4(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    return (static_cast<IpV4>(a) << 24) | (static_cast<IpV4>(b) << 16) |
           (static_cast<IpV4>(c) << 8) | static_cast<IpV4>(d);
}

static IpV6 ip6(uint64_t high, uint64_t low)
{
    return (static_cast<IpV6>(high) << 64) | static_cast<IpV6>(low);
}

static std::string toString(IpV4 address)
{
    return std::to_string((address >> 24) & 0xFF) + "." +
           std::to_string((address >> 16) & 0xFF) + "." +
           std::to_string((address >> 8) & 0xFF) + "." +
           std::to_string(address & 0xFF);
}

static std::string toString(IpV6 address)
{
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (int part = 0; part < 8; ++part)
    {
        if (part > 0)
            oss << ":";

        uint16_t segment = static_cast<uint16_t>((address >> (112 - 16 * part)) & 0xFFFF);
        oss << std::setw(4) << segment;
    }
    return oss.str();
}

static std::string prefixToString(IpV4 address, int len)
{
    return toString(address) + "/" + std::to_string(len);
}

static std::string prefixToString(IpV6 address, int len)
{
    return toString(address) + "/" + std::to_string(len);
}

static std::string printRouteValue(int value)
{
    return std::to_string(value);
}

template <typename Type>
struct SimulationResult
{
    double directTimeMs = 0;
    double coldCachedTimeMs = 0;
    double warmCachedTimeMs = 0;
    double coldCacheHitRate = 0;
    double warmCacheHitRate = 0;
    size_t workloadSize = 0;
    uint64_t directChecksum = 0;
    uint64_t cachedChecksum = 0;
};

template <typename Type>
SimulationResult<Type> runRoutingSimulation(const std::string &title,
                                            int width,
                                            const std::vector<RouteEntry<Type>> &routes,
                                            const std::vector<Type> &workload)
{
    RoutingTable<Type> table(width);
    RouteCache<Type> cache(table);

    for (auto const &entry : routes)
    {
        cache.add_route(typename RoutingTable<Type>::Prefix{entry.address, entry.len}, entry.value);
    }

    uint64_t directChecksum = 0;
    auto directStart = std::chrono::high_resolution_clock::now();
    for (Type address : workload)
    {
        directChecksum += static_cast<uint64_t>(table.lookup(address));
    }
    auto directEnd = std::chrono::high_resolution_clock::now();

    cache.resetStats();
    uint64_t coldChecksum = 0;
    auto coldStart = std::chrono::high_resolution_clock::now();
    for (Type address : workload)
    {
        coldChecksum += static_cast<uint64_t>(cache.lookup(address));
    }
    auto coldEnd = std::chrono::high_resolution_clock::now();

    double coldHitRate = cache.getHitRate();

    cache.resetStats();
    uint64_t warmChecksum = 0;
    auto warmStart = std::chrono::high_resolution_clock::now();
    for (Type address : workload)
    {
        warmChecksum += static_cast<uint64_t>(cache.lookup(address));
    }
    auto warmEnd = std::chrono::high_resolution_clock::now();

    SimulationResult<Type> result;
    result.directTimeMs = std::chrono::duration<double, std::milli>(directEnd - directStart).count();
    result.coldCachedTimeMs = std::chrono::duration<double, std::milli>(coldEnd - coldStart).count();
    result.warmCachedTimeMs = std::chrono::duration<double, std::milli>(warmEnd - warmStart).count();
    result.coldCacheHitRate = coldHitRate;
    result.warmCacheHitRate = cache.getHitRate();
    result.workloadSize = workload.size();
    result.directChecksum = directChecksum;
    result.cachedChecksum = warmChecksum;

    std::cout << "=== " << title << " ===\n";
    std::cout << "Output:\n";
    std::cout << "  workload size = " << result.workloadSize << "\n";
    std::cout << "  direct lookup time = " << result.directTimeMs << " ms (uncached)\n";
    std::cout << "  cold cache lookup time = " << result.coldCachedTimeMs << " ms (first pass uncached addresses)\n";
    std::cout << "  warm cache lookup time = " << result.warmCachedTimeMs << " ms (second pass cache hits)\n";
    std::cout << "  cold cache hit rate = " << std::fixed << std::setprecision(6) << result.coldCacheHitRate << "\n";
    std::cout << "  warm cache hit rate = " << std::fixed << std::setprecision(6) << result.warmCacheHitRate << "\n";
    std::cout << "  direct checksum = " << result.directChecksum << "\n";
    std::cout << "  cached checksum = " << result.cachedChecksum << "\n\n";

    return result;
}

template <typename Type>
void demonstrateDynamicRouteRevision(const std::string &title,
                                     int width,
                                     const std::vector<RouteEntry<Type>> &routes,
                                     const std::vector<Type> &workload,
                                     Type witnessAddress,
                                     typename RoutingTable<Type>::Prefix updatePrefix,
                                     int updateValue)
{
    RoutingTable<Type> table(width);
    RouteCache<Type> cache(table);
    for (auto const &entry : routes)
    {
        cache.add_route(typename RoutingTable<Type>::Prefix{entry.address, entry.len}, entry.value);
    }

    std::cout << "=== " << title << " Dynamic Route Revision Demo ===\n";
    std::cout << "Initial lookup for packet " << toString(witnessAddress) << " -> ";
    std::cout << table.lookup(witnessAddress) << " (direct), ";
    std::cout << cache.lookup(witnessAddress) << " (cached)\n";

    size_t revisionIndex = workload.size() / 2;
    std::cout << "Sending " << revisionIndex << " packets through the active route table before revision...\n";
    for (size_t index = 0; index < revisionIndex; ++index)
    {
        cache.lookup(workload[index]);
    }

    std::cout << "Midway route table revision: add " << prefixToString(updatePrefix.address, updatePrefix.len);
    std::cout << " -> " << updateValue << "\n";
    cache.add_route(updatePrefix, updateValue);

    std::cout << "After revision, packet " << toString(witnessAddress) << " now matches -> ";
    std::cout << table.lookup(witnessAddress) << " (direct), ";
    std::cout << cache.lookup(witnessAddress) << " (cached)\n";
    std::cout << "Packets that match " << prefixToString(updatePrefix.address, updatePrefix.len);
    std::cout << " are rerouted through the updated route entry.\n\n";
}

int main(int argc, char *argv[])
{
    bool runIpv4 = false;
    bool runIpv6 = false;

    for (int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i];
        if (arg == "--ipv4")
            runIpv4 = true;
        else if (arg == "--ipv6")
            runIpv6 = true;
        else if (arg == "--all")
        {
            runIpv4 = true;
            runIpv6 = true;
        }
        else if (arg == "-h" || arg == "--help")
        {
            std::cout << "Usage: router_sim [--ipv4] [--ipv6] [--all]\\n";
            return 0;
        }
    }

    if (!runIpv4 && !runIpv6)
    {
        runIpv4 = true;
        runIpv6 = true;
    }

    if (runIpv4)
    {
        std::vector<RouteEntry<IpV4>> routes;
        routes.push_back({0u, 0, 0});
        routes.push_back({ip4(192, 168, 1, 0), 24, 1});
        routes.push_back({ip4(192, 168, 1, 128), 25, 2});

        std::mt19937 rng(123);
        std::uniform_int_distribution<uint32_t> hostDist(0, 255);
        constexpr size_t workloadSize = 200000;
        std::vector<IpV4> workload;
        workload.reserve(workloadSize);
        for (size_t i = 0; i < workloadSize; ++i)
        {
            workload.push_back(ip4(192, 168, 1, static_cast<uint8_t>(hostDist(rng))));
        }

        runRoutingSimulation<IpV4>("IPv4 Routing", 32, routes, workload);
        demonstrateDynamicRouteRevision<IpV4>("IPv4", 32, routes, workload,
            ip4(192, 168, 1, 200), typename RoutingTable<IpV4>::Prefix{ip4(192, 168, 1, 192), 26}, 4);
    }

    if (runIpv6)
    {
        std::vector<RouteEntry<IpV6>> routes;
        routes.push_back({ip6(0x20010db800000000ULL, 0ULL), 32, 1});
        routes.push_back({ip6(0x20010db800000000ULL, 0ULL), 48, 2});
        routes.push_back({ip6(0x20010db800000000ULL, 0ULL), 64, 3});

        std::mt19937_64 rng(321);
        std::uniform_int_distribution<uint64_t> randomSuffix(0, std::numeric_limits<uint64_t>::max());
        constexpr size_t workloadSize = 200000;
        std::vector<IpV6> workload;
        workload.reserve(workloadSize);
        IpV6 prefix = ip6(0x20010db800000000ULL, 0ULL);
        for (size_t i = 0; i < workloadSize; ++i)
        {
            IpV6 suffix = static_cast<IpV6>(randomSuffix(rng));
            workload.push_back(prefix | suffix);
        }

        runRoutingSimulation<IpV6>("IPv6 Routing", 128, routes, workload);
        demonstrateDynamicRouteRevision<IpV6>("IPv6", 128, routes, workload,
            ip6(0x20010db880000000ULL, 0ULL), typename RoutingTable<IpV6>::Prefix{ip6(0x20010db880000000ULL, 0ULL), 64}, 5);
    }

    return 0;
}
