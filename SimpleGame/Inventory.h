#pragma once
#include <array>

// 기획서의 두 누적 자원만 관리한다. 목재·광물 드롭은 수집할 때 기본 물자로 합산한다.
enum class ItemKind
{
    Food,
    Supplies,
    Count
};

class Inventory
{
public:
    static constexpr int Capacity = 200;
    int Count(ItemKind kind) const;
    int Total() const;
    int Add(ItemKind kind, int amount); // 실제 들어간 수량. 넘친 드롭은 월드에 남긴다.
    bool Consume(ItemKind kind, int amount);

private:
    std::array<int, static_cast<int>(ItemKind::Count)> items = {};
};
