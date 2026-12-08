#include "stdafx.h"
#include "PrototypeWorld.h"
#include <windows.h>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <system_error>

#pragma warning(push, 0)
#include "Dependencies/AssetImport/json.hpp"
#pragma warning(pop)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
    StoryProgress, homeInvestigated, hasHarinStudentCard, metRecorder, mukContracted,
    mukSync, hunted, reported, relayAligned, signalDecoded, gateOpened, guardianDefeated,
    echoRecovered, weaponAwakened, caseClosed, suppliesDelivered, harinRescued, villageStep, soryeongContracted, mesContracted, learnedMukOrigin, tutorialComplete)

namespace
{
    using Json = nlohmann::json;
    constexpr int SaveVersion = 6;

    int ReadInt(const Json& object, const char* key, int low, int high)
    {
        const auto& value = object.at(key);
        if (!value.is_number_integer()
            || (value.is_number_unsigned() && value.get<uint64_t>() > uint64_t(high)))
        {
            throw std::runtime_error(std::string("Invalid save field: ") + key);
        }
        auto number = value.get<int64_t>();
        if (number < low || number > high)
        {
            throw std::runtime_error(std::string("Save field out of range: ") + key);
        }
        return int(number);
    }
}

void PrototypeWorld::SaveGame(const std::filesystem::path& path) const
{
    const auto& player = level_.Player();
    Json growth = Json::array();
    for (const auto& yokai : player.yokaiGrowth)
    {
        growth.push_back({{"level", yokai.level}, {"experience", yokai.experience}});
    }
    Json save = {{"version", SaveVersion}, {"growth", growth}};
    if (level_.society.enabled)
    {
        const auto& campaign = level_.society;
        save["campaign"] = {{"story", campaign.story}, {"bossRelics", campaign.bossRelics},
                            {"bossRelicReward", campaign.bossRelicReward},
                            {"gold", campaign.gold}, {"goods", campaign.goods}};
    }

    std::filesystem::create_directories(path.parent_path());
    auto pending = path;
    pending += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    try
    {
        std::ofstream stream(pending, std::ios::binary | std::ios::trunc);
        stream.exceptions(std::ios::failbit | std::ios::badbit);
        stream << save.dump(2) << '\n';
        stream.close();
        if (!MoveFileExW(pending.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            throw std::system_error(int(GetLastError()), std::system_category(), "Replace save");
        }
    }
    catch (...)
    {
        std::error_code ignored;
        std::filesystem::remove(pending, ignored);
        throw;
    }
}

std::unique_ptr<PrototypeWorld> PrototypeWorld::LoadGame(const std::filesystem::path& path,
                                                        bool living, uint32_t seed)
{
    std::ifstream stream(path, std::ios::binary);
    const auto save = Json::parse(stream);
    int version = ReadInt(save, "version", 1, SaveVersion);
    auto world = std::make_unique<PrototypeWorld>(seed, living);
    auto& player = world->level_.Player();
    const auto& growth = version == 1 ? save.at("player").at("growth") : save.at("growth");
    if (!growth.is_array() || growth.size() != (version < 4 ? 3 : player.yokaiGrowth.size()))
    {
        throw std::runtime_error("Invalid yokai growth");
    }
    for (size_t i = 0; i < growth.size(); ++i)
    {
        auto& yokai = player.yokaiGrowth[i];
        yokai.level = ReadInt(growth[i], "level", 1, 10);
        yokai.experience = ReadInt(growth[i], "experience", 0,
                                   yokai.level == 10 ? 0 : 29 + yokai.level * 20);
    }
    if (living && save.contains("campaign"))
    {
        const auto& stored = save.at("campaign");
        auto& campaign = world->level_.society;
        campaign.story = stored.at("story").get<StoryProgress>();
        if (version < 5 && campaign.story.harinRescued)
        {
            campaign.story.villageStep = 15;
        }
        const Json story = campaign.story;
        ReadInt(story, "villageStep", 0, 15);
        ReadInt(story, "mukSync", 0, 100);
        ReadInt(story, "hunted", 0, INT_MAX);
        ReadInt(story, "suppliesDelivered", 0, 2);
        if (stored.contains("bossRelics"))
        {
            campaign.bossRelics = unsigned(ReadInt(stored, "bossRelics", 0, 7));
        }
        campaign.bossRelicReward = stored.value("bossRelicReward", false);
        if (stored.contains("gold"))
        {
            campaign.gold = ReadInt(stored, "gold", 0, INT_MAX);
        }
        if (stored.contains("goods"))
        {
            campaign.goods = ReadInt(stored, "goods", 0, INT_MAX);
        }
        // Recreate encounter actors rather than serializing session actor IDs.
        campaign.RestoreGuardian(world->level_.Graph());
        player.weaponRank = campaign.story.weaponAwakened ? 1 : 0;
        campaign.dialogue = "퀘스트를 이어갑니다. " + campaign.Objective();
    }
    return world;
}
