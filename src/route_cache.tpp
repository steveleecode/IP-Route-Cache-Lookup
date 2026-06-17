#include "route_cache.h"

template <typename Type>
int RouteCache<Type>::lookup(Type address)
{
    total++;
    auto iterator = hmap.find(address);
    if (iterator != hmap.end())
    {
        hit++;
        return iterator->second;
    }
    else
    {
        int prefix = table.lookup(address);
        hmap[address] = prefix;
        return prefix;
    }
}

template <typename Type>
void RouteCache<Type>::add_route(typename RoutingTable<Type>::Prefix prefix, int value)
{
    table.add_route(prefix, value);
    invalidate(prefix.address, prefix.len);
}

template <typename Type>
void RouteCache<Type>::remove_route(typename RoutingTable<Type>::Prefix prefix)
{
    table.remove_route(prefix);
    invalidate(prefix.address, prefix.len);
}

template <typename Type>
void RouteCache<Type>::invalidate(Type address, int len)
{
    const int width = static_cast<int>(sizeof(Type) * 8);
    Type mask;

    if (len <= 0)
    {
        mask = Type(0);
    }
    else if (len >= width)
    {
        mask = ~Type(0);
    }
    else
    {
        mask = (~Type(0)) << (width - len);
    }

    Type prefix = address & mask;

    auto iterator = hmap.begin();
    while (iterator != hmap.end())
    {
        if ((iterator->first & mask) == prefix)
        {
            iterator = hmap.erase(iterator);
        }
        else
        {
            ++iterator;
        }
    }
}

template <typename Type>
void RouteCache<Type>::clear()
{
    hmap.clear();
}

template <typename Type>
void RouteCache<Type>::resetStats()
{
    hit = 0;
    total = 0;
}

template <typename Type>
double RouteCache<Type>::getHitRate()
{
    return total == 0 ? 0.0 : (double)hit / total;
}

template <typename Type>
int RouteCache<Type>::getTotalLookups()
{
    return total;
}