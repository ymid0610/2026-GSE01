#pragma once
#include "BlenderAssetIds.h"

// 종 인덱스는 0~23, 팔레트는 0~2다. 중립 환경 동물이며 조종 승계나 새 자원 종류로 취급하지 않는다.
namespace FaunaCatalog
{
    inline int Prefab(int species, int palette)
    {
        if (species < 0 || species >= BlenderAssets::FaunaSpeciesCount || palette < 0 ||
            palette > 2)
        {
            return -1;
        }
        return palette == 0 ? BlenderAssets::FaunaBegin + species
                            : BlenderAssets::FaunaVariantBegin + species * 2 + palette - 1;
    }

    inline int Species(int prefab)
    {
        if (prefab < BlenderAssets::FaunaBegin || prefab >= BlenderAssets::PrefabCount)
        {
            return -1;
        }
        return prefab < BlenderAssets::FaunaVariantBegin
                   ? prefab - BlenderAssets::FaunaBegin
                   : (prefab - BlenderAssets::FaunaVariantBegin) / 2;
    }
}
