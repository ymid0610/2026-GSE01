#include "stdafx.h"
#include "Inventory.h"
#include <algorithm>

int Inventory::Count(ItemKind kind) const
{
    return items[static_cast<int>(kind)];
}

int Inventory::Total() const
{
    int count = 0;
    for (const int item : items)
    {
        count += item;
    }
    return count;
}

int Inventory::Add(ItemKind kind, int amount)
{
    const int accepted = std::max(0, std::min(amount, Capacity - Total()));
    items[static_cast<int>(kind)] += accepted;
    return accepted;
}

bool Inventory::Consume(ItemKind kind, int amount)
{
    if (amount < 0 || Count(kind) < amount)
    {
        return false;
    }
    items[static_cast<int>(kind)] -= amount;
    return true;
}
