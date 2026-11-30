#include "stdafx.h"
#include "WorldTypes.h"
#include <algorithm>

namespace
{
    uint64_t Hash(uint64_t x)
    {
        x += 0x9e3779b97f4a7c15ULL;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        return x ^ (x >> 31);
    }
} // namespace

bool IsVillageChunk(int64_t x, int64_t y)
{
    return VillageIndex(x, y) >= 0;
}

const std::vector<VillageLayout>& VillageLayouts()
{
    static const std::vector<VillageLayout> villages = {
        {0, 0, "잔명 마을", "기억이 머무는 빗속의 마을", {44, 57, 48}, {87, 218, 190}},
        {9, 0, "황혼 마을", "붉은 저녁빛과 봉인의 제단", {76, 48, 39}, {255, 157, 86}},
        {-9, 0, "안개 마을", "독안개 너머 오래된 배수 시설", {42, 61, 55}, {151, 213, 174}},
        {0, 9, "청명 마을", "푸른 나무 그늘과 잔잔한 빛", {43, 70, 57}, {137, 234, 222}},
        {0, -9, "달그늘 마을", "달빛 아래 잠든 순례자들의 쉼터", {45, 43, 68}, {183, 159, 244}},
        {9, 9, "잿빛 마을", "잿가루가 내려앉은 석정의 폐허", {62, 60, 59}, {196, 202, 212}},
        {-9, -9, "새벽 마을", "옅은 새벽빛과 희미한 온기", {64, 56, 61}, {250, 190, 197}}};
    return villages;
}

int VillageIndex(int64_t x, int64_t y)
{
    const auto& layouts = VillageLayouts();
    for (size_t i = 0; i < layouts.size(); ++i)
    {
        if (x >= layouts[i].x - 1 && x <= layouts[i].x + 1 && y >= layouts[i].y - 1
            && y <= layouts[i].y + 1)
        {
            return int(i);
        }
    }
    return -1;
}

CityChunk GenerateCityChunk(int64_t x, int64_t y, uint32_t seed)
{
    CityChunk result{};
    result.seed = uint32_t(Hash(uint64_t(x) ^ Hash(uint64_t(y)) ^ seed));
    result.district = int(result.seed % 3);
    result.village = IsVillageChunk(x, y);
    result.villageIndex = VillageIndex(x, y);
    // Axis-specific keys give both neighbors exactly the same road at a shared edge.
    uint64_t column = Hash(uint64_t(x) ^ seed ^ 0x8142), row = Hash(uint64_t(y) ^ seed ^ 0x9217);
    result.roadX = 90.f;
    result.roadY = 90.f;
    float verticalWidth = 42.f + float((column >> 8) % 3) * 8;
    float horizontalWidth = 42.f + float((row >> 8) % 3) * 8;
    result.roads.push_back({result.roadX - verticalWidth / 2, 0, verticalWidth, 640, true});
    result.roads.push_back({0, result.roadY - horizontalWidth / 2, 640, horizontalWidth, true});
    bool town = x == 0 && y == 0;
    float end = town ? 510.f : 595.f;
    float splitX = result.village ? 320.f : 300.f + float((result.seed >> 4) % 71);
    float splitY = result.village ? 320.f : 285.f + float((result.seed >> 12) % 111);
    float alley = result.village ? 24.f : 24.f + float((result.seed >> 20) % 3) * 4;
    float streetEnd = town ? 550.f : result.village ? 500.f : end + 12.f;
    result.roads.push_back(
        {splitX - alley / 2, result.roadY, alley, streetEnd - result.roadY, false});
    // Alternate a full cross street and a T-junction with a shorter service street.
    float start = !result.village && result.seed % 2 ? splitX : result.roadX;
    result.roads.push_back({start, splitY - alley / 2, streetEnd - start, alley, false});
    if (town)
    {
        // Keep the story locations and the town's hunting circuit accessible.
        result.roads.push_back({535, 90, 30, 485, false});
        result.roads.push_back({90, 535, 485, 30, false});
    }
    float left = result.roadX + verticalWidth / 2 + 25;
    float top = result.roadY + horizontalWidth / 2 + 25;
    float xs[] = {left, splitX + alley / 2 + 24};
    float ys[] = {top, splitY + alley / 2 + 24};
    float xe[] = {splitX - alley / 2 - 24, end};
    float ye[] = {splitY - alley / 2 - 24, end};
    for (int block = 0; block < 4; ++block)
    {
        uint64_t n = Hash(result.seed + block * 991);
        float bx = xs[block % 2], by = ys[block / 2];
        float width = xe[block % 2] - bx, depth = ye[block / 2] - by;
        bool split = width > 195 && n % 3 != 0;
        int count = split ? 2 : 1;
        float parcel = (width - (split ? 64 : 0)) / count;
        for (int lot = 0; lot < count; ++lot)
        {
            uint64_t detail = Hash(n + lot);
            float setbackX = 4 + float((detail >> 8) % 10);
            float setbackY = 4 + float((detail >> 16) % 12);
            float w = std::max(40.f, parcel - setbackX - 8 - float((detail >> 24) % 17));
            float d = std::max(40.f, depth - setbackY - 8 - float((detail >> 32) % 23));
            result.plots.push_back({bx + lot * (parcel + 64) + setbackX, by + setbackY, w, d});
            float height = result.district == 2   ? 36.f + float(detail % 30)
                           : result.district == 1 ? 48.f + float(detail % 76)
                                                  : 82.f + float(detail % 91);
            result.heights.push_back(height);
        }
    }
    result.styles.assign(result.plots.size(), 0);
    if (!result.village)
    {
        // Preserve the through-roads, replace dense city blocks with open waste and ruins.
        auto plots = result.plots;
        result.plots.clear();
        result.heights.clear();
        result.styles.clear();
        for (size_t i = 0; i < plots.size(); ++i)
        {
            if (Hash(result.seed + i * 7919) % 5 == 0)
            {
                continue;
            }
            auto ruin = plots[i];
            ruin.width = std::min(ruin.width, 125.f);
            ruin.depth = std::min(ruin.depth, 105.f);
            result.plots.push_back(ruin);
            result.heights.push_back(28.f + float(Hash(result.seed + i) % 33));
            result.styles.push_back(1);
        }
    }
    else
    {
        // Nine chunks share one town. Four homes per chunk give 36 ownership slots.
        result.plots.clear();
        result.heights.clear();
        result.styles.clear();
        const auto& center = VillageLayouts()[result.villageIndex];
        int localX = int(x - center.x), localY = int(y - center.y);
        for (int i = 0; i < 4; ++i)
        {
            int slot = ((localY + 1) * 3 + localX + 1) * 4 + i;
            result.plots.push_back(
                {180.f + (i % 2) * 230.f, 200.f + (i / 2) * 230.f, 78, 68, slot});
            result.heights.push_back(42.f + float(Hash(result.seed + i) % 18));
            result.styles.push_back(0);
        }
        // Small buildings along the side street do not consume residential slots.
        for (int row = 0; row < 2; ++row)
        {
            result.plots.push_back({354.f, 200.f + row * 230.f, 44.f, 54.f});
            result.heights.push_back(32.f + float(Hash(result.seed + 4 + row) % 12));
            result.styles.push_back(0);
        }
        auto wall = [&](float px, float py, float w, float d)
        {
            if (w <= 0 || d <= 0)
            {
                return;
            }
            result.plots.push_back({px, py, w, d});
            result.heights.push_back(42);
            result.styles.push_back(2);
        };
        // Four gates align with the continuous arterial roads; the full road and sidewalks fit.
        float gx = result.roadX, gy = result.roadY;
        float xGap = verticalWidth / 2 + 28, yGap = horizontalWidth / 2 + 28;
        if (localY != 0)
        {
            float edge = localY < 0 ? 20.f : 610.f;
            wall(0, edge, gx - xGap, 10);
            wall(gx + xGap, edge, 640 - gx - xGap, 10);
        }
        if (localX != 0)
        {
            float edge = localX < 0 ? 20.f : 610.f;
            wall(edge, 0, 10, gy - yGap);
            wall(edge, gy + yGap, 10, 640 - gy - yGap);
        }
    }
    return result;
}
