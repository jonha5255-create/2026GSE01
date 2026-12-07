#pragma once
#include <array>

enum class VillageObjectiveKind { Witness, Record, Boss };

struct VillageStoryQuest
{
    int village;
    VillageObjectiveKind kind;
    int bossRegion;
    const char* objective;
    const char* dialogue;
};

constexpr int VillageStoryCount = 15;
const std::array<VillageStoryQuest, VillageStoryCount>& VillageStoryQuests();
