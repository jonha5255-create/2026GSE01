#include "stdafx.h"
#include "PrototypeWorld.h"
#include "RenderDiagnostics.h"
#include "WorldMonitor.h"
#include "WorldArt.h"
#include "VillageStory.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <cmath>
#include <limits>
#include <sstream>
#include <vector>
#include <iostream>
#include <iomanip>
#include <queue>

namespace
{
    constexpr float Side = 640, Pi = 3.14159265f;

    uint64_t NextWorldId()
    {
        static uint64_t id = 0;
        return ++id;
    }

    uint64_t Mix(uint64_t x)
    {
        x += 0x9e3779b97f4a7c15ULL;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        return x ^ (x >> 31);
    }

    Point Lerp(Point a, Point b, float t)
    {
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
    }

    float Distance(float x, float y)
    {
        return std::sqrt(x * x + y * y);
    }

    bool ArenaObstacle(int region, const Location& position, float radius)
    {
        const float x = float(position.x - ArenaCenter) / ArenaScale;
        const float z = float(position.y - ArenaCenter) / ArenaScale;
        const float margin = radius / ArenaScale;
        auto box = [&](float cx, float cz, float halfWidth, float halfDepth)
        {
            float dx = std::max(0.f, std::abs(x - cx) - halfWidth);
            float dz = std::max(0.f, std::abs(z - cz) - halfDepth);
            return dx * dx + dz * dz < margin * margin;
        };
        const float side = std::abs(x);
        if (region == 0)
        {
            return box(std::copysign(3.25f, x), 20.f, .7f, .7f)
                   || box(std::copysign(3.25f, x), -17.8f, .7f, .7f)
                   || box(std::copysign(20.4f, x), 1.25f, .6f, 17.95f)
                   || box(std::copysign(11.5f, x), -17.f, 2.6f, 2.05f)
                   || box(0, -14.65f, 2.75f, 1.73f);
        }
        if (region == 1)
        {
            return box(std::copysign(15.6f, x), -.3f, 4.35f, 15.2f)
                   || box(0, -18.55f, 4.1f, 1.85f);
        }
        if (box(std::copysign(4.3f, x), 19.2f, .74f, 1.1f)
            || box(std::copysign(3.5f, x), -15.9f, .78f, .69f)
            || box(std::copysign(side < 9.75f ? 6.5f : 13.f, x), -19.1f, 2.38f, 1.73f))
        {
            return true;
        }
        for (int i = 0; i < 10; ++i)
        {
            float angle = (i + .15f) * 2 * Pi / 10;
            float cx = std::cos(angle) * 16, cz = -std::sin(angle) * 16;
            if (!(std::abs(cx) < 4.6f && cz > 0) && box(cx, cz, 1.45f, 1.45f))
            {
                return true;
            }
        }
        return false;
    }

    void TransferCampaign(LevelOne& from, LevelOne& to)
    {
        const auto& player = from.Player();
        auto& next = to.Player();
        next.level = player.level;
        next.experience = player.experience;
        next.weaponRank = player.weaponRank;
        next.health = player.health;
        next.yokai = player.yokai;
        next.yokaiGrowth = player.yokaiGrowth;
        next.weapon = player.weapon;
        next.weaponRaise = player.weaponRaise;
        next.showRange = player.showRange;
        next.moveFacing = player.moveFacing;
        next.magnetTime = player.magnetTime;
        next.invulnerable = player.invulnerable;
        next.animationClock = player.animationClock;
        auto& target = to.society;
        const auto& source = from.society;
        target.story = source.story;
        target.gold = source.gold;
        target.goods = source.goods;
        target.notoriety = source.notoriety;
        target.hunts = source.hunts;
        target.bossRelics = source.bossRelics;
        target.bossRelicReward = source.bossRelicReward;
    }
} // namespace

void Location::Normalize()
{
    // Guard at the representable edge rather than overflowing signed integers.
    while (x < 0)
    {
        if (cx == INT64_MIN)
        {
            x = 0;
            break;
        }
        --cx;
        x += Side;
    }
    while (x >= Side)
    {
        if (cx == INT64_MAX)
        {
            x = Side - 1;
            break;
        }
        ++cx;
        x -= Side;
    }
    while (y < 0)
    {
        if (cy == INT64_MIN)
        {
            y = 0;
            break;
        }
        --cy;
        y += Side;
    }
    while (y >= Side)
    {
        if (cy == INT64_MAX)
        {
            y = Side - 1;
            break;
        }
        ++cy;
        y -= Side;
    }
}

CityChunk PrototypeWorld::Generate(Coord c, uint32_t seed)
{
    auto chunk = GenerateCityChunk(c.first, c.second, seed);
    for (int i = 0; i < int(BossArenas.size()); ++i)
    {
        if (c == Coord{BossArenas[i].cx, BossArenas[i].cy})
        {
            chunk.bossRegion = i;
            break;
        }
    }
    if (chunk.bossRegion >= 0)
    {
        // Reserve the doorway and its approach. The encounter has its own scene.
        for (size_t i = chunk.plots.size(); i-- > 0;)
        {
            const auto& lot = chunk.plots[i];
            bool entrance = lot.x < ArenaCenter + 38 && lot.x + lot.width > ArenaCenter - 38
                            && lot.y + lot.depth > ArenaGate - 48;
            if (entrance)
            {
                chunk.plots.erase(chunk.plots.begin() + i);
                chunk.heights.erase(chunk.heights.begin() + i);
                chunk.styles.erase(chunk.styles.begin() + i);
            }
        }
    }
    return chunk;
}

PrototypeWorld::PrototypeWorld(uint32_t seed, bool living)
    : monitorWorldId_(NextWorldId()), seed_(seed), level_(seed)
{
    level_.Graph().Spawn<RainActor>(NoActor);
    level_.Graph().Spawn<HudActor>(NoActor);
    Stream();
    if (living)
    {
        level_.society.Initialize(level_.Graph(), seed);
        level_.Player().SelectYokai(YokaiForm::Sword);
        Stream();
    }
}

void PrototypeWorld::Stream()
{
    std::map<Coord, CityChunk> next;
    for (int y = -2; y <= 2; ++y)
    {
        for (int x = -2; x <= 2; ++x)
        {
            if ((x < 0 && player_.cx < INT64_MIN - x) || (x > 0 && player_.cx > INT64_MAX - x)
                || (y < 0 && player_.cy < INT64_MIN - y) || (y > 0 && player_.cy > INT64_MAX - y))
            {
                continue;
            }
            Coord c = {player_.cx + x, player_.cy + y};
            auto it = chunks_.find(c);
            next.emplace(c, it != chunks_.end() ? it->second : Generate(c, seed_));
        }
    }
    chunks_.swap(next);
    auto& graph = level_.Graph();
    for (auto it = chunkActors_.begin(); it != chunkActors_.end();)
    {
        if (!chunks_.count(it->first))
        {
            graph.Destroy(it->second);
            it = chunkActors_.erase(it);
        }
        else
        {
            ++it;
        }
    }
    graph.CollectDestroyed();
    for (const auto& entry : chunks_)
    {
        ActorId id = NoActor;
        auto found = chunkActors_.find(entry.first);
        if (found != chunkActors_.end() && graph.Get(found->second))
        {
            id = found->second;
        }
        else
        {
            auto& chunk = graph.Spawn<ChunkActor>(NoActor, entry.second);
            RenderDiagnostics::Get().Event(
                "city_chunk",
                "x=" + std::to_string(entry.first.first)
                    + "; y=" + std::to_string(entry.first.second)
                    + "; buildings=" + std::to_string(entry.second.plots.size())
                    + "; roads=" + std::to_string(entry.second.roads.size())
                    + "; district=" + std::to_string(entry.second.district));
            id = chunk.Id();
            chunkActors_[entry.first] = id;
            graph.Spawn<FloorActor>(id, entry.second);
            for (size_t i = 0; i < entry.second.plots.size(); ++i)
            {
                const auto& plot = entry.second.plots[i];
                auto& building = graph.Spawn<BuildingActor>(id,
                                                            plot.width,
                                                            plot.depth,
                                                            entry.second.heights[i],
                                                            entry.second.seed + uint32_t(i));
                building.local = {plot.x, plot.y};
                building.style = entry.second.styles[i];
                building.villageIndex = entry.second.villageIndex;
                building.homeSlot = plot.homeSlot;
                chunk.buildings.push_back(building.Id());
            }
            if (entry.second.village)
            {
                graph.Spawn<LampActor>(id).local = {entry.second.roadX + 42,
                                                    entry.second.roadY + 42};
            }
        }
        graph.Get(id)->SetPosition(
            {float(entry.first.first - player_.cx) * Side - float(player_.x),
             float(entry.first.second - player_.cy) * Side - float(player_.y)});
    }
    if (level_.society.enabled)
    {
        for (const auto& entry : chunkActors_)
        {
            auto* chunk = graph.Get<ChunkActor>(entry.second);
            if (chunk && !chunk->populated)
            {
                PopulateChunk(entry.first, *chunk);
                chunk->populated = true;
            }
        }
    }
}

void PrototypeWorld::PopulateChunk(Coord coord, ChunkActor& chunk)
{
    auto& graph = level_.Graph();
    bool village = IsVillageChunk(coord.first, coord.second);
    if (village && coord == Coord{0, 0})
    {
        return;
    }
    uint64_t random = Mix(chunk.data.seed ^ 0x73829ULL);
    auto next = [&]()
    {
        random = Mix(random);
        return uint32_t(random);
    };
    ActorId parent = chunk.Id();
    if (village)
    {
        // Towns and their residents are persistent roots, not streamed chunk children.
        return;
    }
    int count = 3 + int(next() % 3);
    for (int i = 0; i < 5; ++i)
    {
        FarmPoint point{35.f + float(next() % 570), 35.f + float(next() % 570)};
        auto origin = chunk.Position();
        if (std::abs(point.x - chunk.data.roadX) < 65
            || std::abs(point.y - chunk.data.roadY) < 65
            || !Walkable(origin.x + point.x, origin.y + point.y, 25))
        {
            continue;
        }
        auto& nature =
            graph.Spawn<NatureActor>(parent, i % 2 == 0 ? "tree" : "rock", int(next() % 4));
        nature.local = point;
    }
    int spawned = 0;
    for (int attempt = 0; attempt < 80 && spawned < count; ++attempt)
    {
        FarmPoint point = {40.f + float(next() % 560), 40.f + float(next() % 560)};
        auto origin = chunk.Position();
        auto position = FarmPoint{origin.x + point.x, origin.y + point.y};
        if (!Walkable(position.x, position.y, 16))
        {
            continue;
        }
        bool boss = chunk.data.bossRegion < 0 && spawned == 0 && chunk.data.seed % 3 == 0;
        const char* monsterNames[] = {"종이상자 요괴",
                                      "역무원 요괴",
                                      "붉은 뿔 요괴",
                                      "보안 병기",
                                      "철문 견마",
                                      "혼종체",
                                      "공허 추적자"};
        int form = int((chunk.data.seed + uint32_t(spawned)) % 3);
        int art = form == 1   ? 4 + int((chunk.data.seed + spawned) % 3)
                  : form == 2 ? 3
                              : int((chunk.data.seed + spawned) % 3);
        auto& monster = graph.Spawn<NpcActor>(parent,
                                              boss ? std::string("폐허의 포식자")
                                                   : std::string(monsterNames[art]) + " "
                                                         + std::to_string(spawned + 1),
                                              NpcJob::Wraith);
        monster.local = monster.home = point;
        monster.wilderness = true;
        monster.monsterForm = form;
        monster.artCreature = art;
        monster.health = monster.maximumHealth = 65 + float(next() % 46);
        monster.gold = 12;
        monster.goods = 1;
        if (boss)
        {
            monster.fieldBoss = true;
            monster.health = monster.maximumHealth = 360;
            monster.gold = 65;
            monster.goods = 5;
            RenderDiagnostics::Get().Event("field_boss_spawn",
                                           "actor=" + std::to_string(monster.Id()));
        }
        ++spawned;
    }
    RenderDiagnostics::Get().Event("wild_spawn",
                                   "chunk=" + std::to_string(coord.first) + ","
                                       + std::to_string(coord.second)
                                       + "; count=" + std::to_string(spawned));
}

bool PrototypeWorld::Blocked(const Location& p, float radius) const
{
    // Resident collision is controlled by the same actors as rendering.
    auto placed = chunkActors_.find({p.cx, p.cy});
    if (placed != chunkActors_.end())
    {
        const auto& graph = level_.Graph();
        auto* chunk = graph.Get<ChunkActor>(placed->second);
        if (!chunk || !graph.Active(chunk->Id()))
        {
            return false;
        }
        float x = float(p.cx - player_.cx) * Side + float(p.x - player_.x);
        float y = float(p.cy - player_.cy) * Side + float(p.y - player_.y);
        for (auto id : chunk->buildings)
        {
            auto* building = graph.Get<BuildingActor>(id);
            if (!building || !graph.Active(id))
            {
                continue;
            }
            auto position = building->Position();
            float dx = std::max(position.x - x, std::max(0.f, x - position.x - building->width));
            float dy = std::max(position.y - y, std::max(0.f, y - position.y - building->depth));
            if (dx * dx + dy * dy < radius * radius)
            {
                return true;
            }
        }
        return false;
    }
    // Unloaded procedural chunks still support navigation/collision queries.
    auto it = chunks_.find({p.cx, p.cy});
    if (it == chunks_.end() && !collisionChunks_.count({p.cx, p.cy}))
    {
        if (collisionChunks_.size() >= 256)
        {
            collisionChunks_.clear();
        }
        collisionChunks_.emplace(Coord{p.cx, p.cy}, Generate({p.cx, p.cy}, seed_));
    }
    const auto& chunk = it == chunks_.end() ? collisionChunks_.at({p.cx, p.cy}) : it->second;
    for (size_t i = 0; i < chunk.plots.size(); ++i)
    {
        const auto& b = chunk.plots[i];
        double dx = std::max(double(b.x) - p.x, std::max(0., p.x - (b.x + b.width)));
        double dy = std::max(double(b.y) - p.y, std::max(0., p.y - (b.y + b.depth)));
        if (dx * dx + dy * dy < radius * radius)
        {
            return true;
        }
    }
    return false;
}

bool PrototypeWorld::Walkable(float x, float y, float radius) const
{
    if (overworld_)
    {
        const Location point{0, 0, arenaPosition_.x + x, arenaPosition_.y + y};
        return std::abs(point.x - ArenaCenter) + radius <= ArenaHalf
               && std::abs(point.y - ArenaCenter) + radius <= ArenaHalf
               && !ArenaObstacle(arenaRegion_, point, radius);
    }
    Location p = player_;
    p.x += x;
    p.y += y;
    p.Normalize();
    return !Blocked(p, radius);
}

void PrototypeWorld::Move(float dx, float dy)
{
    if (MenuOpen())
    {
        return;
    }
    if (overworld_)
    {
        if (Walkable(dx, 0, 12))
        {
            arenaPosition_.x += dx;
            level_.Shift(dx, 0);
        }
        if (Walkable(0, dy, 12))
        {
            arenaPosition_.y += dy;
            level_.Shift(0, dy);
        }
        return;
    }
    auto before = Coord(player_.cx, player_.cy);
    Location p = player_;
    p.x += dx;
    p.Normalize();
    if (!Blocked(p))
    {
        player_ = p;
        cameraLag_.x += dx * .85f;
        cameraLag_.y += dx * .425f;
        level_.Shift(dx, 0);
    }
    p = player_;
    p.y += dy;
    p.Normalize();
    if (!Blocked(p))
    {
        player_ = p;
        cameraLag_.x -= dy * .85f;
        cameraLag_.y += dy * .425f;
        level_.Shift(0, dy);
    }
    if (before != Coord(player_.cx, player_.cy))
    {
        Stream();
    }
}

void PrototypeWorld::Relocate(const Location& target)
{
    level_.Shift(float((double(target.cx) - double(player_.cx)) * Side + target.x - player_.x),
                 float((double(target.cy) - double(player_.cy)) * Side + target.y - player_.y));
    player_ = target;
    cameraLag_ = {};
    Stream();
}

void PrototypeWorld::Respawn()
{
    if (level_.state != RunState::Lost)
    {
        return;
    }
    if (overworld_)
    {
        LeaveBossRoom(true);
        return;
    }
    if (!level_.society.enabled)
    {
        for (auto* enemy : level_.Enemies())
        {
            enemy->Destroy();
        }
        level_.Portal().visible = false;
    }
    level_.state = RunState::Farming;
    auto& player = level_.Player();
    player.health = player.MaximumHealth();
    player.invulnerable = 2.f;
    player.recoilVelocity = {};
    player.firingHold = 0;
    Relocate(Location{});
    if (level_.society.enabled)
    {
        level_.society.dialogue = "잔명 마을에서 깨어났습니다. 진행 중인 목표를 확인하세요.";
    }
}

bool PrototypeWorld::OpenVillagePortal()
{
    if (overworld_ || level_.state == RunState::Lost)
    {
        return false;
    }
    for (const auto* site : level_.Graph().Query<TownSiteActor>())
    {
        if (site->site == TownSite::VillagePortal && Length(site->Position()) < 65)
        {
            portalTown_ = site->villageIndex;
            portalDestination_ = (portalTown_ + 1) % int(VillageLayouts().size());
            std::fill(std::begin(keys_), std::end(keys_), false);
            level_.Player().moveInput = {};
            level_.Player().recoilVelocity = {};
            level_.Player().firingHold = 0;
            mapExpanded_ = false;
            return true;
        }
    }
    return false;
}

bool PrototypeWorld::CloseTravelMenu()
{
    if (!TravelMenuOpen())
    {
        return false;
    }
    portalTown_ = -1;
    std::fill(std::begin(keys_), std::end(keys_), false);
    return true;
}

bool PrototypeWorld::CloseMenu()
{
    bool closed = CloseTravelMenu();
    if (DialogueOpen())
    {
        dialogueLines_.clear();
        dialoguePage_ = 0;
        tutorialLesson_ = -1;
        std::fill(std::begin(keys_), std::end(keys_), false);
        closed = true;
    }
    if (itemPanel_ != ItemPanel::None)
    {
        itemPanel_ = ItemPanel::None;
        level_.society.shopMerchant = NoActor;
        std::fill(std::begin(keys_), std::end(keys_), false);
        closed = true;
    }
    return closed;
}

void PrototypeWorld::OpenDialogue(const std::string& text)
{
    if (text.empty())
    {
        return;
    }
    CloseMenu();
    auto colon = text.find(':');
    bool named = colon != std::string::npos && colon < 80;
    dialogueSpeaker_ = named ? text.substr(0, colon) : "기억의 기록";
    std::string content = named ? text.substr(colon + 1) : text;
    std::string line;
    int columns = 0;
    for (size_t i = 0; i < content.size();)
    {
        unsigned char c = content[i];
        size_t bytes = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        bytes = std::min(bytes, content.size() - i);
        if (c == '\n')
        {
            dialogueLines_.push_back(line);
            line.clear();
            columns = 0;
        }
        else
        {
            line.append(content, i, bytes);
            if (++columns == 46)
            {
                dialogueLines_.push_back(line);
                line.clear();
                columns = 0;
            }
        }
        i += bytes;
    }
    if (!line.empty())
    {
        dialogueLines_.push_back(line);
    }
    dialoguePage_ = 0;
    std::fill(std::begin(keys_), std::end(keys_), false);
    mapExpanded_ = false;
    level_.Player().moveInput = {};
    level_.Player().recoilVelocity = {};
}

void PrototypeWorld::AdvanceDialogue()
{
    if ((dialoguePage_ + 1) * 4 < dialogueLines_.size())
    {
        ++dialoguePage_;
    }
    else
    {
        int next = tutorialLesson_ + 1;
        if (tutorialLesson_ >= 0 && next < 7)
        {
            ShowTutorialLesson(next);
        }
        else
        {
            if (tutorialLesson_ >= 0)
            {
                level_.society.story.tutorialComplete = true;
            }
            CloseMenu();
        }
    }
}

void PrototypeWorld::BeginTutorial()
{
    if (!level_.society.story.tutorialComplete)
    {
        ShowTutorialLesson(0);
    }
}

void PrototypeWorld::ShowTutorialLesson(int lesson)
{
    static const char* lessons[] = {
        "튜토리얼 1/7 - 이동과 조사: WASD로 이동합니다. 금색 퀘스트 목표나 NPC에게 다가가 E를 누르면 대화합니다. 대화는 E / Space / Enter 또는 창 클릭으로 넘기고, ESC나 이동으로 닫습니다.",
        "튜토리얼 2/7 - 요괴병기: 1 검 / 2 영혼총 / 3 클로 / 4 쌍권총 / 5 쌍검으로 동행 요괴를 선택합니다. Q로 무기화한 뒤 적을 좌클릭하세요. 총은 사거리 안의 적을 자동 조준합니다.",
        "튜토리얼 3/7 - 성장과 스킬: 캐릭터와 요괴는 따로 성장합니다. 요괴 LV.3부터 무기화 상태에서 우클릭으로 스킬을 사용합니다. I로 인벤토리와 요괴별 성장을 확인할 수 있습니다.",
        "튜토리얼 4/7 - 상점: 상인에게 E로 말을 걸면 상품 목록이 열립니다. 상품을 좌클릭하면 구매하고, 잔향석 상품을 우클릭하면 내가 가진 잔향석 1개를 판매합니다. 회복 재료는 구매 즉시 사용합니다.",
        "튜토리얼 5/7 - 마을 여행: M으로 지도를 확대하거나 줄입니다. 청록색 포탈에서 E를 누르고 W/S와 E 또는 1~7로 목적지를 고릅니다. 퀘스트 패널과 포탈의 스토리 목적지를 따라가세요.",
        "튜토리얼 6/7 - 주민과 위험: TAB으로 주민 상태를 확인합니다. 주민은 마을 밖 사냥과 거래를 이어갑니다. P는 인간 공격 허용 여부를 바꾸며, 약탈에는 수배와 경비의 추적이 따릅니다. 쓰러지면 R로 복귀합니다.",
        "튜토리얼 7/7 - 편의 기능: C로 공격 사거리를 표시하고 H로 화면 효과를 전환합니다. ESC는 열린 창을 먼저 닫습니다. 조작을 잊었다면 언제든 F1로 이 튜토리얼을 다시 볼 수 있습니다. 이제 첫 금색 목표를 조사해보세요."};
    OpenDialogue(lessons[lesson]);
    tutorialLesson_ = lesson;
}

void PrototypeWorld::TradeFromPanel(bool buy, ShopItem item)
{
    auto& society = level_.society;
    if (itemPanel_ != ItemPanel::Shop || society.shopMerchant == NoActor)
    {
        return;
    }
    auto context = level_.Context(
        [&](float x, float y, float radius) { return Walkable(x, y, radius); });
    society.PlayerTrade(buy, context, society.shopMerchant, item);
}

void PrototypeWorld::ClickItemPanel(int x, int y, int width, int height, bool sell)
{
    float scale = std::min(1.f, std::min(width / 1280.f, height / 800.f));
    if (scale <= 0)
    {
        return;
    }
    float px = x / scale, py = y / scale;
    float left = width / scale * .5f - 380, top = height / scale * .5f - 284;
    if (px >= left + 676 && px <= left + 742 && py >= top + 16 && py <= top + 53)
    {
        CloseMenu();
    }
    else if (itemPanel_ == ItemPanel::Shop && px >= left + 20 && px <= left + 740)
    {
        if (py >= top + 108 && py <= top + 236 && !sell)
        {
            TradeFromPanel(true);
        }
        else if (py >= top + 263 && py <= top + 391)
        {
            TradeFromPanel(!sell, ShopItem::SoulStone);
        }
    }
}

void PrototypeWorld::TravelToVillage(int village)
{
    if (overworld_ || level_.state == RunState::Lost)
    {
        return;
    }
    const auto& layout = VillageLayouts().at(village);
    Location arrival{layout.x, layout.y, 90, 90 + VillagePortalY};
    arrival.Normalize();
    if (Blocked(arrival))
    {
        level_.society.dialogue = "도착 지점을 확인할 수 없습니다. 다시 시도하세요.";
        return;
    }
    for (auto* bullet : level_.Bullets())
    {
        bullet->Destroy();
    }
    for (auto* effect : level_.Graph().Query<WeaponVfxActor>())
    {
        effect->Destroy();
    }
    level_.Weapon().skillTime = level_.Weapon().animationTime = -1;
    level_.Weapon().swingTime = level_.Weapon().muzzleFlash = 0;
    level_.Player().invulnerable = 2.f;
    level_.Player().recoilVelocity = {};
    level_.Player().firingHold = 0;
    CloseTravelMenu();
    Relocate(arrival);
    level_.society.dialogue = std::string(layout.name) + "에 도착했습니다. " + layout.mood
                              + (level_.society.StoryTargetVillage() == village
                                     ? " / 현재 목표: " + level_.society.Objective() : "");
    RenderDiagnostics::Get().Event("village_portal", "destination=" + std::to_string(village));
}

void PrototypeWorld::EnterBossRoom(int region)
{
    for (auto* projectile : level_.Bullets())
    {
        projectile->Destroy();
    }
    overworld_.emplace(std::move(level_));
    level_ = LevelOne(seed_);
    TransferCampaign(*overworld_, level_);
    level_.society.enabled = true;
    arenaRegion_ = region;
    arenaPosition_ = {ArenaCenter, ArenaEntry};
    cameraLag_ = {};
    mapExpanded_ = false;
    auto& root = level_.Graph().Spawn<Actor>(NoActor, "Boss room");
    root.SetPosition({-arenaPosition_.x, -arenaPosition_.y});
    level_.Graph().Spawn<HudActor>(NoActor);
    level_.society.SpawnArenaBoss(level_.Graph(), root.Id(), region);
}

void PrototypeWorld::LeaveBossRoom(bool defeated)
{
    const bool cleared = level_.society.arenaCleared;
    TransferCampaign(level_, *overworld_);
    level_ = std::move(*overworld_);
    overworld_.reset();
    arenaRegion_ = -1;
    cameraLag_ = {};
    level_.Weapon().animationTime = level_.Weapon().skillTime = -1;
    level_.Weapon().swingTime = level_.Weapon().muzzleFlash = 0;
    auto& player = level_.Player();
    player.recoilVelocity = {};
    player.firingHold = 0;
    player.invulnerable = 2.f;
    if (defeated)
    {
        player.health = player.MaximumHealth();
    }
    level_.society.dialogue = defeated ? "입구로 돌아왔습니다. E로 다시 도전할 수 있습니다."
                             : cleared ? "보스를 격파하고 돌아왔습니다. E로 다시 도전할 수 있습니다."
                                       : "보스방에서 물러났습니다. E로 다시 입장할 수 있습니다.";
}

int PrototypeWorld::ProgressCheckpoint() const
{
    int levels = 0;
    for (const auto& growth : level_.Player().yokaiGrowth)
    {
        levels = levels * 11 + growth.level;
    }
    if (level_.society.enabled)
    {
        const auto& campaign = level_.society;
        // Include counters for partial hunting/supply objectives as well as completed steps.
        const int progress = campaign.QuestStep() * 64 + int(campaign.bossRelics) * 8
                             + std::min(campaign.story.hunted, 3)
                             + campaign.story.suppliesDelivered * 4;
        levels = levels * 4096 + progress * 2 + int(campaign.story.tutorialComplete);
    }
    return levels;
}

void PrototypeWorld::Key(unsigned char key, bool down)
{
    if (key >= 'A' && key <= 'Z')
    {
        key += 32;
    }
    bool pressed = down && !keys_[key];
    keys_[key] = down;
    if (!pressed)
    {
        return;
    }
    if (key == '?')
    {
        ShowTutorialLesson(0);
        return;
    }
    if (DialogueOpen())
    {
        if (key == 'e' || key == ' ' || key == '\r')
        {
            AdvanceDialogue();
            return;
        }
        if (key == 27 || key == 'w' || key == 'a' || key == 's' || key == 'd' || key == 'i')
        {
            CloseMenu();
            keys_[key] = down;
        }
        else
        {
            keys_[key] = false;
            return;
        }
    }
    if (key == 'i' && !TravelMenuOpen())
    {
        const bool wasInventory = itemPanel_ == ItemPanel::Inventory;
        CloseMenu();
        itemPanel_ = wasInventory ? ItemPanel::None : ItemPanel::Inventory;
        std::fill(std::begin(keys_), std::end(keys_), false);
        mapExpanded_ = false;
        level_.Player().moveInput = {};
        level_.Player().recoilVelocity = {};
        return;
    }
    if (itemPanel_ != ItemPanel::None)
    {
        keys_[key] = false;
        if (key == 27 || key == 'e')
        {
            CloseMenu();
        }
        else if (key == 'y')
        {
            TradeFromPanel(true);
        }
        else if (key == 't')
        {
            TradeFromPanel(false);
        }
        return;
    }
    if (TravelMenuOpen())
    {
        keys_[key] = false;
        if (key == 27 || key == '\t')
        {
            CloseTravelMenu();
        }
        else if (key == 'w' || key == 'a')
        {
            portalDestination_ = (portalDestination_ + 6) % 7;
        }
        else if (key == 's' || key == 'd')
        {
            portalDestination_ = (portalDestination_ + 1) % 7;
        }
        else if (key >= '1' && key <= '7')
        {
            TravelToVillage(key - '1');
        }
        else if (key == 'e' || key == '\r')
        {
            TravelToVillage(portalDestination_);
        }
        return;
    }
    if (level_.society.panel && (key == '<' || key == '>'))
    {
        ChangeNpcPage(key == '<' ? -1 : 1);
        return;
    }
    if (key >= '1' && key < '1' + YokaiCount && level_.state != RunState::Lost)
    {
        level_.Player().SelectYokai(static_cast<YokaiForm>(key - '1'));
        level_.Weapon().animationTime = -1;
        level_.Weapon().skillTime = -1;
        level_.Weapon().muzzleFlash = 0;
        level_.Weapon().swingTime = 0;
        level_.society.dialogue = std::string(level_.Player().YokaiName())
                                  + " 동행 상태로 전환했습니다. Q로 무기화하세요.";
    }
    if (key == 'q')
    {
        level_.Player().weapon = !level_.Player().weapon;
        level_.Player().weaponRaise = level_.Player().weapon ? PlayerActor::WeaponRaiseDuration : 0;
        level_.Weapon().animationTime = -1;
        level_.Weapon().skillTime = -1;
        level_.Player().transformPhase = 1;
        level_.Weapon().swingTime = 0;
    }
    if (key == 'c')
    {
        level_.ToggleRange();
    }
    if (key == 'v')
    {
        distortion_ = !distortion_;
    }
    if (key == 'm' && !overworld_)
    {
        mapExpanded_ = !mapExpanded_;
    }
    if (key == 'g')
    {
        debug_ = !debug_;
    }
    if (key == 'r')
    {
        if (overworld_)
        {
            Respawn();
            return;
        }
        *this = PrototypeWorld(seed_, level_.society.enabled);
        return;
    }
    if (level_.society.enabled)
    {
        auto context = level_.Context(
            [&](float x, float y, float radius)
            {
                return Walkable(x, y, radius);
            });
        if (key == 'e')
        {
            if (overworld_)
            {
                const bool cleared = level_.society.arenaCleared;
                if (level_.state == RunState::Lost)
                {
                    return;
                }
                if (cleared || Length(Minus(arenaPosition_, {ArenaCenter, ArenaEntry})) < 32)
                {
                    LeaveBossRoom(false);
                }
                return;
            }
            int region = -1;
            if (OpenVillagePortal())
            {
                return;
            }
            context.enterArena = [&](int requested) { region = requested; };
            bool spoken = level_.society.Interact(context);
            if (region >= 0)
            {
                EnterBossRoom(region);
            }
            else if (level_.society.shopMerchant != NoActor)
            {
                itemPanel_ = ItemPanel::Shop;
                std::fill(std::begin(keys_), std::end(keys_), false);
                level_.Player().moveInput = {};
                level_.Player().recoilVelocity = {};
                mapExpanded_ = false;
            }
            else if (spoken)
            {
                OpenDialogue(level_.society.dialogue);
            }
            return;
        }
        if (overworld_ && key != 'j')
        {
            return;
        }
        if (key == 't')
        {
            level_.society.PlayerTrade(false, context);
        }
        if (key == 'y')
        {
            level_.society.PlayerTrade(true, context);
        }
        if (key == 'p')
        {
            level_.society.TogglePK();
        }
        if (key == 'f')
        {
            level_.society.PlayerStrike(true, context);
        }
        if (key == 'j')
        {
            level_.society.PlayerStrike(false, context);
        }
        if (key == '\t')
        {
            level_.society.panel = !level_.society.panel;
            npcPage_ = 0;
        }
    }
    else if (key == 'e')
    {
        level_.Interact(
            [&](float x, float y, float radius)
            {
                return Walkable(x, y, radius);
            });
    }
}

void PrototypeWorld::MouseSkill()
{
    if (!level_.Player().enabled || mapExpanded_ || MenuOpen())
    {
        return;
    }
    auto context = level_.Context(
        [&](float x, float y, float radius)
        {
            return Walkable(x, y, radius);
        });
    level_.Weapon().CastSkill(context);
}

void PrototypeWorld::MouseRight(int x, int y, int width, int height)
{
    if (itemPanel_ == ItemPanel::Shop)
    {
        ClickItemPanel(x, y, width, height, true);
        return;
    }
    MouseSkill();
}

std::vector<NpcActor*> PrototypeWorld::NpcPanelResidents()
{
    int village = VillageIndex(player_.cx, player_.cy);
    if (village != npcPanelVillage_)
    {
        npcPanelVillage_ = village;
        npcPage_ = 0;
    }
    auto rows = level_.society.PresentVillagers(level_.Graph(), village);
    int pages = std::max(1, (int(rows.size()) + NpcPageSize - 1) / NpcPageSize);
    npcPage_ = std::clamp(npcPage_, 0, pages - 1);
    return rows;
}

void PrototypeWorld::ChangeNpcPage(int delta)
{
    auto rows = NpcPanelResidents();
    int pages = std::max(1, (int(rows.size()) + NpcPageSize - 1) / NpcPageSize);
    npcPage_ = std::clamp(npcPage_ + delta, 0, pages - 1);
}

float PrototypeWorld::NpcPanelHeight(size_t count) const
{
    int visible = std::min(NpcPageSize, std::max(0, int(count) - npcPage_ * NpcPageSize));
    return 100.f + visible * 22.f;
}

void PrototypeWorld::MouseAttack(int x, int y, int width, int height)
{
    if (DialogueOpen())
    {
        float scale = std::min(1.f, std::min(width / 1280.f, height / 800.f));
        if (scale > 0)
        {
            float left = width / scale * .5f - 560, top = height / scale - 334;
            float px = x / scale, py = y / scale;
            if (px >= left + 1000 && px <= left + 1096 && py >= top + 16 && py <= top + 52)
            {
                CloseMenu();
            }
            else if (px >= left && px <= left + 1120 && py >= top && py <= top + 270)
            {
                AdvanceDialogue();
            }
        }
        return;
    }
    if (itemPanel_ != ItemPanel::None)
    {
        ClickItemPanel(x, y, width, height);
        return;
    }
    if (TravelMenuOpen() || mapExpanded_ || width <= 0 || height <= 0 || x < 0 || y < 0 || x >= width || y >= height
        || level_.state == RunState::Lost || level_.state == RunState::Won
        || !level_.Player().enabled || level_.Player().weaponRaise > 0)
    {
        return;
    }
    // Match scene projection and logical HUD dimensions, including resized windows.
    zoom_ = std::min(width / 1280.f, height / 800.f);
    center_ = {width * .48f, height * .54f};
    float uiScale = std::min(1.f, zoom_);
    float ux = x / uiScale, uy = y / uiScale;
    float w = width / uiScale, h = height / uiScale;
    if (level_.society.enabled && !overworld_ && ux >= w * .5f - 210 && ux <= w * .5f + 210
        && uy >= 110 && uy <= 172)
    {
        for (auto* village : level_.Graph().Query<TownActor>())
        {
            if (village->alarmRemaining > 0 && Length(village->Position()) < 2100)
            {
                return;
            }
        }
    }
    if (level_.society.enabled && !overworld_ && level_.society.panel)
    {
        auto rows = NpcPanelResidents();
        float height = NpcPanelHeight(rows.size());
        if (ux >= w - 328 && ux <= w - 20 && uy >= 341 && uy <= 341 + height)
        {
            float footer = 341 + height - 30;
            if (uy >= footer - 4 && uy <= footer + 22)
            {
                if (ux >= w - 149 && ux <= w - 97) ChangeNpcPage(-1);
                if (ux >= w - 89 && ux <= w - 37) ChangeNpcPage(1);
            }
            return;
        }
    }
    if (level_.society.enabled && !overworld_
        && ((((ux >= 16 && ux <= 680) || (ux >= w - 305 && ux <= w - 20)) && uy <= 96) || (ux >= 20 && ux <= 360 && uy >= 109 && uy <= 495)
            || (ux >= w - 328 && ux <= w - 20 && uy >= 109 && uy <= 331)))
    {
        return;
    }
    auto context = level_.Context(
        [&](float px, float py, float radius)
        {
            return Walkable(px, py, radius);
        });
    Actor* selected = nullptr;
    float closest = 100000;
    auto pick = [&](Actor& actor)
    {
        Point p = Project(actor.Position().x, actor.Position().y);
        float dx = (x - p.x) / zoom_, dy = (y - p.y) / zoom_;
        auto* pickedNpc = dynamic_cast<NpcActor*>(&actor);
        if (pickedNpc && pickedNpc->bossRegion >= 0 && art_)
        {
            auto bounds = art_->BossScreenBounds(pickedNpc->bossRegion);
            if (std::abs(dx) <= bounds.x && dy >= -bounds.y && dy <= 16)
            {
                float distance = dx * dx + (dy + bounds.y * .5f) * (dy + bounds.y * .5f);
                if (distance < closest)
                {
                    selected = &actor;
                    closest = distance;
                }
            }
            return;
        }
        if (pickedNpc && (pickedNpc->storyGuardian || pickedNpc->fieldBoss))
        {
            dx /= 1.6f;
            dy /= 1.6f;
        }
        if (std::abs(dx) > 22 || dy < -60 || dy > 8)
        {
            return;
        }
        float distance = dx * dx + (dy + 27) * (dy + 27);
        if (distance < closest)
        {
            selected = &actor;
            closest = distance;
        }
    };
    if (level_.society.enabled)
    {
        for (auto* npc : level_.Graph().Query<NpcActor>())
        {
            if (npc->health > 0 && level_.Graph().Visible(npc->Id()))
            {
                pick(*npc);
            }
        }
        if (auto* npc = dynamic_cast<NpcActor*>(selected))
        {
            level_.society.PlayerStrike(npc->job != NpcJob::Wraith, context, npc->Id(), true);
        }
    }
    else
    {
        for (auto* enemy : level_.Enemies())
        {
            if (enemy->health > 0 && level_.Graph().Visible(enemy->Id()))
            {
                pick(*enemy);
            }
        }
        if (auto* enemy = dynamic_cast<EnemyActor*>(selected))
        {
            auto& weapon = level_.Weapon();
            if (level_.Player().weapon && IsRangedYokai(level_.Player().yokai))
            {
                weapon.ShootAt(*enemy, context);
            }
            else if (weapon.shotTimer_ <= 0
                     && Length(enemy->Position()) < level_.Player().StrikeRange()
                     && Navigation::Sight({}, enemy->Position(), context.walkable))
            {
                enemy->TakeDamage(level_.Player().weapon ? level_.Player().StrikeDamage()
                                                         : level_.Damage(),
                                  context);
                weapon.StartSwing(enemy->Position());
                weapon.shotTimer_ = level_.Player().StrikeCooldown();
            }
        }
    }
    if (!selected && level_.Player().weapon && !IsRangedYokai(level_.Player().yokai)
        && level_.Weapon().shotTimer_ <= 0)
    {
        float sx = ((x - center_.x) / zoom_ - cameraLag_.x) / .85f;
        float sy = ((y - center_.y) / zoom_ - cameraLag_.y) / .425f;
        level_.Weapon().StartSwing({(sx + sy) * .5f, (sy - sx) * .5f});
        level_.Weapon().shotTimer_ = level_.Player().StrikeCooldown();
    }
}

void PrototypeWorld::Update(float dt)
{
    dt = std::max(0.f, std::min(dt, .05f));
    time_ += dt;
    level_.Player().moveInput = MenuOpen() ? FarmPoint{}
        : FarmPoint{float(keys_['d']) - float(keys_['a']), float(keys_['s']) - float(keys_['w'])};
    level_.Update(
        dt,
        [&](float x, float y, float radius)
        {
            return Walkable(x, y, radius);
        },
        [&](float dx, float dy)
        {
            Move(dx, dy);
        });
    float follow = 1 - std::exp(-10 * dt);
    if (level_.state == RunState::Lost)
    {
        CloseMenu();
    }
    else if (itemPanel_ == ItemPanel::Shop
             && !level_.society.Merchant(level_.Graph(), level_.society.shopMerchant))
    {
        CloseMenu();
        level_.society.dialogue = "상인이 거래 범위를 벗어났습니다.";
    }
    cameraLag_ = Lerp(cameraLag_, {0, 0}, follow);
    WorldMonitor::Get().Publish(overworld_ ? *overworld_ : level_, player_,
                                chunks_.size(), seed_, monitorWorldId_);
}

Point PrototypeWorld::Project(float x, float y, float z) const
{
    Point lag = cameraLag_;
    if (overworld_)
    {
        const auto& sim = level_.society;
        float strength = sim.arenaBreakTime * 16.f + sim.arenaHitTime * 7.f;
        if (sim.arenaRelease.pattern != ArenaPattern::None)
        {
            strength += std::max(0.f, .22f - sim.arenaReleaseAge) * 15.f;
        }
        lag.x += std::sin(time_ * 72) * strength;
        lag.y += std::sin(time_ * 93) * strength * .6f;
    }
    return {center_.x + ((x - y) * .85f + lag.x) * zoom_,
            center_.y + ((x + y) * .425f - z + lag.y) * zoom_};
}

void PrototypeWorld::LocalMesh(PrototypeRenderer& r,
                               const std::string& key,
                               float x,
                               float y,
                               float opacity,
                               const std::function<void()>& build)
{
    Point origin = Project(x, y);
    float scale = zoom_;
    r.CachedMesh(key,
                 origin,
                 scale,
                 opacity,
                 [&]()
                 {
                     Point savedCenter = center_, savedLag = cameraLag_;
                     float savedZoom = zoom_;
                     center_ = {0, 0};
                     cameraLag_ = {0, 0};
                     zoom_ = 1;
                     build();
                     center_ = savedCenter;
                     cameraLag_ = savedLag;
                     zoom_ = savedZoom;
                 });
}

void PrototypeWorld::Floor(PrototypeRenderer& r, float x, float y, const CityChunk& chunk)
{
    LocalMesh(r,
              "floor:city-v13:" + std::to_string(chunk.bossRegion) + ":"
                  + std::to_string(chunk.seed) + ":" + std::to_string(chunk.roadX) + ":"
                  + std::to_string(chunk.roadY) + ":" + std::to_string(debug_),
              x,
              y,
              1,
              [&]()
              {
                  FloorGeometry(r, 0, 0, chunk);
              });
}

void PrototypeWorld::FloorGeometry(PrototypeRenderer& r, float x, float y, const CityChunk& chunk)
{
    auto p = [&](float a, float b)
    {
        return Project(x + a, y + b);
    };
    auto rect = [&](float a, float b, float w, float d, Ink color)
    {
        float x0 = std::max(0.f, a), y0 = std::max(0.f, b);
        float x1 = std::min(Side, a + w), y1 = std::min(Side, b + d);
        if (x1 > x0 && y1 > y0)
        {
            r.Quad(p(x0, y0), p(x1, y0), p(x1, y1), p(x0, y1), color);
        }
    };
    auto ground = Color(49, 43, 37);
    if (chunk.village)
    {
        const auto& theme = VillageLayouts().at(chunk.villageIndex).ground;
        ground = Color(theme[0], theme[1], theme[2]);
    }
    rect(0, 0, Side, Side, ground);
    if (!chunk.village)
    {
        for (int i = 0; i < 65; ++i)
        {
            auto detail = Mix(chunk.seed + i * 7919);
            float a = 32 + float(detail % 576), b = 32 + float((detail >> 16) % 576);
            float radius = 9 + float((detail >> 8) % 21);
            Ink soil = i % 3 == 0 ? Color(43, 47, 36) : Color(43, 38, 33);
            for (int edge = 0; edge < 7; ++edge)
            {
                float angle = edge * Pi * 2 / 7;
                float next = (edge + 1) * Pi * 2 / 7;
                r.Triangle(p(a, b),
                           p(a + std::cos(angle) * radius, b + std::sin(angle) * radius * .6f),
                           p(a + std::cos(next) * radius, b + std::sin(next) * radius * .6f),
                           soil);
            }
            if (i % 3 == 0)
            {
                r.Line(p(a - 7, b - 4), p(a, b + 2), 1, Color(28, 27, 26));
                r.Line(p(a, b + 2), p(a + 12, b - 1), 1, Color(28, 27, 26));
                r.Triangle(p(a + 3, b + 5), p(a + 8, b + 3), p(a + 10, b + 8), Color(76, 71, 61));
            }
        }
        // Draw every shoulder before pavement so borders cannot cross junctions.
        for (const auto& road : chunk.roads)
        {
            if (!road.arterial)
            {
                continue;
            }
            rect(road.x - 9, road.y - 9, road.width + 18, road.depth + 18, Color(52, 46, 38));
            rect(road.x - 4, road.y - 4, road.width + 8, road.depth + 8, Color(65, 58, 46));
        }
        auto junctionCorners = [&](float reach, Ink ink)
        {
            for (size_t i = 0; i < chunk.roads.size(); ++i)
            {
                const auto& a = chunk.roads[i];
                if (!a.arterial)
                {
                    continue;
                }
                for (size_t j = i + 1; j < chunk.roads.size(); ++j)
                {
                    const auto& b = chunk.roads[j];
                    if (!b.arterial || (a.width > a.depth) == (b.width > b.depth))
                    {
                        continue;
                    }
                    float x0 = std::max(a.x, b.x), x1 = std::min(a.x + a.width, b.x + b.width);
                    float y0 = std::max(a.y, b.y), y1 = std::min(a.y + a.depth, b.y + b.depth);
                    if (x0 >= x1 || y0 >= y1)
                    {
                        continue;
                    }
                    for (int sx : {-1, 1})
                    {
                        for (int sy : {-1, 1})
                        {
                            float cx = sx < 0 ? x0 : x1, cy = sy < 0 ? y0 : y1;
                            r.Triangle(
                                p(cx, cy), p(cx + sx * reach, cy), p(cx, cy + sy * reach), ink);
                        }
                    }
                }
            }
        };
        junctionCorners(18, Color(52, 46, 38));
        junctionCorners(14, Color(65, 58, 46));
        for (const auto& road : chunk.roads)
        {
            if (road.arterial)
            {
                rect(road.x, road.y, road.width, road.depth, Color(36, 43, 44));
            }
        }
        junctionCorners(10, Color(36, 43, 44));
        return;
    }
    for (size_t index = 0; index < chunk.plots.size(); ++index)
    {
        const auto& lot = chunk.plots[index];
        if (chunk.styles[index] == 2)
        {
            continue;
        }
        rect(lot.x - 5,
             lot.y - 5,
             lot.width + 10,
             lot.depth + 10,
             chunk.village ? Color(54, 61, 55) : Color(48, 43, 38));
        // Each lot has its own forecourt rather than a repeated full-chunk grid.
        r.Line(p(lot.x, lot.y - 8), p(lot.x + lot.width, lot.y - 8), 1, Color(106, 110, 98));
    }
    for (const auto& road : chunk.roads)
    {
        rect(road.x - 13,
             road.y - 13,
             road.width + 26,
             road.depth + 26,
             chunk.village ? Color(48, 55, 50) : Color(53, 47, 39));
        rect(road.x - 6,
             road.y - 6,
             road.width + 12,
             road.depth + 12,
             chunk.village ? Color(58, 62, 56) : Color(57, 51, 43));
    }
    for (const auto& road : chunk.roads)
    {
        rect(road.x,
             road.y,
             road.width,
             road.depth,
             chunk.village   ? Color(36, 43, 44)
             : road.arterial ? Color(39, 40, 37)
                             : Color(59, 51, 41));
        if (!chunk.village)
        {
            bool horizontal = road.width > road.depth;
            for (int i = 0; i < 12; ++i)
            {
                auto detail = Mix(chunk.seed + i * 1337 + (horizontal ? 9 : 1));
                float t = i * 56.f, length = 18 + float(detail % 25);
                float offset = float((detail >> 12) % 7) - 3;
                rect(horizontal ? t : road.x + offset,
                     horizontal ? road.y + offset : t,
                     horizontal ? length : 5,
                     horizontal ? 5 : length,
                     Color(58, 51, 42));
                rect(horizontal ? t : road.x + road.width - 4 + offset,
                     horizontal ? road.y + road.depth - 4 + offset : t,
                     horizontal ? length : 5,
                     horizontal ? 5 : length,
                     Color(56, 49, 41));
            }
        }
    }
    for (const auto& road : chunk.roads)
    {
        if (!road.arterial)
        {
            continue;
        }
        bool horizontal = road.width > road.depth;
        float center = horizontal ? road.y + road.depth / 2 : road.x + road.width / 2;
        for (int i = 0; i < 12; ++i)
        {
            float t = i * 56.f;
            float junction = horizontal ? chunk.roadX : chunk.roadY;
            if (std::abs(t - junction) < 50)
            {
                continue;
            }
            if (horizontal)
            {
                rect(t, center - 1, chunk.village ? 22.f : 12.f, 1.5f, Color(111, 103, 73));
            }
            else
            {
                rect(center - 1, t, 1.5f, chunk.village ? 22.f : 12.f, Color(111, 103, 73));
            }
        }
    }
    if (!chunk.village)
    {
        return;
    }
    // Worn paving joins each gate to the road, without changing its collision clearance.
    for (float edge : {24.f, 612.f})
    {
        for (int row = 0; row < 3; ++row)
        {
            for (int col = -1; col <= 1; ++col)
            {
                float offset = row % 2 ? 4.f : 0.f;
                rect(chunk.roadX + col * 13 - 6 + offset,
                     edge + row * 8 - 12,
                     11,
                     6,
                     Color(65, 68, 60));
                rect(edge + row * 8 - 12,
                     chunk.roadY + col * 13 - 6 + offset,
                     6,
                     11,
                     Color(65, 68, 60));
            }
        }
    }
    float vw = chunk.roads[0].width, hw = chunk.roads[1].depth;
    for (int i = 0; i < 6; ++i)
    {
        float offset = i * 6.f;
        rect(chunk.roadX + vw / 2 + 9 + offset,
             chunk.roadY - hw / 2 + 3,
             3,
             hw - 6,
             Color(160, 170, 159));
        rect(chunk.roadX - vw / 2 + 3,
             chunk.roadY + hw / 2 + 9 + offset,
             vw - 6,
             3,
             Color(160, 170, 159));
    }
    // Drain covers and occasional curb-side parking bays follow the main street.
    for (int i = 0; i < 5; ++i)
    {
        float t = 190.f + i * 83;
        rect(t, chunk.roadY - hw / 2 - 9, 11, 4, Color(20, 30, 31));
        if ((chunk.seed + i) % 3 == 0)
        {
            r.Line(p(t, chunk.roadY + hw / 2 + 3),
                   p(t, chunk.roadY + hw / 2 + 12),
                   1,
                   Color(115, 123, 112));
            r.Line(p(t, chunk.roadY + hw / 2 + 12),
                   p(t + 35, chunk.roadY + hw / 2 + 12),
                   1,
                   Color(115, 123, 112));
        }
    }
    if (debug_)
    {
        r.Line(p(0, 0), p(Side, 0), 2, Color(67, 223, 192, .8f));
        r.Line(p(0, 0), p(0, Side), 2, Color(67, 223, 192, .8f));
    }
}

void PrototypeWorld::Building(PrototypeRenderer& r,
                              float x,
                              float y,
                              float w,
                              float d,
                              float h,
                              uint32_t seed,
                              bool residential)
{
    auto p = [&](float a, float b, float z = 0)
    {
        return Project(x + a, y + b, z);
    };
    Point a = p(0, 0, h), b = p(w, 0, h), c = p(w, d, h), e = p(0, d, h);
    bool haunted = !residential && (seed % 5 == 0) && distortion_;
    float skew = haunted ? std::sin(time_ * .65f + float(seed % 19)) * 12 * zoom_ : 0;
    a.x += skew;
    b.x += skew;
    c.x += skew;
    e.x += skew;
    // Fade foreground buildings when they occlude the player.
    float alpha = 1;
    Point feet = Project(0, 0);
    float left = std::min(a.x, std::min(b.x, std::min(c.x, e.x)));
    float right = std::max(a.x, std::max(b.x, std::max(c.x, e.x)));
    float top = std::min(a.y, std::min(b.y, std::min(c.y, e.y)));
    if (x + y > 0 && feet.x + 14 * zoom_ > left && feet.x - 14 * zoom_ < right && feet.y > top
        && feet.y - 55 * zoom_ < p(w, d).y)
    {
        alpha = .3f;
    }
    if (!haunted)
    {
        std::string key = "building:city-v3:" + std::to_string(residential) + ":"
                          + std::to_string(seed) + ":" + std::to_string(w) + ":" + std::to_string(d)
                          + ":" + std::to_string(h);
        LocalMesh(r,
                  key,
                  x,
                  y,
                  alpha,
                  [&]()
                  {
                      BuildingGeometry(r, 0, 0, w, d, h, seed, 1, false, residential);
                  });
        return;
    }
    BuildingGeometry(r, x, y, w, d, h, seed, alpha, true, residential);
}

void PrototypeWorld::BuildingGeometry(PrototypeRenderer& r,
                                      float x,
                                      float y,
                                      float w,
                                      float d,
                                      float h,
                                      uint32_t seed,
                                      float alpha,
                                      bool haunted,
                                      bool residential)
{
    auto p = [&](float a, float b, float z = 0)
    {
        return Project(x + a, y + b, z);
    };
    Point a = p(0, 0, h), b = p(w, 0, h), c = p(w, d, h), e = p(0, d, h);
    float skew = haunted ? std::sin(time_ * .65f + float(seed % 19)) * 12 * zoom_ : 0;
    a.x += skew;
    b.x += skew;
    c.x += skew;
    e.x += skew;
    auto ink = [&](int red, int green, int blue)
    {
        return Color(red, green, blue, alpha);
    };
    r.Quad(p(0, d), p(w, d), p(w + 55, d + 40), p(20, d + 40), Color(0, 0, 0, .22f));
    const int tones[][3] = {{58, 65, 67}, {75, 58, 54}, {53, 65, 73}, {65, 69, 57}};
    const auto& facade = tones[seed % 4];
    r.Quad(e, c, p(w, d), p(0, d), ink(facade[0], facade[1], facade[2]));
    r.Quad(b, c, p(w, d), p(w, 0), ink(facade[0] - 15, facade[1] - 15, facade[2] - 12));
    r.Quad(a, b, c, e, haunted ? ink(51, 47, 65) : ink(48, 66, 72));
    r.Line(a, b, 2, ink(111, 131, 133));
    r.Line(a, e, 2, ink(100, 124, 123));
    r.Line(e, c, 2, ink(68, 91, 97));
    r.Line(b, c, 2, ink(59, 79, 88));
    // Window strips run along both visible walls.
    for (float z = 24; z < h - 12; z += 30)
    {
        for (int col = 0; col < 5; ++col)
        {
            float s = 8 + col * (w - 24) / 5.f;
            float t = 8 + col * (d - 24) / 5.f;
            uint64_t n = Mix(seed + col + int(z) * 31);
            Ink light = n % 4 == 0   ? ink(157, 139, 111)
                        : n % 3 == 0 ? ink(64, 145, 151)
                                     : ink(17, 32, 39);
            Point f1 = p(s, d + .2f, z), f2 = p(s + 16, d + .2f, z);
            r.Quad(f1, f2, p(s + 16, d + .2f, z + 15), p(s, d + .2f, z + 15), light);
            r.Quad(p(w + .2f, t, z),
                   p(w + .2f, t + 12, z),
                   p(w + .2f, t + 12, z + 15),
                   p(w + .2f, t, z + 15),
                   light);
        }
    }
    // Rooftop air conditioner and antenna.
    r.Quad(p(w * .25f, d * .25f, h + 1),
           p(w * .65f, d * .25f, h + 1),
           p(w * .65f, d * .55f, h + 1),
           p(w * .25f, d * .55f, h + 1),
           ink(21, 35, 43));
    for (int i = 0; i < 5; ++i)
    {
        r.Line(p(w * .28f, d * (.28f + i * .05f), h + 2),
               p(w * .62f, d * (.28f + i * .05f), h + 2),
               1,
               ink(80, 101, 108));
    }
    r.Line(p(w - 25, 25, h), p(w - 25, 25, h + 38), 2, ink(102, 120, 122));
    r.Line(p(w - 25, 25, h + 29), p(w - 5, 25, h + 29), 1, ink(102, 120, 122));
    r.Quad(p(w * .4f, d + .5f, 0),
           p(w * .6f, d + .5f, 0),
           p(w * .6f, d + .5f, 25),
           p(w * .4f, d + .5f, 25),
           ink(16, 25, 30));
    if (h < 85)
    {
        r.Quad(p(4, d, 29),
               p(w - 4, d, 29),
               p(w - 4, d + 12, 25),
               p(4, d + 12, 25),
               seed % 2 ? ink(103, 57, 54) : ink(50, 91, 87));
    }
    Point sign = p(w * .5f, d + 1, std::min(40.f, h - 14));
    r.Rect(sign.x - 37 * zoom_, sign.y - 12 * zoom_, 74 * zoom_, 20 * zoom_, ink(9, 23, 29));
    Ink neon = Emissive(haunted ? ink(239, 81, 122) : ink(104, 223, 204), 2.5f);
    r.Line({sign.x - 36 * zoom_, sign.y + 8 * zoom_},
           {sign.x + 36 * zoom_, sign.y + 8 * zoom_},
           2,
           neon);
    const char* names[] = {"CLINIC", "MOTEL", "RECORDS", "NO SIGNAL"};
    r.Text(sign.x - 32 * zoom_,
           sign.y - 11 * zoom_,
           residential ? "주택" : names[seed % 4],
           neon,
           .62f * zoom_);
    if (haunted)
    {
        Point crack = p(w, d, h * .8f);
        r.Line(crack, p(w - 22, d, h * .5f), 3, Emissive(Color(214, 69, 115, alpha), 4));
        r.Glow(crack, 30 * zoom_, Color(214, 69, 115, alpha));
    }
}

void PrototypeWorld::Player(PrototypeRenderer& r, const PlayerActor& actor)
{
    if (art_)
    {
        auto p = Project(actor.Position().x, actor.Position().y);
        r.Ellipse(p, 14 * zoom_, 5 * zoom_, Color(0, 0, 0, .5f));
        art_->Player(r, actor, level_.Weapon(), p, zoom_, time_);
        return;
    }
    auto position = actor.Position();
    Point p = Project(position.x, position.y);
    float z = zoom_, step = std::sin(level_.Player().walkPhase) * 3;
    const auto& weapon = level_.Weapon();
    auto facing =
        Unit({(weapon.aim.x - weapon.aim.y) * .85f, (weapon.aim.x + weapon.aim.y) * .425f});
    p.x += facing.x * weapon.SwingLunge() * z;
    p.y += facing.y * weapon.SwingLunge() * z;
    r.Ellipse({p.x, p.y + 2 * z}, 20 * z, 7 * z, Color(0, 0, 0, .65f));
    r.Glow({p.x, p.y - 20 * z}, 34 * z, Color(64, 217, 194, .14f));
    r.Line({p.x - 5 * z, p.y - 18 * z}, {p.x - 7 * z, p.y - step * z}, 6 * z, Color(12, 18, 28));
    r.Line({p.x + 5 * z, p.y - 18 * z}, {p.x + 7 * z, p.y + step * z}, 6 * z, Color(12, 18, 28));
    r.Quad({p.x - 9 * z, p.y - 41 * z},
           {p.x + 8 * z, p.y - 41 * z},
           {p.x + 15 * z, p.y - 13 * z},
           {p.x - 14 * z, p.y - 15 * z},
           Color(45, 63, 80));
    r.Line({p.x - 7 * z, p.y - 38 * z}, {p.x - 10 * z, p.y - 16 * z}, 3 * z, Color(85, 124, 137));
    r.Ellipse({p.x, p.y - 48 * z}, 7 * z, 9 * z, Color(205, 183, 165));
    r.Line({p.x + 5 * z, p.y - 49 * z}, {p.x + 3 * z, p.y - 42 * z}, 2 * z, Color(163, 134, 122));
    r.Ellipse({p.x - 7 * z, p.y - step * z}, 5 * z, 3 * z, Color(29, 36, 46));
    r.Ellipse({p.x + 7 * z, p.y + step * z}, 5 * z, 3 * z, Color(29, 36, 46));
    r.Quad({p.x + 3 * z, p.y - 39 * z},
           {p.x + 8 * z, p.y - 41 * z},
           {p.x + 15 * z, p.y - 13 * z},
           {p.x + 5 * z, p.y - 16 * z},
           Color(29, 43, 61));
    r.Line({p.x - 9 * z, p.y - 36 * z}, {p.x - 15 * z, p.y - 25 * z}, 7 * z, Color(39, 56, 72));
    r.Line({p.x - 15 * z, p.y - 25 * z}, {p.x - 11 * z, p.y - 18 * z}, 5 * z, Color(57, 77, 93));
    r.Ellipse({p.x - 11 * z, p.y - 17 * z}, 3 * z, 3 * z, Color(186, 166, 150));
    r.Line({p.x - 3 * z, p.y - 45 * z}, {p.x - 1 * z, p.y - 45 * z}, 1.4f * z, Color(34, 36, 42));
    r.Line({p.x + 2 * z, p.y - 45 * z}, {p.x + 4 * z, p.y - 45 * z}, 1.4f * z, Color(34, 36, 42));
    r.Quad({p.x - 9 * z, p.y - 56 * z},
           {p.x + 8 * z, p.y - 58 * z},
           {p.x + 10 * z, p.y - 47 * z},
           {p.x - 8 * z, p.y - 48 * z},
           Color(17, 22, 34));
    r.Rect(p.x - 8 * z, p.y - 42 * z, 17 * z, 4 * z, Color(174, 54, 74));
    r.Triangle({p.x - 8 * z, p.y - 41 * z},
               {p.x - 28 * z, p.y - 29 * z + std::sin(time_ * 4) * 4 * z},
               {p.x - 9 * z, p.y - 34 * z},
               Color(141, 38, 64));
}

void PrototypeWorld::Weapon(PrototypeRenderer& r, const WeaponActor& actor)
{
    auto* owner = level_.Graph().Get<PlayerActor>(actor.Parent());
    if (!owner)
    {
        return;
    }
    if (art_)
    {
        if (!owner->weapon && owner->health > 0)
        {
            art_->Companion(
                r, *owner, Project(actor.Position().x, actor.Position().y), zoom_, time_);
        }
        return;
    }
    auto position = actor.Position();
    Point p = Project(position.x, position.y);
    int evolution = owner->Evolution();
    float z = zoom_ * (1 + evolution * .07f);
    Ink evolutionInk = owner->yokai == YokaiForm::Sword    ? Color(124, 208, 255)
                       : IsRangedYokai(owner->yokai) ? Color(255, 186, 82)
                                                           : Color(208, 126, 255);
    auto facing = Unit({(actor.aim.x - actor.aim.y) * .85f, (actor.aim.x + actor.aim.y) * .425f});
    p.x += facing.x * actor.SwingLunge() * z;
    p.y += facing.y * actor.SwingLunge() * z;
    if (actor.skillTime >= 0)
    {
        float t = actor.skillTime;
        float charge = std::min(1.f, t / .25f);
        float fade = std::max(0.f, 1 - t);
        Ink energy = Emissive(evolutionInk, 2);
        energy.a = fade;
        if (t < .25f)
        {
            Ring(r, position.x, position.y, 20 + charge * 35, energy, 2);
        }
        else if (actor.skillForm == YokaiForm::Sword)
        {
            float radius = 50 + std::min(1.f, (t - .25f) / .3f) * 95;
            Ring(r, position.x, position.y, radius, energy, 4);
            for (int i = 0; i < 24; ++i)
            {
                float a = i * Pi / 12 + t * 7;
                auto from = Project(
                    position.x + std::cos(a) * radius, position.y + std::sin(a) * radius, 14);
                auto to = Project(position.x + std::cos(a + .2f) * radius,
                                  position.y + std::sin(a + .2f) * radius,
                                  22);
                r.Line(from, to, 3 * z, energy);
            }
        }
        else if (actor.skillForm == YokaiForm::Claw)
        {
            for (int hit = 0; hit < 3; ++hit)
            {
                float elapsed = t - .25f - hit * .14f;
                if (elapsed < 0 || elapsed > .25f)
                {
                    continue;
                }
                float reach = 35 + elapsed * 200;
                Point center{p.x + facing.x * reach * z, p.y + facing.y * reach * z - 20 * z};
                for (int claw = -1; claw <= 1; ++claw)
                {
                    r.Line({center.x - 25 * z, center.y - (18 + claw * 8) * z},
                           {center.x + 25 * z, center.y + (18 - claw * 8) * z},
                           3 * z,
                           energy);
                }
            }
        }
        else
        {
            r.Glow(
                {p.x + facing.x * 30 * z, p.y - 25 * z + facing.y * 30 * z}, 45 * fade * z, energy);
            Ring(r, position.x, position.y, 40 + t * 50, energy, 2);
        }
    }
    // Both forms inherit the same carapace, ivory horns and soul-core palette.
    Ink shell = owner->yokai == YokaiForm::Sword    ? Color(42, 69, 91)
                : IsRangedYokai(owner->yokai) ? Color(92, 65, 36)
                                                    : Color(65, 41, 82);
    Ink ivory = Color(215, 219, 216);
    Ink core = Emissive(evolutionInk, 1.5f);
    float phase = actor.SwingProgress();
    float attack = actor.swingTime > 0 ? std::sin(phase * Pi) : 0;
    float heading = std::atan2(facing.y, facing.x);
    auto polar = [&](Point origin, float angle, float radius)
    {
        return Point{origin.x + std::cos(angle) * radius * z,
                     origin.y + std::sin(angle) * radius * z};
    };
    if (owner->weapon && owner->yokai == YokaiForm::Sword)
    {
        float sweep = phase < .2f    ? -1.45f - phase
                      : phase < .65f ? -1.65f + (phase - .2f) / .45f * 3.1f
                                     : 1.45f + (phase - .65f) * .25f;
        float angle = actor.swingTime > 0 ? heading + sweep * actor.swingSide : -.87f;
        Point shoulder{p.x + 4 * z, p.y - 32 * z};
        Point hand = polar(shoulder, angle, 13);
        Point tip = polar(hand, angle, 47);
        r.Line(shoulder, hand, 6 * z, Color(76, 91, 105));
        if (actor.swingTime > 0 && phase > .2f)
        {
            for (int i = 1; i <= 12; ++i)
            {
                float a0 = angle - actor.swingSide * i * .08f;
                r.Line(polar(shoulder, a0, 59),
                       polar(shoulder, a0 + actor.swingSide * .08f, 59),
                       (4 - i * .2f) * z,
                       Emissive(Color(159, 239, 219, attack * (1 - i / 14.f)), 2));
            }
        }
        r.Line(hand, tip, 7 * z, Color(25, 34, 42));
        r.Line(hand, tip, 2 * z, Emissive(Color(157, 236, 218), 3));
        r.Line(polar(hand, angle + Pi / 2, 7),
               polar(hand, angle - Pi / 2, 7),
               3 * z,
               Color(204, 159, 94));
        if (evolution > 0)
        {
            auto blade = [&](float x, float y)
            {
                return polar(polar(hand, angle, x), angle + Pi / 2, y);
            };
            float width = 3 + evolution * 2.f;
            float reach = 47 + evolution * 5.f;
            r.Quad(blade(4, -width),
                   blade(reach - 12, -width * .65f),
                   blade(reach, 0),
                   blade(4, width),
                   shell);
            r.Triangle(blade(4, width), blade(reach, 0), blade(reach - 12, 2), ivory);
            r.Line(blade(6, 0), blade(reach - 5, 0), 2 * z, core);
            for (int side : {-1, 1})
            {
                r.Triangle(blade(-3, side * 3.f),
                           blade(12, side * (7 + evolution * 3.f)),
                           blade(3, side * 7.f),
                           ivory);
                if (evolution >= 2)
                {
                    r.Triangle(blade(20, side * width),
                               blade(30, side * (width + 5)),
                               blade(36, side * width),
                               shell);
                }
            }
            r.Ellipse(blade(2, 0), 4 * z, 4 * z, core);
            if (evolution == 3)
            {
                r.Quad(blade(12, -3), blade(20, 0), blade(12, 3), blade(8, 0), core);
            }
        }
    }
    else if (owner->weapon && owner->yokai == YokaiForm::Claw)
    {
        for (int hand = -1; hand <= 1; hand += 2)
        {
            float extension = actor.swingSide == hand ? attack * 23 : attack * 6;
            float angle =
                actor.swingTime > 0 ? heading + hand * (phase * 2.8f - 1.4f) : -Pi / 2 + hand * .5f;
            Point shoulder{p.x + hand * 7 * z, p.y - 29 * z};
            Point wrist = actor.swingTime > 0 ? polar(shoulder, angle, 13 + extension)
                                              : Point{p.x + hand * 16 * z, p.y - 26 * z};
            r.Line(shoulder, wrist, 6 * z, Color(71, 83, 99));
            r.Line(polar(wrist, angle, -5), polar(wrist, angle, 6), 12 * z, Color(39, 31, 53));
            r.Line(polar(wrist, angle + Pi / 2, -6),
                   polar(wrist, angle + Pi / 2, 6),
                   3 * z,
                   Color(158, 105, 189));
            if (evolution > 0)
            {
                r.Ellipse(wrist, (8 + evolution) * z, (7 + evolution) * z, shell);
                r.Ellipse(wrist, 3 * z, 3 * z, core);
                for (int plate = 0; plate < evolution; ++plate)
                {
                    Point back = polar(wrist, angle, -plate * 5.f);
                    r.Triangle(polar(back, angle + Pi / 2, hand * 6.f),
                               polar(back, angle + Pi / 2, hand * (12.f + plate * 2)),
                               polar(back, angle, -7),
                               ivory);
                }
            }
            for (int blade = 0; blade < 3; ++blade)
            {
                Point root = polar(wrist, angle + Pi / 2, (blade - 1) * 5.f);
                Point knuckle = polar(root, angle, 6);
                Point bend =
                    polar(knuckle, angle - hand * (.12f + evolution * .08f), 15 + evolution * 3.f);
                Point tip = polar(bend,
                                  angle + hand * (.32f + evolution * .16f),
                                  (blade == 1 ? 14.f : 11.f) + evolution * 2.f);
                r.Quad(polar(knuckle, angle + Pi / 2, -2),
                       polar(knuckle, angle + Pi / 2, 2),
                       polar(bend, angle + Pi / 2, 1.5f),
                       tip,
                       Color(183, 166, 203));
                r.Line(knuckle, bend, 1.3f * z, Emissive(Color(209, 140, 255), 1.5f));
                r.Line(bend, tip, 1 * z, Emissive(Color(232, 198, 255), 1.5f));
                if (actor.swingTime > 0 && actor.swingSide == hand)
                {
                    for (int i = 1; i <= 8; ++i)
                    {
                        float a0 = angle - hand * i * .09f;
                        r.Line(polar(shoulder, a0, 40.f + blade * 6.f),
                               polar(shoulder, a0 + hand * .09f, 40.f + blade * 6.f),
                               2 * z,
                               Emissive(Color(220, 167, 255, attack * (1 - i / 10.f)), 2));
                    }
                }
            }
        }
    }
    else if (owner->weapon)
    {
        Point hand{p.x + 9 * z, p.y - 29 * z};
        float dx = (actor.aim.x - actor.aim.y) * .85f;
        float dy = (actor.aim.x + actor.aim.y) * .425f;
        float length = std::max(.01f, Distance(dx, dy));
        dx /= length;
        dy /= length;
        float kick = std::min(1.f, owner->firingHold / .16f);
        hand.x -= dx * kick * 6 * z;
        hand.y -= (dy * kick * 6 + kick * 2) * z;
        auto gun = [&](float x, float y)
        {
            return Point{hand.x + (dx * x - dy * y) * z, hand.y + (dy * x + dx * y) * z};
        };
        Point tip{hand.x + dx * 43 * z, hand.y + dy * 43 * z};
        // Distinct stock, receiver, pistol grip, magazine and exposed barrel.
        r.Quad(gun(-24, -5), gun(-8, -3), gun(-8, 4), gun(-24, 9), shell);
        r.Line(gun(-24, -5), gun(-24, 9), 3 * z, Color(23, 26, 31));
        r.Quad(gun(-6, 3), gun(1, 3), gun(-2, 16), gun(-9, 15), Color(31, 33, 40));
        r.Quad(gun(7, 4), gun(16, 4), gun(13, 19), gun(6, 17), shell);
        r.Line(gun(12, 0), tip, 5 * z, Color(109, 118, 126));
        r.Quad(gun(-10, -7), gun(23, -7), gun(23, 5), gun(-10, 5), shell);
        r.Line(gun(-8, -6), gun(25, -6), 2 * z, ivory);
        r.Line(gun(4, -9), gun(12, -9), 3 * z, Color(25, 29, 35));
        r.Line(gun(37, -6), gun(37, 0), 2 * z, ivory);
        r.Line(gun(41, -4), gun(41, 4), 4 * z, Color(28, 31, 38));
        r.Ellipse(gun(1, -1), 3 * z, 3 * z, core);
        r.Line({p.x - 5 * z, p.y - 30 * z}, gun(17, 6), 5 * z, Color(72, 86, 100));
        r.Ellipse(gun(17, 6), 3 * z, 3 * z, Color(190, 160, 141));
        r.Ellipse(gun(-5, 8), 3 * z, 3 * z, Color(190, 160, 141));
        if (evolution > 0)
        {
            // The companion's segmented shell becomes the cannon housing.
            for (int plate = 0; plate <= evolution; ++plate)
            {
                float x = plate * 7.f;
                float width = 6 + evolution - plate * .5f;
                r.Quad(gun(x - 8, -width),
                       gun(x + 5, -width + 3),
                       gun(x + 5, width - 3),
                       gun(x - 8, width),
                       shell);
                r.Line(gun(x - 6, -width), gun(x + 4, -width + 3), 2 * z, ivory);
            }
            r.Ellipse(gun(0, 0), (5 + evolution) * z, (5 + evolution) * z, core);
            for (int side : {-1, 1})
            {
                r.Line(gun(15, side * 6.f), gun(43, side * (6.f + evolution)), 4 * z, ivory);
                if (evolution >= 2)
                {
                    r.Triangle(gun(-7, side * 8.f),
                               gun(-20, side * (12.f + evolution * 2)),
                               gun(4, side * 11.f),
                               shell);
                }
            }
            if (evolution == 3)
            {
                r.Line(gun(8, 0), gun(43, 0), 3 * z, core);
                r.Ellipse(tip, 7 * z, 7 * z, shell);
                r.Ellipse(tip, 3 * z, 3 * z, core);
            }
        }
        if (actor.muzzleFlash > 0)
        {
            r.Glow(tip, 38 * z, Emissive(Color(124, 255, 232), 5));
            r.Ellipse(tip, 8 * z, 8 * z, Emissive(Color(199, 255, 237), 6));
        }
    }
    else
    {
        Point ghost{p.x + 43 * z, p.y - 44 * z + std::sin(time_ * 3) * 6 * z};
        auto body = [&](float x, float y)
        {
            return Point{ghost.x + x * z, ghost.y + y * z};
        };
        r.Ellipse({ghost.x, p.y + 5 * z}, 12 * z, 4 * z, Color(0, 0, 0, .3f));
        r.Glow(ghost, 27 * z, evolutionInk);
        if (owner->yokai == YokaiForm::Sword)
        {
            // A horned mask grows into an armored blade spirit, not a winged orb.
            float width = 10 + evolution * 3.f;
            r.Quad(body(0, -18),
                   body(width, -1),
                   body(0, 24 + evolution * 3.f),
                   body(-width, -1),
                   shell);
            r.Triangle(body(-width, -1), body(0, 24 + evolution * 3.f), body(-3, 0), ivory);
            for (int side : {-1, 1})
            {
                r.Triangle(body(side * 6.f, -10),
                           body(side * (12.f + evolution * 3), -24 - evolution * 3.f),
                           body(side * 11.f, -2),
                           ivory);
                if (evolution >= 1)
                {
                    r.Quad(body(side * 10.f, 0),
                           body(side * (18.f + evolution * 2), -7),
                           body(side * 20.f, 8),
                           body(side * 8.f, 12),
                           shell);
                }
                if (evolution >= 2)
                {
                    r.Triangle(
                        body(side * 13.f, 7), body(side * 22.f, 21), body(side * 7.f, 17), ivory);
                }
                r.Line(body(side * 3.f, -7), body(side * 8.f, -9), 2 * z, core);
            }
            r.Line(body(0, 0), body(0, 21 + evolution * 3.f), 2 * z, core);
            if (evolution == 3)
            {
                r.Quad(body(0, -29), body(5, -19), body(0, -13), body(-5, -19), core);
            }
        }
        else if (IsRangedYokai(owner->yokai))
        {
            // An armored lantern beast: shell ribs become barrel plates; eye becomes chamber.
            float width = 14 + evolution * 3.f;
            r.Ellipse(ghost, width * z, (14 + evolution * 2.f) * z, shell);
            for (int plate = 0; plate <= evolution; ++plate)
            {
                float y = -12 + plate * 7.f;
                r.Quad(body(-width, y), body(0, y - 5), body(width, y), body(0, y + 4), shell);
                r.Line(body(-width, y), body(0, y - 5), 2 * z, ivory);
                r.Line(body(0, y - 5), body(width, y), 1 * z, ivory);
            }
            for (int side : {-1, 1})
            {
                r.Triangle(body(side * 8.f, 10),
                           body(side * (13.f + evolution * 3), 24),
                           body(side * 3.f, 15),
                           ivory);
                if (evolution >= 2)
                {
                    r.Triangle(body(side * width, -2),
                               body(side * (width + 9), -20),
                               body(side * 8.f, -12),
                               shell);
                }
            }
            r.Ellipse(body(0, 5), (7 + evolution) * z, (7 + evolution) * z, Color(25, 24, 32));
            r.Ellipse(body(0, 5), (4 + evolution) * z, (4 + evolution) * z, core);
            if (evolution == 3)
            {
                r.Line(body(-12, 5), body(-12, 17), 3 * z, core);
                r.Line(body(12, 5), body(12, 17), 3 * z, core);
            }
        }
        else
        {
            // A crouching predator develops armored forepaws and hooked talons.
            r.Ellipse(body(0, 4), (12 + evolution * 2.f) * z, 13 * z, shell);
            r.Line(body(8, 10), body(21 + evolution * 3.f, 20), 5 * z, shell);
            r.Line(body(21 + evolution * 3.f, 20), body(28 + evolution * 3.f, 7), 3 * z, ivory);
            r.Quad(body(-12, -13), body(12, -13), body(9, 1), body(0, 7), shell);
            for (int side : {-1, 1})
            {
                r.Triangle(
                    body(side * 4.f, -12), body(side * 14.f, -25), body(side * 12.f, -5), ivory);
                float paw = 12 + evolution * 4.f;
                r.Line(body(side * 7.f, 4), body(side * paw, 14), (7 + evolution * 2.f) * z, shell);
                for (int claw = 0; claw < 3; ++claw)
                {
                    float x = side * (paw - 5 + claw * 4);
                    r.Line(body(x, 14), body(x + side * 3, 23 + evolution * 2.f), 2 * z, ivory);
                }
                for (int plate = 0; plate < evolution; ++plate)
                {
                    r.Triangle(body(side * paw, 8 - plate * 4.f),
                               body(side * (paw + 7), 2 - plate * 5.f),
                               body(side * (paw - 4), 4 - plate * 4.f),
                               ivory);
                }
                r.Line(body(side * 3.f, -6), body(side * 8.f, -8), 2 * z, core);
                if (evolution == 3)
                {
                    r.Ellipse(body(side * paw, 13), 3 * z, 3 * z, core);
                }
            }
        }
        r.Text(ghost.x - 28 * z, ghost.y + 38 * z, owner->YokaiName(), evolutionInk, .55f * z);
    }
    if (owner->transformPhase > 0)
    {
        float radius = (1 - owner->transformPhase) * 85 * z;
        for (int i = 0; i < 32; ++i)
        {
            float a = i * Pi / 16;
            r.Line(
                {p.x + std::cos(a) * radius, p.y - 24 * z + std::sin(a) * radius * .5f},
                {p.x + std::cos(a + .1f) * radius, p.y - 24 * z + std::sin(a + .1f) * radius * .5f},
                2 * z,
                Color(145, 255, 222, owner->transformPhase));
        }
    }
}

void PrototypeWorld::Rift(PrototypeRenderer& r, float x, float y)
{
    Point base = Project(x, y);
    float z = zoom_;
    Ink red = Emissive(memory_ ? Color(97, 225, 193) : Color(237, 61, 103), 4);
    r.Ellipse(base, 46 * z, 15 * z, Color(101, 21, 48, .6f));
    r.Glow({base.x, base.y - 54 * z}, 100 * z, red);
    float wobble = distortion_ ? std::sin(time_ * 2) * 8 : 0;
    Point top{base.x + (15 + wobble) * z, base.y - 129 * z};
    r.Quad({base.x - 13 * z, base.y - 10 * z},
           {base.x - 18 * z, base.y - 63 * z},
           top,
           {base.x + 17 * z, base.y - 48 * z},
           Color(5, 6, 18));
    r.Line({base.x - 13 * z, base.y - 10 * z}, {base.x - 18 * z, base.y - 63 * z}, 3 * z, red);
    r.Line({base.x - 18 * z, base.y - 63 * z}, top, 3 * z, red);
    r.Line(top, {base.x + 17 * z, base.y - 48 * z}, 2 * z, Emissive(Color(255, 161, 165), 4));
    r.Line({base.x + 17 * z, base.y - 48 * z}, {base.x - 13 * z, base.y - 10 * z}, 2 * z, red);
    for (int i = 0; i < 14; ++i)
    {
        float t = time_ * .25f + i * .42f;
        Point q{base.x + std::sin(t * 2) * 40 * z, base.y - std::fmod(t * 30, 150.f) * z};
        r.Rect(q.x, q.y, 2 * z, 5 * z, Color(255, 138, 151, .65f));
    }
    r.Text(base.x - 40 * z, base.y + 21 * z, "E / 보스 소환", red, .7f * z);
}

void PrototypeWorld::Hud(PrototypeRenderer& r)
{
    if (overworld_)
    {
        BossRoomHud(r);
        return;
    }
    if (level_.society.enabled)
    {
        LivingHud(r);
        if (TravelMenuOpen())
        {
            DrawTravelMenu(r);
        }
        return;
    }
    float uiScale = std::min(1.f, std::min(r.Width() / 1280.f, r.Height() / 800.f));
    r.SetScale(uiScale);
    float w = r.Width() / uiScale, h = r.Height() / uiScale;
    Ink muted = Color(144, 164, 176), white = Color(231, 241, 235), cyan = Color(109, 234, 207);
    Ink red = Color(245, 97, 133), gold = Color(243, 196, 113);
    r.Rect(0, 0, w, 93, Color(8, 15, 23, .97f));
    r.Text(27, 10, "LEVEL 01 / 영혼의 파밍", muted, .7f);
    r.Text(27, 35, "이름 없는 거리", white, 1.35f);
    r.Text(500,
           10,
           "체력 " + std::to_string(int(level_.Player().health)) + " / "
               + std::to_string(int(level_.MaximumHealth())),
           white,
           .7f);
    r.Rect(500, 36, 240, 9, Color(52, 40, 54));
    r.Rect(500, 36, 240 * level_.Player().health / level_.MaximumHealth(), 9, red);
    std::string xp = level_.Player().level >= 10
                         ? "최대 레벨"
                         : "경험치 " + std::to_string(level_.Player().experience) + " / "
                               + std::to_string(level_.ExperienceRequired());
    r.Text(500, 51, "LV." + std::to_string(level_.Player().level) + "   " + xp, cyan, .68f);
    r.Rect(500, 76, 240, 4, Color(34, 55, 62));
    r.Rect(500,
           76,
           240
               * (level_.Player().level >= 10
                      ? 1.f
                      : float(level_.Player().experience) / level_.ExperienceRequired()),
           4,
           cyan);
    std::ostringstream seed;
    seed << "SEED " << seed_;
    r.Text(w - 302, 16, seed.str(), muted, .68f);
    r.Text(w - 302,
           42,
           "영혼포 +" + std::to_string(level_.Player().weaponRank) + " / 처치 "
               + std::to_string(level_.kills),
           gold,
           .83f);
    r.Rect(26, 111, 354, 137, Color(8, 17, 24, .94f));
    r.Rect(26, 111, 3, 137, cyan);
    r.Text(42, 120, "목표 / 파밍 후 수문장에게 도전", cyan, .78f);
    r.Text(42, 149, level_.Objective(), white, .66f);
    r.Text(42,
           174,
           "처치 " + std::to_string(level_.kills) + "/12   레벨 "
               + std::to_string(level_.Player().level) + "/3   강화 "
               + std::to_string(level_.Player().weaponRank) + "/1",
           gold,
           .67f);
    std::ostringstream stats;
    stats << std::fixed << std::setprecision(2) << "공격 " << int(level_.Damage()) << "   간격 "
          << level_.Cooldown() << "초   사거리 " << int(level_.Range());
    r.Text(42, 199, stats.str(), muted, .66f);
    r.Text(42,
           223,
           level_.Player().magnetTime > 0
               ? "자석 " + std::to_string(int(level_.Player().magnetTime) + 1)
                     + "초 / 획득 범위 440"
               : "기본 자동 줍기 / 회복은 체력이 부족할 때",
           cyan,
           .65f);

    r.Rect(w - 190, 110, 164, 176, Color(8, 17, 24, .94f));
    r.Text(w - 177, 119, "주변 적 / 전리품", muted, .67f);
    float mx = w - 108, my = 207;
    r.Line({mx - 66, my}, {mx + 66, my}, 1, Color(40, 66, 71));
    r.Line({mx, my - 55}, {mx, my + 55}, 1, Color(40, 66, 71));
    for (const auto& e : level_.Enemies())
    {
        float x = std::max(-65.f, std::min(65.f, e->Position().x * .12f));
        float y = std::max(-54.f, std::min(54.f, e->Position().y * .12f));
        r.Ellipse({mx + x, my + y}, e->boss ? 5.f : 3.f, e->boss ? 5.f : 3.f, red);
    }
    for (const auto& item : level_.Loot())
    {
        if (Distance(item->Position().x, item->Position().y) < 500)
        {
            r.Rect(mx + item->Position().x * .12f, my + item->Position().y * .12f, 2, 2, gold);
        }
    }
    if (level_.state == RunState::BossReady)
    {
        float d = Distance(level_.Portal().Position().x, level_.Portal().Position().y);
        float factor = .12f * std::min(1.f, 480.f / std::max(1.f, d));
        r.Ellipse({mx + level_.Portal().Position().x * factor,
                   my + level_.Portal().Position().y * factor},
                  5,
                  5,
                  red);
        r.Text(w - 177, 260, "균열까지 " + std::to_string(int(d)), red, .65f);
    }
    r.Ellipse({mx, my}, 4, 4, cyan);
    for (const auto& enemy : level_.Enemies())
    {
        if (enemy->boss)
        {
            float bx = w * .5f - 200;
            r.Rect(bx - 12, 104, 424, 57, Color(15, 10, 21, .95f));
            r.Text(bx, 111, "보스 / 균열의 수문장", red, .85f);
            r.Rect(bx, 140, 400, 8, Color(52, 26, 40));
            r.Rect(bx, 140, 400 * enemy->health / enemy->maximumHealth, 8, red);
        }
    }
    float foot = h - 146;
    r.Rect(26, foot, 300, 77, Color(8, 17, 24, .96f));
    r.Text(43, foot + 9, "요괴 / 원거리 자동 조준", muted, .7f);
    r.Text(43,
           foot + 34,
           level_.Player().weapon ? "영혼포 / 자동 사격 중" : "동행 중 / Q로 무기 변신",
           cyan,
           .84f);
    r.Rect(345, foot, w - 371, 77, Color(8, 17, 24, .96f));
    r.Text(363, foot + 9, "동료의 조언", muted, .67f);
    r.Text(363, foot + 32, level_.Dialogue(level_.Player().weapon), white, .78f);
    r.Rect(0, h - 49, w, 49, Color(8, 15, 23, .99f));
    r.Text(27,
           h - 40,
           "WASD 이동   Q 무기 변신 / 자동 사격   C 사거리   E 보스 소환   ESC 종료",
           muted,
           .68f);
    const PostSettings& post = r.Effects();
    r.Text(27,
           h - 19,
           std::string("H 후처리 ") + (post.enabled ? "ON" : "OFF")
               + "   B 블룸   N 비네트   M 흐림   [ / ] 노출   0 효과 초기화",
           cyan,
           .6f);
    if (debug_)
    {
        std::ostringstream s;
        s << "청크 " << player_.cx << "," << player_.cy << " / " << chunks_.size() << "개";
        r.Text(32, 262, s.str(), cyan, .75f);
    }
    if (level_.state == RunState::Won || level_.state == RunState::Lost)
    {
        float cx = w * .5f, cy = h * .44f;
        r.Rect(cx - 265, cy - 58, 530, 132, Color(6, 13, 23, .96f));
        r.Text(cx - 215,
               cy - 42,
               level_.state == RunState::Won ? "레벨 1 완료 / 수문장 격파" : "쓰러졌습니다",
               level_.state == RunState::Won ? cyan : red,
               1.2f);
        r.Text(cx - 215, cy + 2, "R을 누르면 같은 맵에서 다시 시작합니다.", white, .8f);
        r.Text(cx - 215, cy + 35, "새 실행에서는 다른 시드의 맵이 생성됩니다.", muted, .73f);
    }
    r.SetScale(1);
}

void PrototypeWorld::PrepareArt()
{
    if (art_ || artFailed_)
    {
        return;
    }
    try
    {
        art_ = Art::WorldArt::Shared();
    }
    catch (const std::exception& e)
    {
        artFailed_ = true;
        std::cerr << "[WORLD ART] " << e.what() << '\n';
        RenderDiagnostics::Get().Event("world_art_error", e.what());
    }
}

void PrototypeWorld::Draw(PrototypeRenderer& r)
{
    PrepareArt();
    zoom_ = std::min(r.Width() / 1280.f, r.Height() / 800.f);
    center_ = {r.Width() * .48f, r.Height() * .54f};
    activeRenderer_ = &r;
    if (overworld_)
    {
        DrawBossRoom(r);
    }
    level_.Graph().Render(*this, RenderLayer::Ground, RenderLayer::Weather);
    if (overworld_)
    {
        const auto& sim = level_.society;
        if (sim.arenaHitTime > 0)
        {
            auto hit = Project(sim.arenaHitPoint.x - arenaPosition_.x,
                               sim.arenaHitPoint.y - arenaPosition_.y,
                               sim.arenaPlayerHit ? 28.f : 45.f);
            if (art_)
            {
                art_->BossHitFx(r, hit, zoom_, .37f - sim.arenaHitTime);
            }
            r.Glow(hit, 21 * zoom_, Color(255, 188, 110, sim.arenaHitTime * 1.3f));
        }
        if (sim.arenaBreakTime > 0)
        {
            if (const auto* boss = level_.Graph().Get<NpcActor>(sim.arenaBoss))
            {
                auto position = boss->Position();
                float progress = 1.f - sim.arenaBreakTime / .45f;
                Ring(r, position.x, position.y, 34.f + progress * 104.f,
                     Color(119, 240, 255, 1 - progress), 3.f);
                r.Glow(Project(position.x, position.y, 44), 62 * zoom_,
                       Color(115, 236, 255, (1 - progress) * .8f));
            }
        }
    }
    activeRenderer_ = nullptr;
}

void PrototypeWorld::DrawBossRoom(PrototypeRenderer& r)
{
    r.Rect(0, 0, float(r.Width()), float(r.Height()), Color(15, 17, 25));
    auto project = [&](float x, float y)
    {
        return Project(x - arenaPosition_.x, y - arenaPosition_.y);
    };
    if (!art_ || !art_->Arena(r, arenaRegion_, project(ArenaCenter, ArenaCenter), ArenaScale * zoom_))
    {
        const float low = ArenaCenter - ArenaHalf, high = ArenaCenter + ArenaHalf;
        r.Quad(project(low, low), project(high, low), project(high, high),
               project(low, high), Color(53, 46, 56));
    }
    auto door = project(ArenaCenter, ArenaEntry);
    r.Ellipse(door, 19 * zoom_, 7 * zoom_, Color(117, 222, 213, .65f));
    r.Text(door.x - 17 * zoom_, door.y + 9 * zoom_, "E 출구",
           Color(142, 233, 223), .56f * zoom_);
    auto drawFootprint = [&](const ArenaAttack& attack, bool released)
    {
        auto danger = attack.pattern == ArenaPattern::Poison
                                ? Color(151, 234, 74, attack.lingering ? .55f : .32f)
                                : Color(245, 77, 55, .36f);
        if (released)
        {
            danger = Emissive(danger, 2.2f);
            danger.a = std::max(0.f, .60f * (1.f - level_.society.arenaReleaseAge / .4f));
        }
        if (attack.pattern == ArenaPattern::Charge)
        {
            const auto direction = attack.direction;
            FarmPoint width{-direction.y * attack.radius, direction.x * attack.radius};
            FarmPoint end{attack.origin.x + direction.x * attack.reach,
                          attack.origin.y + direction.y * attack.reach};
            r.Quad(project(attack.origin.x + width.x, attack.origin.y + width.y),
                   project(end.x + width.x, end.y + width.y),
                   project(end.x - width.x, end.y - width.y),
                   project(attack.origin.x - width.x, attack.origin.y - width.y), danger);
        }
        else if (attack.pattern == ArenaPattern::Cross)
        {
            auto strip = [&](float halfWidth, float halfHeight)
            {
                float x = attack.origin.x, y = attack.origin.y;
                r.Quad(project(x - halfWidth, y - halfHeight), project(x + halfWidth, y - halfHeight),
                       project(x + halfWidth, y + halfHeight), project(x - halfWidth, y + halfHeight),
                       danger);
            };
            strip(attack.reach, attack.radius);
            strip(attack.radius, attack.reach);
        }
        else if (attack.pattern == ArenaPattern::Fan)
        {
            float heading = std::atan2(attack.direction.y, attack.direction.x);
            auto edge = [&](int i)
            {
                float angle = heading + (i / 16.f * 2 - 1) * attack.radius;
                return project(attack.origin.x + std::cos(angle) * attack.reach,
                               attack.origin.y + std::sin(angle) * attack.reach);
            };
            for (int i = 0; i < 16; ++i)
            {
                r.Triangle(project(attack.origin.x, attack.origin.y), edge(i), edge(i + 1), danger);
            }
        }
        else if (attack.pattern == ArenaPattern::Circle || attack.pattern == ArenaPattern::Poison
                 || attack.pattern == ArenaPattern::Pounce || attack.pattern == ArenaPattern::Ring
                 || attack.pattern == ArenaPattern::BloodSeal || attack.pattern == ArenaPattern::Core)
        {
            auto rim = [&](float angle, float radius)
            {
                return project(attack.origin.x + std::cos(angle) * radius,
                               attack.origin.y + std::sin(angle) * radius);
            };
            for (int i = 0; i < 48; ++i)
            {
                float a = i * Pi / 24, b = (i + 1) * Pi / 24;
                if (attack.pattern == ArenaPattern::Ring)
                {
                    r.Quad(rim(a, attack.radius), rim(a, attack.reach), rim(b, attack.reach),
                           rim(b, attack.radius), danger);
                }
                else if (attack.pattern == ArenaPattern::BloodSeal || attack.pattern == ArenaPattern::Core)
                {
                    auto edge = [&](float angle)
                    {
                        float x = std::cos(angle), y = std::sin(angle);
                        float horizontal = std::abs(x) < .0001f ? 100000.f
                            : (ArenaCenter + (x > 0 ? ArenaHalf : -ArenaHalf) - attack.origin.x) / x;
                        float vertical = std::abs(y) < .0001f ? 100000.f
                            : (ArenaCenter + (y > 0 ? ArenaHalf : -ArenaHalf) - attack.origin.y) / y;
                        return std::min(horizontal, vertical);
                    };
                    r.Quad(rim(a, attack.radius), rim(a, edge(a)), rim(b, edge(b)),
                           rim(b, attack.radius), danger);
                }
                else
                {
                    r.Triangle(project(attack.origin.x, attack.origin.y), rim(a, attack.radius),
                               rim(b, attack.radius), danger);
                }
            }
            Ring(r, attack.origin.x - arenaPosition_.x, attack.origin.y - arenaPosition_.y,
                 attack.radius, attack.pattern == ArenaPattern::BloodSeal || attack.pattern == ArenaPattern::Core
                                    ? Color(107, 255, 224) : danger, 2.f);
        }
    };
    const auto& attack = level_.society.arenaAttack;
    drawFootprint(attack, false);
    const auto& released = level_.society.arenaRelease;
    if (released.pattern != ArenaPattern::None && level_.society.arenaReleaseAge < .4f)
    {
        drawFootprint(released, true);
    }
    if (art_)
    {
        const auto& sim = level_.society;
        art_->BossAttackFx(r, arenaRegion_, attack, project(attack.origin.x, attack.origin.y), zoom_);
        if (sim.arenaReleaseAge < .65f)
        {
            const auto& release = sim.arenaRelease;
            art_->BossAttackFx(r, arenaRegion_, release, project(release.origin.x, release.origin.y),
                               zoom_, sim.arenaReleaseAge);
        }
    }
    const auto& trial = level_.society.arenaTrial;
    if (trial.phase > 0 && level_.state != RunState::Lost)
    {
        const auto* boss = level_.Graph().Get<NpcActor>(level_.society.arenaBoss);
        if (trial.active && boss)
        {
            auto position = boss->Position();
            Ring(r, position.x, position.y, 57.f, Color(97, 203, 255, .75f), 2.5f);
        }
        for (unsigned i = 0; i < trial.DeviceCount(); ++i)
        {
            const auto device = ArenaDevice(arenaRegion_, i);
            const bool used = (trial.used & (1u << i)) != 0;
            const bool ready = trial.active && !used
                               && (arenaRegion_ == 1 || i == trial.UsedCount());
            const bool purified = arenaRegion_ == 1 && trial.neutralizedPool == int(i);
            auto color = purified ? Color(117, 255, 173)
                         : ready ? Color(100, 238, 255) : Color(121, 145, 156);
            auto p = project(device.x, device.y);
            Ring(r, device.x - arenaPosition_.x, device.y - arenaPosition_.y, 34, color, 2.f);
            r.Glow(p, (ready ? 27 : 14) * zoom_, color);
            if (art_)
            {
                art_->BossDevice(r, arenaRegion_, i, p, zoom_, used ? .72f : 1.f,
                                 trial.mechanismAge[i]);
                auto offset = art_->BossDeviceEffect(arenaRegion_, i, zoom_);
                Point focus{p.x + offset.x, p.y + offset.y};
                if (ready || purified)
                {
                    float pulse = .65f + .2f * std::sin(time_ * 5.f);
                    auto glow = color;
                    glow.a = pulse;
                    r.Glow(focus, 18.f * zoom_, glow);
                }
                if (trial.mechanismAge[i] >= 0 && trial.mechanismAge[i] < .65f)
                {
                    float progress = trial.mechanismAge[i] / .65f;
                    r.Ellipse(focus, (12 + progress * 24) * zoom_,
                              (6 + progress * 10) * zoom_,
                              Color(126, 246, 226, (1 - progress) * .8f));
                }
            }
            std::string label = used ? "완료"
                                : purified ? "정화수 / 도약 유도 "
                                : arenaRegion_ == 2 && ready ? "안전 원 " : "";
            if (!used)
            {
                label += ArenaDeviceName(arenaRegion_);
                if (arenaRegion_ == 0)
                {
                    label += " " + std::to_string(i + 1);
                }
            }
            r.Text(p.x - 20 * zoom_, p.y - 22 * zoom_, label, color, .64f * zoom_);

        }
    }
}

void PrototypeWorld::BossRoomHud(PrototypeRenderer& r)
{
    float scale = std::min(1.f, std::min(r.Width() / 1280.f, r.Height() / 800.f));
    r.SetScale(scale);
    float w = r.Width() / scale, h = r.Height() / scale;
    auto panel = Color(13, 20, 30, .96f);
    auto white = Color(231, 242, 247);
    auto gold = Color(255, 199, 115);
    const auto& hero = level_.Player();
    const auto& sim = level_.society;
    if (sim.arenaPlayerHit && sim.arenaHitTime > 0)
    {
        auto hit = Color(210, 46, 44, sim.arenaHitTime * 1.5f);
        r.Rect(0, 90, 12, h - 178, hit);
        r.Rect(w - 12, 90, 12, h - 178, hit);
    }
    const auto* boss = level_.Graph().Get<NpcActor>(sim.arenaBoss);
    DrawPlayerStatus(r);
    if (boss && boss->health > 0)
    {
        r.Text(w * .48f, 12, boss->Name(), gold, .8f);
        r.Rect(w * .48f, 40, w * .27f, 10, Color(54, 42, 53));
        r.Rect(w * .48f, 40, w * .27f * boss->health / boss->maximumHealth, 10,
               Color(231, 87, 95));
        for (float threshold : {.50f, .15f})
        {
            r.Rect(w * (.48f + .27f * threshold), 38, 2, 14, gold);
        }
    }
    r.Rect(0, h - 88, w, 88, panel);
    const auto& attack = sim.arenaAttack;
    if (level_.state == RunState::Lost)
    {
        r.Text(24, h - 70, "쓰러졌습니다. R로 입구에 돌아가 다시 도전하세요.", gold, .82f);
    }
    else if (sim.arenaCleared)
    {
        r.Text(24, h - 70, "보스 격파 완료. E로 입구에 돌아가세요.", gold, .82f);
    }
    else if (sim.arenaTrial.active)
    {
        const auto& trial = sim.arenaTrial;
        const char* titles[] = {"흉갑 파괴", "독샘 역류", "핵 과열"};
        std::string label = trial.phase == 1 ? "체력 50% / " : "발악 15% / ";
        label += std::string(titles[arenaRegion_]) + " "
                 + std::to_string(trial.UsedCount()) + "/"
                 + std::to_string(trial.DeviceCount());
        std::string hint = arenaRegion_ == 0 ? "봉인석 뒤에서 돌진 유도 → 옆으로 회피"
                           : arenaRegion_ == 1 ? "배수구에 독 유도 → 생성된 정화수에 도약 유도"
                                               : "빛나는 기둥의 원으로 이동 → 폭주 순간 피뢰";
        r.Text(24, h - 76, label, gold, .8f);
        if (attack.pattern != ArenaPattern::None)
        {
            hint += "   |   " + std::string(attack.name) + " "
                    + std::to_string(int(std::ceil(std::max(0.f, attack.remaining)))) + "초";
        }
        r.Text(24, h - 49, hint, white, .67f);
    }
    else if (attack.pattern != ArenaPattern::None)
    {
        const auto seconds = std::to_string(int(std::ceil(std::max(0.f, attack.remaining))));
        r.Text(24, h - 70, std::string(attack.name) + "  " + seconds + "초", gold, .82f);
    }
    else
    {
        r.Text(24, h - 70, sim.dialogue, white, .76f);
    }

    r.SetScale(1);
}

void PrototypeWorld::Ring(
    PrototypeRenderer& r, float x, float y, float radius, Ink ink, float width)
{
    for (int i = 0; i < 64; ++i)
    {
        float a = i * Pi / 32, b = (i + 1) * Pi / 32;
        r.Line(Project(x + std::cos(a) * radius, y + std::sin(a) * radius),
               Project(x + std::cos(b) * radius, y + std::sin(b) * radius),
               width * zoom_,
               ink);
    }
}

void PrototypeWorld::Enemy(PrototypeRenderer& r, const EnemyActor& enemy)
{
    if (art_)
    {
        auto p = Project(enemy.Position().x, enemy.Position().y);
        if (p.x < -120 || p.x > r.Width() + 120 || p.y < -120 || p.y > r.Height() + 160)
        {
            return;
        }
        float z = zoom_ * (enemy.boss ? 1.8f : 1);
        r.Ellipse(p, 16 * z, 5 * z, Color(0, 0, 0, .5f));
        art_->Enemy(r, enemy, p, z, time_);
        return;
    }
    Point p = Project(enemy.Position().x, enemy.Position().y);
    float z = zoom_ * (enemy.boss ? 1.8f : 1.f);
    Ink flesh = enemy.hitFlash > 0 ? Color(255, 220, 211) : Color(126, 49, 69);
    r.Ellipse(p, 18 * z, 6 * z, Color(0, 0, 0, .7f));
    r.Line({p.x - 5 * z, p.y - 21 * z}, {p.x - 11 * z, p.y}, 5 * z, Color(57, 31, 45));
    r.Line({p.x + 5 * z, p.y - 21 * z}, {p.x + 11 * z, p.y}, 5 * z, Color(57, 31, 45));
    r.Quad({p.x - 12 * z, p.y - 43 * z},
           {p.x + 12 * z, p.y - 43 * z},
           {p.x + 8 * z, p.y - 15 * z},
           {p.x - 8 * z, p.y - 15 * z},
           flesh);
    r.Ellipse({p.x, p.y - 49 * z}, 11 * z, 12 * z, flesh);
    r.Triangle({p.x - 10 * z, p.y - 50 * z},
               {p.x - 18 * z, p.y - 72 * z},
               {p.x - 2 * z, p.y - 57 * z},
               Color(222, 180, 154));
    r.Triangle({p.x + 10 * z, p.y - 50 * z},
               {p.x + 18 * z, p.y - 72 * z},
               {p.x + 2 * z, p.y - 57 * z},
               Color(222, 180, 154));
    r.Line({p.x - 7 * z, p.y - 50 * z},
           {p.x + 7 * z, p.y - 50 * z},
           3 * z,
           Emissive(Color(255, 91, 105), 3));
    r.Line({p.x - 11 * z, p.y - 39 * z}, {p.x - 22 * z, p.y - 16 * z}, 5 * z, flesh);
    r.Line({p.x + 11 * z, p.y - 39 * z}, {p.x + 22 * z, p.y - 16 * z}, 5 * z, flesh);
    for (int side = -1; side <= 1; side += 2)
    {
        for (int digit = 0; digit < 3; ++digit)
        {
            r.Line({p.x + side * (20.f + digit * 2) * z, p.y - 17 * z},
                   {p.x + side * (23.f + digit * 3) * z, p.y - (8 - digit * 2) * z},
                   1.5f * z,
                   Color(222, 180, 154));
        }
        for (int rib = 0; rib < 3; ++rib)
        {
            r.Line({p.x + side * 2 * z, p.y - (36 - rib * 5) * z},
                   {p.x + side * 8 * z, p.y - (33 - rib * 5) * z},
                   1.5f * z,
                   Color(175, 112, 119));
        }
    }
    r.Rect(p.x - 5 * z, p.y - 44 * z, 10 * z, 4 * z, Color(34, 17, 28));
    for (int tooth = 0; tooth < 3; ++tooth)
    {
        r.Triangle({p.x + (-4 + tooth * 3) * z, p.y - 44 * z},
                   {p.x + (-2 + tooth * 3) * z, p.y - 44 * z},
                   {p.x + (-3 + tooth * 3) * z, p.y - 41 * z},
                   Color(222, 180, 154));
    }
    r.Rect(p.x - 17 * z, p.y - 80 * z, 34 * z, 3 * z, Color(40, 19, 32));
    r.Rect(p.x - 17 * z,
           p.y - 80 * z,
           34 * z * enemy.health / enemy.maximumHealth,
           3 * z,
           Color(247, 94, 117));
}

void PrototypeWorld::Loot(PrototypeRenderer& r, const LootActor& item)
{
    Point p = Project(item.Position().x, item.Position().y, 10 + std::sin(item.age * 3) * 3);
    float z = zoom_;
    Ink color = item.kind == LootKind::Upgrade  ? Color(255, 192, 90)
                : item.kind == LootKind::Heal   ? Color(111, 250, 135)
                : item.kind == LootKind::Magnet ? Color(207, 124, 255)
                                                : Color(90, 222, 255);
    r.Glow(p, 20 * z, color);
    r.Quad({p.x, p.y - 8 * z},
           {p.x + 7 * z, p.y},
           {p.x, p.y + 8 * z},
           {p.x - 7 * z, p.y},
           Emissive(color, 2));
    const char* label = item.kind == LootKind::Upgrade  ? "강화"
                        : item.kind == LootKind::Heal   ? "회복"
                        : item.kind == LootKind::Magnet ? "자석"
                                                        : "영혼석";
    r.Text(p.x - 15 * z, p.y + 12 * z, label, color, .5f * z);
}

void PrototypeWorld::DrawUI(PrototypeRenderer& r)
{
    activeRenderer_ = &r;
    level_.Graph().Render(*this, RenderLayer::UI, RenderLayer::UI);
    if (itemPanel_ != ItemPanel::None)
    {
        DrawItemPanel(r);
    }
    if (DialogueOpen())
    {
        DrawDialogue(r);
    }
    activeRenderer_ = nullptr;
}

bool PrototypeWorld::SelfTest()
{
    auto require = [](bool pass, const char* name)
    {
        std::cout << (pass ? "PASS " : "FAIL ") << name << '\n';
        return pass;
    };
    bool ok = LevelOne::SelfTest();
    ok = LivingWorld::SelfTest() && ok;
    {
        PrototypeWorld roster(2026);
        roster.Key('\t', true);
        roster.Key('\t', false);
        auto rows = roster.NpcPanelResidents();
        roster.ChangeNpcPage(99);
        bool paged = rows.size() == 30 && roster.npcPage_ == 3
                     && roster.NpcPanelHeight(rows.size()) <= 276;
        roster.Key('<', true);
        roster.Key('<', false);
        paged &= roster.npcPage_ == 2;
        auto serial = roster.level_.Weapon().animationSerial;
        roster.MouseAttack(1200, 592, 1280, 800);
        ok &= require(paged && roster.npcPage_ == 3 && roster.level_.Weapon().animationSerial == serial,
                      "TAB roster shows eight rows per page and page buttons never attack");
        roster.TravelToVillage(1);
        rows = roster.NpcPanelResidents();
        bool reset = roster.npcPage_ == 0 && rows.size() == 30;
        roster.PreviewNpcPanel(-1);
        rows = roster.NpcPanelResidents();
        ok &= require(reset && rows.empty() && roster.npcPage_ == 0 && roster.NpcPanelHeight(0) == 100,
                      "village change resets roster pages and wilderness shows an empty compact panel");
    }
    {
        PrototypeWorld guide(2026);
        guide.BeginTutorial();
        bool opens = guide.DialogueOpen() && guide.tutorialLesson_ == 0;
        for (int i = 0; i < 40 && guide.DialogueOpen(); ++i)
        {
            guide.AdvanceDialogue();
        }
        ok &= require(opens && guide.level_.society.story.tutorialComplete && !guide.DialogueOpen()
                          && guide.level_.society.QuestStep() == 1,
                      "tutorial teaches commands without changing quests and records completion");
        guide.Key('?', true);
        guide.Key('?', false);
        ok &= require(guide.DialogueOpen() && guide.tutorialLesson_ == 0,
                      "F1 command reopens completed tutorial");
    }
    {
        PrototypeWorld defense(2026);
        auto& sim = defense.level_.society;
        NpcActor* guard = nullptr;
        NpcActor* civilian = nullptr;
        for (auto* npc : defense.level_.Graph().Query<NpcActor>())
        {
            npc->enabled = false;
            if (npc->Parent() != sim.town) continue;
            if (!guard && npc->job == NpcJob::Guard) guard = npc;
            if (!civilian && npc->job == NpcJob::Merchant) civilian = npc;
        }
        bool alarm = false, held = true, intercepted = false, defeated = false;
        if (guard && civilian)
        {
            guard->enabled = civilian->enabled = true;
            guard->local = {1150, 0};
            civilian->local = {1100, 0};
            defense.level_.Player().enabled = false;
            auto& monster = defense.level_.Graph().Spawn<NpcActor>(sim.town, "성문 방어 실전 검증", NpcJob::Wraith);
            monster.local = monster.home = {1250, 0};
            for (int frame = 0; frame < 800 && monster.health > 0; ++frame)
            {
                defense.Update(.05f);
                auto* village = defense.level_.Graph().Get<TownActor>(sim.town);
                alarm |= village->gateSealed;
                held &= monster.local.x >= 1190;
                intercepted |= guard->local.x >= 1190;
            }
            defeated = monster.health == 0 && guard->victories > 0 && civilian->health == 100;
        }
        ok &= require(alarm && held && intercepted && defeated,
                      "village guard crosses the real gate to intercept and defeat a monster while civilians stay safe");
    }
    {
        PrototypeWorld hunt(2026);
        NpcActor* hunter = nullptr;
        NpcActor* prey = nullptr;
        for (auto* npc : hunt.level_.Graph().Query<NpcActor>())
        {
            npc->tickEnabled = false;
            if (!hunter && npc->job == NpcJob::Hunter && !npc->courier
                && npc->Parent() == hunt.level_.society.town)
            {
                hunter = npc;
            }
            if (npc->huntingGround && npc->local.x > 0 && npc->Parent() == hunt.level_.society.town)
            {
                prey = npc;
            }
            else if (npc->job == NpcJob::Wraith)
            {
                npc->health = 0;
            }
        }
        bool completed = false, arrows = false, outside = false;
        int money = hunt.level_.society.gold;
        if (hunter && prey)
        {
            hunter->tickEnabled = prey->tickEnabled = true;
            hunter->local = {950, 0};
            hunter->wealthWeight = 1;
            hunter->insightWeight = hunter->raidWeight = 0;
            hunter->goods = 0;
            hunter->decision = 0;
            hunter->rangedCombat = true;
            hunt.level_.Player().enabled = false;
            for (int i = 0; i < 1800 && hunter->victories == 0; ++i)
            {
                hunt.Update(.05f);
                outside |= hunter->local.x > 1160;
                for (auto* shot : hunt.level_.Graph().Query<ProjectileActor>())
                {
                    arrows |= shot->sourceNpc == hunter->Id();
                }
            }
            completed = hunter->victories > 0 && hunter->goods >= 2 && prey->health == 0;
        }
        ok &= require(completed && outside && arrows && hunt.level_.society.gold == money,
                      "hunter physically exits village gates and kills wilderness prey with credited NPC projectiles");
    }
    {
        PrototypeWorld conversation(2026);
        for (auto* site : conversation.level_.Graph().Query<TownSiteActor>())
        {
            site->local.x += 10000;
        }
        auto residents = conversation.level_.Graph().Query<NpcActor>();
        for (auto* npc : residents)
        {
            npc->local.x += 10000;
        }
        conversation.Key('e', true);
        conversation.Key('e', false);
        ok &= require(!conversation.DialogueOpen(),
                      "idle and empty-space interaction never show a dialogue panel");
        auto* resident = residents.front();
        auto point = resident->Position();
        resident->local.x += 45 - point.x;
        resident->local.y -= point.y;
        conversation.Key('e', true);
        conversation.Key('e', false);
        bool spoken = conversation.DialogueOpen() && conversation.dialogueSpeaker_ == resident->Name();
        int step = conversation.level_.society.QuestStep();
        conversation.MouseSkill();
        conversation.MouseAttack(0, 0, 1280, 800);
        conversation.Key('e', true);
        conversation.Key('e', false);
        ok &= require(spoken && !conversation.DialogueOpen() && conversation.level_.society.QuestStep() == step,
                      "NPC conversation opens on E and closing it never advances a quest or attacks");
        std::string longText = "백연: ";
        for (int i = 0; i < 30; ++i) longText += "마을 사람들의 기억을 이어 이름을 되찾자. ";
        conversation.OpenDialogue(longText);
        size_t count = conversation.dialogueLines_.size();
        conversation.level_.society.dialogue = "다른 상태 메시지";
        conversation.Key('e', true);
        conversation.Key('e', false);
        bool pages = count > 4 && conversation.dialoguePage_ == 1
                     && conversation.dialogueSpeaker_ == "백연";
        conversation.Key('w', true);
        ok &= require(pages && !conversation.DialogueOpen() && conversation.keys_['w'],
                      "long Korean dialogue paginates without losing text and walking dismisses it");
        conversation.OpenDialogue("백연: 이제 대화창을 닫아도 목표가 남아 있습니다.");
        conversation.MouseAttack(825, 371, 960, 600);
        ok &= require(!conversation.DialogueOpen(),
                      "dialogue close button uses framebuffer scaling at smaller window sizes");
    }
    {
        PrototypeWorld items(2026);
        items.Key('w', true);
        items.Key('i', true);
        items.Key('i', false);
        auto start = items.player_;
        items.MouseSkill();
        items.MouseAttack(640, 400, 1280, 800);
        items.Update(.04f);
        bool modal = items.itemPanel_ == ItemPanel::Inventory
                     && items.player_.x == start.x && items.player_.y == start.y
                     && !items.keys_['w'];
        modal &= items.CloseMenu() && !items.MenuOpen();
        ok &= require(modal, "inventory opens with I and consumes combat and movement input");

        items.PreviewInventory(true);
        auto& sim = items.level_.society;
        auto* merchant = sim.Merchant(items.level_.Graph(), sim.shopMerchant);
        bool opened = merchant && items.itemPanel_ == ItemPanel::Shop;
        ok &= require(opened, "interacting with a nearby merchant opens their shop away from market");
        if (opened)
        {
            int stock = merchant->goods, cash = merchant->gold;
            items.ClickItemPanel(900, 310, 1280, 800);
            bool bought = sim.gold == 65 && merchant->gold == cash + LivingWorld::HealPrice
                          && merchant->goods == stock - 1 && items.level_.Player().health == 92;
            items.MouseRight(900, 465, 1280, 800);
            bool sold = sim.goods == 2 && sim.gold == 73 && merchant->goods == stock
                        && merchant->gold == cash + LivingWorld::HealPrice - LivingWorld::StonePrice;
            ok &= require(bought && sold, "shop mouse buttons transfer exact stock money and healing");
            items.MouseAttack(900, 465, 1280, 800);
            bool stoneBought = sim.goods == 3 && sim.gold == 61 && merchant->goods == stock - 1;
            items.MouseRight(900, 465, 1280, 800);
            ok &= require(stoneBought && sim.goods == 2 && sim.gold == 69 && merchant->goods == stock,
                          "left click buys a listed stone and right click sells owned stock without casting a skill");
            sim.gold = 0;
            items.TradeFromPanel(true);
            bool rejected = merchant->goods == stock && items.level_.Player().health == 92;
            merchant->health = 0;
            items.Update(.01f);
            ok &= require(rejected && !items.MenuOpen(),
                          "shop rejects insufficient funds and closes when merchant dies");
        }
    }
    {
        PrototypeWorld transport(2026);
        transport.Move(0, VillagePortalY);
        transport.Key('e', true);
        transport.Key('e', false);
        bool portals = transport.TravelMenuOpen();
        auto start = transport.player_;
        transport.Key('s', true);
        transport.Update(.04f);
        transport.Key('s', false);
        portals &= transport.player_.cx == start.cx && transport.player_.cy == start.cy
                   && transport.player_.x == start.x && transport.player_.y == start.y;
        transport.level_.Player().yokaiGrowth[2].level = 6;
        for (int village = 0; village < int(VillageLayouts().size()); ++village)
        {
            if (!transport.TravelMenuOpen())
            {
                transport.Key('e', true);
                transport.Key('e', false);
            }
            portals &= transport.TravelMenuOpen();
            transport.Key(static_cast<unsigned char>('1' + village), true);
            transport.Key(static_cast<unsigned char>('1' + village), false);
            int nearby = -1;
            for (const auto* site : transport.level_.Graph().Query<TownSiteActor>())
            {
                if (site->site == TownSite::VillagePortal && Length(site->Position()) < 1)
                {
                    nearby = site->villageIndex;
                }
            }
            portals &= !transport.TravelMenuOpen() && nearby == village
                       && transport.Walkable(0, 0, 12)
                       && transport.level_.Player().yokaiGrowth[2].level == 6
                       && transport.level_.Graph().Query<TownActor>().size() == 7;
        }
        transport.Key('e', true);
        transport.Key('e', false);
        portals &= transport.CloseTravelMenu() && !transport.TravelMenuOpen();
        ok &= require(portals, "seven village portals travel safely and preserve growth and towns");
        bool destinations = true;
        int entrances = 0;
        for (const auto* site : transport.level_.Graph().Query<TownSiteActor>())
        {
            if (site->bossRegion >= 0)
            {
                const auto* town = transport.level_.Graph().Get<TownActor>(site->Parent());
                destinations &= town && town->index == BossArenas[site->bossRegion].village;
                ++entrances;
            }
        }
        ok &= require(destinations && entrances == 3,
                      "three persistent boss entrances belong to distinct destination villages");
    }
    {
        PrototypeWorld world(2026), same(2026);
        bool safe = true, deterministic = true;
        int wilderness = 0;
        for (auto* npc : world.level_.Graph().Query<NpcActor>())
        {
            if (!npc->wilderness)
            {
                continue;
            }
            ++wilderness;
            auto* chunk = world.level_.Graph().Get<ChunkActor>(npc->Parent());
            auto point = npc->Position();
            safe &= chunk && world.Walkable(point.x, point.y, 16);
            for (const auto& entry : world.chunkActors_)
            {
                if (entry.second == npc->Parent())
                {
                    safe &= !IsVillageChunk(entry.first.first, entry.first.second);
                }
            }
            auto* other = same.level_.Graph().Get<NpcActor>(npc->Id());
            deterministic &=
                other && other->local.x == npc->local.x && other->local.y == npc->local.y;
        }
        ok &= require(world.level_.Graph().Query<TownActor>().size() == 7,
                      "world retains exactly seven persistent villages");
        ok &= require(wilderness >= 48 && safe,
                      "random wilderness monsters spawn outside village chunks and buildings");
        ok &= require(deterministic, "same seed reproduces wilderness spawn layout");
        auto actorCount = world.level_.Graph().Size();
        world.Stream();
        ok &= require(world.level_.Graph().Size() == actorCount,
                      "repeated streaming does not duplicate towns or monsters");
        bool districtStyles = true;
        for (const auto& entry : world.chunks_)
        {
            const auto& chunk = entry.second;
            int walls = int(std::count(chunk.styles.begin(), chunk.styles.end(), 2));
            districtStyles &=
                chunk.village
                    ? walls <= 4 && chunk.plots.size() >= 4
                    : walls == 0 && std::count(chunk.styles.begin(), chunk.styles.end(), 0) == 0;
        }
        ok &= require(districtStyles,
                      "villages have defensive walls and wilderness has only ruins or plains");
        std::map<ActorId, FarmPoint> starts;
        for (auto* npc : world.level_.Graph().Query<NpcActor>())
        {
            if (npc->wilderness)
            {
                starts[npc->Id()] = npc->local;
            }
        }
        world.level_.state = RunState::Lost;
        for (int frame = 0; frame < 120; ++frame)
        {
            world.Update(.05f);
        }
        int moved = 0;
        bool bounded = true;
        for (auto* npc : world.level_.Graph().Query<NpcActor>())
        {
            if (!npc->wilderness)
            {
                continue;
            }
            moved += Length(Minus(npc->local, starts[npc->Id()])) > 5 ? 1 : 0;
            bounded &= Length(Minus(npc->local, npc->home)) <= (npc->fieldBoss ? 1000.f : 800.f);
        }
        ok &= require(moved > 10 && bounded,
                      "wild monsters wander or chase visible NPCs while staying within their spawn leash");
        auto services = world.level_.Context(
            [&](float x, float y, float radius)
            {
                return world.Walkable(x, y, radius);
            });
        auto* source = world.level_.society.Village(world.level_.Graph(), 0);
        auto* target = world.level_.society.Village(world.level_.Graph(), 1);
        auto* courier = world.level_.Graph().Get<NpcActor>(source->homes[11]);
        courier->letter.known = true;
        courier->letter.source = 0;
        courier->letter.text = "실제 지형 경유 편지";
        world.level_.society.BeginTravel(*courier, *target, false, services);
        bool routeSafe = true;
        for (int frame = 0; frame < 2200 && world.level_.society.lettersDelivered == 0; ++frame)
        {
            world.level_.society.UpdateNpc(*courier, .1f, services);
            auto p = courier->Position();
            routeSafe &= world.Walkable(p.x, p.y, 11);
        }
        ok &= require(routeSafe && world.level_.society.lettersDelivered == 1,
                      "courier physically crosses gates and unloaded wilderness to deliver mail");
        bool spacing = true;
        for (int x = 1160; x <= 5050; x += 5)
        {
            spacing &= world.Walkable(float(x), 0, 12);
        }
        float gateSeconds = (5050.f - 1160) / world.level_.Player().MoveSpeed();
        ok &=
            require(spacing && gateSeconds >= 19 && gateSeconds <= 22,
                    "neighboring town gates have a clear approximately twenty-second player route");
    }
    Location negative;
    negative.x = -1;
    negative.y = -641;
    negative.Normalize();
    ok &= require(negative.cx == -1 && negative.cy == -2 && negative.x == 639 && negative.y == 639,
                  "negative chunk normalization");
    auto a = Generate({-41, 9000000000000LL}), b = Generate({-41, 9000000000000LL});
    ok &= require(a.seed == b.seed && a.heights == b.heights, "deterministic distant generation");
    auto different = Generate({-41, 9000000000000LL}, 2027);
    ok &= require(a.seed != different.seed && a.heights != different.heights,
                  "different seeds change building footprints");
    bool seams = true, roadClear = true, differentCounts = false;
    size_t firstCount = Generate({2, 3}, 1).plots.size();
    for (uint32_t sampleSeed = 1; sampleSeed <= 128; ++sampleSeed)
    {
        auto sample = Generate({2, 3}, sampleSeed);
        auto east = Generate({3, 3}, sampleSeed);
        auto south = Generate({2, 4}, sampleSeed);
        seams &= sample.roads[1].y == east.roads[1].y
                 && sample.roads[1].depth == east.roads[1].depth
                 && sample.roads[0].x == south.roads[0].x
                 && sample.roads[0].width == south.roads[0].width;
        differentCounts |= sample.plots.size() != firstCount;
        for (const auto& plot : sample.plots)
        {
            for (const auto& road : sample.roads)
            {
                roadClear &= !(plot.x < road.x + road.width && plot.x + plot.width > road.x
                               && plot.y < road.y + road.depth && plot.y + plot.depth > road.y);
            }
        }
    }
    ok &= require(seams, "neighboring chunks share arterial positions and widths");
    ok &= require(roadClear && differentCounts, "variable parcel counts preserve road clearance");
    PrototypeWorld world(2026, false);
    auto expectedBuildings = [&]()
    {
        size_t count = 0;
        for (const auto& entry : world.chunks_)
        {
            count += entry.second.plots.size();
        }
        return count;
    };
    uint32_t first = world.chunks_.at({0, 0}).seed;
    ActorId oldChunk = world.chunkActors_.at({0, 0});
    ActorId oldBuilding = world.level_.Graph().Get<ChunkActor>(oldChunk)->buildings[0];
    world.player_.cx = 8000000000000LL;
    world.Stream();
    ok &= require(world.chunks_.size() == 25 && world.chunks_.count({0, 0}) == 0,
                  "bounded resident chunks after travel");
    ok &= require(!world.level_.Graph().Get(oldChunk) && !world.level_.Graph().Get(oldBuilding)
                      && world.level_.Graph().Query<ChunkActor>().size() == 25
                      && world.level_.Graph().Query<BuildingActor>().size() == expectedBuildings()
                      && world.level_.Graph().Query<LampActor>().size()
                             == size_t(std::count_if(world.chunks_.begin(),
                                                     world.chunks_.end(),
                                                     [](const auto& entry)
                                                     {
                                                         return entry.second.village;
                                                     })),
                  "streaming removes old actor subtrees and keeps a bounded scene");
    world.player_ = Location{};
    world.Stream();
    ok &= require(world.chunks_.at({0, 0}).seed == first, "return regenerates same chunk");
    auto plot = world.chunks_.at({0, 0}).plots[0];
    Location wall;
    wall.x = plot.x + 20;
    wall.y = plot.y + 20;
    ok &= require(world.Blocked(wall) && !world.Blocked(world.player_),
                  "building collision and clear spawn");
    auto* chunk = world.level_.Graph().Get<ChunkActor>(world.chunkActors_.at({0, 0}));
    auto* building = world.level_.Graph().Get<BuildingActor>(chunk->buildings[0]);
    building->enabled = false;
    ok &= require(!world.Blocked(wall), "building actor activation controls collision");
    building->enabled = true;
    double before = world.player_.x;
    world.Key('d', true);
    world.Update(.04f);
    world.Key('d', false);
    ok &= require(world.player_.x != before, "input movement");
    const auto beforeDiagonal = world.player_;
    world.Key('w', true);
    world.Key('d', true);
    world.Update(.04f);
    const auto afterDiagonal = world.player_;
    world.Key('w', false);
    world.Key('d', false);
    for (int i = 0; i < 60; ++i)
    {
        world.Update(.05f);
    }
    ok &= require(beforeDiagonal.x != afterDiagonal.x && beforeDiagonal.y != afterDiagonal.y
                      && world.player_.cx == afterDiagonal.cx && world.player_.cy == afterDiagonal.cy
                      && world.player_.x == afterDiagonal.x && world.player_.y == afterDiagonal.y,
                  "releasing W and D stops world movement on the next update");
    world.Key('q', true);
    world.Key('q', true);
    ok &= require(world.level_.Player().weapon, "transform is edge triggered");
    world.Key('q', false);
    world.level_.Player().level = 5;
    world.level_.Player().health = 12;
    world.Key('r', true);
    ok &= require(world.level_.Player().level == 1 && world.level_.Player().health == 100
                      && !world.level_.Player().weapon,
                  "restart resets progression and player");

    world.level_.Player().enabled = false;
    before = world.player_.x;
    world.Key('d', true);
    world.Update(.04f);
    world.Key('d', false);
    ok &= require(world.player_.x == before, "disabled player actor stops movement");
    world.level_.Player().enabled = true;
    // Cross a streamed boundary while PlayerActor::Update is traversing the graph.
    world.player_.x = 639;
    world.player_.y = 90;
    world.Stream();
    world.Key('d', true);
    world.Update(.04f);
    world.Key('d', false);
    ok &= require(world.player_.cx == 1 && world.level_.Graph().Query<ChunkActor>().size() == 25
                      && world.level_.Graph().Query<BuildingActor>().size() == expectedBuildings(),
                  "player movement streams actor subtrees safely during scene traversal");
    ok &= require(world.level_.Graph().Query<HudActor>().size() == 1
                      && world.level_.Graph().Query<RainActor>().size() == 1
                      && world.level_.Graph().Query<WeaponActor>().size() == 1,
                  "HUD weather and attached weapon are scene actors");

    bool connected = true;
    for (uint32_t seed = 1; seed <= 128 && connected; ++seed)
    {
        PrototypeWorld sample(seed);
        for (int cy = -1; cy <= 1 && connected; ++cy)
        {
            for (int cx = -1; cx <= 1 && connected; ++cx)
            {
                bool free[1024] = {}, seen[1024] = {};
                int total = 0;
                for (int y = 0; y < 32; ++y)
                {
                    for (int x = 0; x < 32; ++x)
                    {
                        Location p;
                        p.cx = cx;
                        p.cy = cy;
                        p.x = x * 20 + 10;
                        p.y = y * 20 + 10;
                        free[y * 32 + x] = !sample.Blocked(p, 20);
                        total += free[y * 32 + x] ? 1 : 0;
                    }
                }
                std::queue<int> queue;
                for (int first = 0; first < 1024; ++first)
                {
                    if (free[first])
                    {
                        queue.push(first);
                        seen[first] = true;
                        break;
                    }
                }
                int count = 0;
                while (!queue.empty())
                {
                    int current = queue.front();
                    queue.pop();
                    ++count;
                    const int dx[] = {-1, 1, 0, 0}, dy[] = {0, 0, -1, 1};
                    for (int i = 0; i < 4; ++i)
                    {
                        int nx = current % 32 + dx[i], ny = current / 32 + dy[i];
                        if (nx < 0 || ny < 0 || nx >= 32 || ny >= 32)
                        {
                            continue;
                        }
                        int next = ny * 32 + nx;
                        if (free[next] && !seen[next])
                        {
                            seen[next] = true;
                            queue.push(next);
                        }
                    }
                }
                connected = count == total;
                auto layout = Generate({cx, cy}, seed);
                int gateX = int(layout.roadX / 20), gateY = int(layout.roadY / 20);
                connected = connected && free[gateX] && free[31 * 32 + gateX] && free[gateY * 32]
                            && free[gateY * 32 + 31];
                if (!connected)
                {
                    std::cout << "Navigation sample seed=" << seed << " chunk=" << cx << ',' << cy
                              << " reachable=" << count << " free=" << total
                              << " gates=" << free[gateX] << free[31 * 32 + gateX]
                              << free[gateY * 32] << free[gateY * 32 + 31] << '\n';
                }
            }
        }
    }
    ok &= require(connected, "128 seeds / 1152 chunks: all walkable cells and exits connected");
    PrototypeWorld settlement(2026);
    settlement.level_.state = RunState::Lost;
    bool pathsClear = true;
    for (int frame = 0; frame < 3600; ++frame)
    {
        settlement.Update(.05f);
        if (frame % 20 == 0)
        {
            for (auto* npc : settlement.level_.Graph().Query<NpcActor>())
            {
                auto p = npc->Position();
                pathsClear &= settlement.Walkable(p.x, p.y, 10);
            }
        }
    }
    const auto& life = settlement.level_.society;
    std::cout << "Living world 180s: hunts=" << life.hunts << " trades=" << life.trades
              << " raids=" << life.raids << '\n';
    ok &= require(pathsClear, "NPC paths never enter generated building collision");
    ok &= require(life.hunts > 0 && life.trades > 0 && life.raids > 0,
                  "real procedural town supports autonomous hunting trade and raids");
    NpcActor* offscreenRecorder = nullptr;
    for (auto* npc : settlement.level_.Graph().Query<NpcActor>())
    {
        if (npc->Parent() == settlement.level_.society.town && npc->job == NpcJob::Recorder)
        {
            offscreenRecorder = npc;
            break;
        }
    }
    float clockBefore = offscreenRecorder ? offscreenRecorder->animationClock : 0;
    for (int step = 0; step < 100; ++step)
    {
        settlement.Move(24, 0);
    }
    for (int frame = 0; frame < 320; ++frame)
    {
        settlement.Update(.05f);
    }
    // A monster alarm now legitimately interrupts meditation. Check the actual
    // resident update clock rather than assuming every interval grants insight.
    ok &= require(offscreenRecorder && offscreenRecorder->animationClock >= clockBefore + 15.9f
                      && Length(settlement.level_.society.Center(settlement.level_.Graph())) > 2300
                      && settlement.chunks_.count({0, 0}) == 0,
                  "offscreen town continues simulation after streaming out of view");
    PrototypeWorld journey(2026);
    auto travel = [&](FarmPoint destination)
    {
        for (int step = 0; step < 1400; ++step)
        {
            auto center = journey.level_.society.Center(journey.level_.Graph());
            FarmPoint delta{center.x + destination.x, center.y + destination.y};
            if (Length(delta) < 1)
            {
                break;
            }
            auto direction = Unit(delta);
            float movement = std::min(5.f, Length(delta));
            journey.Move(direction.x * movement, direction.y * movement);
        }
    };
    auto interact = [&]()
    {
        journey.Key('e', true);
        journey.Key('e', false);
        if (journey.DialogueOpen()) journey.CloseMenu();
    };
    travel({150, 0});
    interact();
    travel({0, 0});
    travel({0, 250});
    interact();
    travel({0, 70});
    interact();
    travel({0, 450});
    interact();
    ok &= require(journey.level_.society.story.mukContracted,
                  "walkable world route and E key complete the MAP01 evidence contract sequence");
    auto& expedition = journey.level_.society;
    expedition.story.hunted = 3;
    expedition.goods = 3;
    travel({0, 70});
    interact();
    travel({0, 0});
    journey.Key('t', true);
    journey.Key('t', false);
    journey.Key('t', true);
    journey.Key('t', false);
    for (float x : {1190.f, 1830.f, 2470.f})
    {
        travel({x, 0});
        interact();
    }
    ok &= require(expedition.QuestStep() == 11 && journey.chunks_.count({0, 0}) == 0,
                  "expedition road route and interactions work beyond the unloaded starting town");
    auto saveTest = std::filesystem::temp_directory_path()
                    / ("2026GSE01-test-"
                       + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())
                       + ".json");
    try
    {
        auto& hero = journey.level_.Player();
        hero.level = 4;
        hero.experience = 23;
        hero.yokaiGrowth[2] = {6, 30, 0};
        hero.yokaiGrowth[3] = {4, 11, 0};
        hero.yokaiGrowth[4] = {7, 22, 0};
        journey.level_.society.story.tutorialComplete = true;
        journey.SaveGame(saveTest);
        auto restored = LoadGame(saveTest, true);
        const auto& restoredHero = restored->level_.Player();
        ok &= require(restored->level_.society.story.tutorialComplete,
                      "save retains completed command tutorial without resetting quest or growth");
        ok &= require(restoredHero.yokaiGrowth[3].level == 4
                          && restoredHero.yokaiGrowth[3].experience == 11
                          && restoredHero.yokaiGrowth[4].level == 7
                          && restoredHero.yokaiGrowth[4].experience == 22,
                      "save restores independent Soryeong and Mes growth");
        ok &= require(restoredHero.level == 1 && restoredHero.experience == 0
                          && restoredHero.yokaiGrowth[2].level == 6
                          && restoredHero.yokaiGrowth[2].experience == 30
                          && restored->player_.cx == 0 && restored->player_.x == Location{}.x
                          && restored->level_.society.QuestStep() == 11
                          && restored->level_.society.gold == expedition.gold
                          && restored->level_.society.goods == expedition.goods
                          && restored->level_.Graph().Get<NpcActor>(restored->level_.society.guardian),
                      "relaunch restores quest supplies, companion growth and the station guardian");
        // Legacy campaign saves restore their quest and companion fields.
        {
            std::ofstream legacy(saveTest, std::ios::trunc);
            legacy << R"({"version":1,"player":{"growth":[{"level":3,"experience":9},{"level":4,"experience":12},{"level":6,"experience":30}],"level":9},"campaign":{"story":{"homeInvestigated":true}}})";
        }
        restored = LoadGame(saveTest, true, 2027);
        ok &= require(restored->Seed() == 2027 && restored->level_.Player().level == 1
                          && restored->level_.Player().yokaiGrowth[0].level == 3
                          && restored->level_.Player().yokaiGrowth[1].experience == 12
                          && restored->level_.society.QuestStep() == 2,
                      "legacy campaign saves migrate quest progress and companion growth");
        {
            std::ofstream growthOnly(saveTest, std::ios::trunc);
            growthOnly << R"({"version":2,"growth":[{"level":3,"experience":9},{"level":4,"experience":12},{"level":6,"experience":30}]})";
        }
        restored = LoadGame(saveTest, true);
        ok &= require(restored->level_.Player().yokaiGrowth[3].level == 1
                          && restored->level_.Player().yokaiGrowth[4].experience == 0,
                      "three-yokai legacy saves initialize the two added companions safely");
        ok &= require(restored->level_.society.QuestStep() == 1
                          && restored->level_.Player().yokaiGrowth[2].level == 6,
                      "growth-only saves remain compatible with quest saving");

    }
    catch (const std::exception& error)
    {
        std::cerr << "[SAVE TEST] " << error.what() << '\n';
        ok &= require(false, "save round trip");
    }
    std::error_code ignored;
    std::filesystem::remove(saveTest, ignored);
    auto services = journey.level_.Context(
        [&](float x, float y, float radius)
        {
            return journey.Walkable(x, y, radius);
        });
    if (auto* guard = journey.level_.Graph().Get<NpcActor>(expedition.guardian))
    {
        journey.level_.Player().weapon = true;
        journey.level_.Player().SelectYokai(YokaiForm::Sword);
        journey.level_.Player().weapon = true;
        for (int strike = 0; strike < 20 && guard->health > 0; ++strike)
        {
            journey.level_.Weapon().shotTimer_ = 0;
            expedition.Tick(1, services);
            expedition.PlayerStrike(false, services, guard->Id(), true);
        }
    }
    interact();
    travel({0, 0});
    travel({0, 450});
    interact();
    travel({0, 70});
    interact();
    ok &= require(expedition.story.caseClosed && journey.level_.Player().weaponRank == 1,
                  "real world combat return route and E interactions finish the extended quest");
    auto solveTrial = [&](NpcActor& boss, GameplayContext& context)
    {
        auto& room = journey.level_.society;
        const int region = boss.bossRegion;
        for (unsigned i = 0; i < room.arenaTrial.DeviceCount(); ++i)
        {
            const auto device = ArenaDevice(region, i);
            auto destination = device;
            if (region == 0)
            {
                boss.local = boss.home;
                const auto aim = Unit(Minus(device, boss.home));
                destination = {device.x + aim.x * 60, device.y + aim.y * 60};
            }
            auto delta = Minus(destination, journey.arenaPosition_);
            journey.Move(delta.x, delta.y);
            if (region == 2)
            {
                room.arenaAttack = {};
                boss.cooldown = 0;
                room.UpdateNpc(boss, .01f, context);
                if (room.arenaAttack.pattern != ArenaPattern::Core)
                {
                    return false;
                }
                room.UpdateNpc(boss, 4.f, context);
            }
            else if (region == 1)
            {
                room.arenaAttack = {};
                boss.cooldown = 0;
                room.UpdateNpc(boss, .01f, context);
                room.UpdateNpc(boss, 2.f, context);
                if (room.arenaTrial.neutralizedPool != int(i))
                {
                    return false;
                }
                boss.cooldown = 0;
                room.UpdateNpc(boss, .01f, context);
                if (room.arenaAttack.pattern != ArenaPattern::Pounce)
                {
                    return false;
                }
                // Evade after the leap target is captured.
                journey.Move(0, 85);
                room.UpdateNpc(boss, 2.f, context);
            }
            else
            {
                boss.cooldown = 0;
                room.UpdateNpc(boss, .01f, context);
                if (room.arenaAttack.pattern == ArenaPattern::BloodSeal)
                {
                    room.UpdateNpc(boss, 3.f, context);
                    boss.cooldown = 0;
                    room.UpdateNpc(boss, .01f, context);
                }
                if (room.arenaAttack.pattern != ArenaPattern::Charge)
                {
                    return false;
                }
                room.UpdateNpc(boss, 2.f, context);
            }
            if (room.arenaTrial.UsedCount() != i + 1)
            {
                return false;
            }
        }
        return !room.arenaTrial.active && room.arenaAttack.pattern == ArenaPattern::None;
    };
    bool arenasOpened = true, relicsAdvanced = true, patternsWork = true;
    bool roomRecovery = false, roomSave = false;
    for (int region = 0; region < int(BossArenas.size()); ++region)
    {
        const auto& arena = BossArenas[region];
        journey.Relocate({arena.cx, arena.cy, ArenaCenter, ArenaGate + 12});
        TownSiteActor* gate = nullptr;
        for (auto* candidate : journey.level_.Graph().Query<TownSiteActor>())
        {
            if (candidate->bossRegion == region) gate = candidate;
        }
        arenasOpened &= gate != nullptr;
        if (region == 0)
        {
            expedition.story.caseClosed = false;
            interact();
            arenasOpened &= !journey.overworld_;
            expedition.story.caseClosed = true;
        }
        interact();
        auto& room = journey.level_.society;
        auto* boss = journey.level_.Graph().Get<NpcActor>(expedition.arenaBoss);
        arenasOpened &= journey.overworld_.has_value() && boss && boss->bossRegion == region
                        && journey.arenaPosition_.y == ArenaEntry
                        && journey.player_.y == ArenaGate + 12
                        && journey.level_.Graph().Query<TownActor>().empty()
                        && journey.Walkable(0, ArenaCenter + ArenaHalf - 16 - ArenaEntry, 12)
                        && !journey.Walkable(0, ArenaCenter + ArenaHalf - 8 - ArenaEntry, 12)
                        && Navigation::Sight({}, boss->Position(), services.walkable, 12);
        if (region == 0 && boss)
        {
            journey.level_.Player().health = 0;
            journey.level_.state = RunState::Lost;
            journey.Respawn();
            roomRecovery = !journey.overworld_ && journey.player_.y == ArenaGate + 12
                           && journey.level_.Player().health == journey.level_.MaximumHealth();
            interact();
            boss = journey.level_.Graph().Get<NpcActor>(room.arenaBoss);
            roomRecovery &= boss && boss->health == boss->maximumHealth;
        }
        if (boss)
        {
            journey.Move(0, ArenaCenter + 32 - ArenaEntry);
            auto roomContext = journey.level_.Context(services.walkable);
            journey.level_.Player().invulnerable = 120.f;
            constexpr ArenaPattern normal[][3] = {
                {ArenaPattern::Circle, ArenaPattern::Charge, ArenaPattern::Ring},
                {ArenaPattern::Pounce, ArenaPattern::Fan, ArenaPattern::Poison},
                {ArenaPattern::Circle, ArenaPattern::Cross, ArenaPattern::Ring}};
            for (auto pattern : normal[region])
            {
                boss->cooldown = 0;
                room.UpdateNpc(*boss, .01f, roomContext);
                patternsWork &= room.arenaAttack.pattern == pattern;
                room.UpdateNpc(*boss, 2.f, roomContext);
            }
            for (int phase = 1; phase <= 2; ++phase)
            {
                room.Damage(*boss, 1000, nullptr, roomContext);
                const float floor = boss->maximumHealth * (phase == 1 ? .50f : .15f);
                patternsWork &= room.arenaTrial.active && room.arenaTrial.phase == phase
                                && std::abs(boss->health - floor) < .01f;
                room.Damage(*boss, 1000, nullptr, roomContext);
                patternsWork &= std::abs(boss->health - floor) < .01f;
                if (region == 2)
                {
                    boss->cooldown = 0;
                    room.UpdateNpc(*boss, .01f, roomContext);
                    journey.Move(0, 150);
                    room.UpdateNpc(*boss, 4.f, roomContext);
                    patternsWork &= room.arenaTrial.used == 0 && room.arenaTrial.active;
                    room.arenaAttack = {};
                }
                patternsWork &= solveTrial(*boss, roomContext);
            }
            room.Damage(*boss, 1000, nullptr, roomContext);
            relicsAdvanced &= (room.bossRelics & (1u << region)) != 0;
            if (region == 0)
            {
                try
                {
                    journey.SaveGame(saveTest);
                    auto loaded = LoadGame(saveTest, true);
                    roomSave = !loaded->overworld_ && loaded->player_.cx == 0
                               && loaded->level_.society.bossRelics == 1
                               && loaded->level_.society.QuestStep() == 15
                               && loaded->level_.Player().weaponRank == 1
                               && loaded->level_.Player().yokaiGrowth[2].level
                                      == journey.level_.Player().yokaiGrowth[2].level;
                }
                catch (const std::exception& error)
                {
                    std::cerr << "[BOSS SAVE TEST] " << error.what() << '\n';
                }
                std::filesystem::remove(saveTest, ignored);
            }
            interact();
            arenasOpened &= !journey.overworld_ && journey.player_.cx == arena.cx
                            && journey.player_.cy == arena.cy && journey.player_.y == ArenaGate + 12;
        }
    }
    ok &= require(arenasOpened, "boss rooms isolate the scene and E returns to the same entrance");
    ok &= require(patternsWork, "boss trials block overkill at 50 and 15 percent until map devices are solved");
    ok &= require(roomRecovery && roomSave, "boss retry and relaunch preserve quest relics and awakening rewards");
    auto* finalStation = journey.level_.Graph().Get<TownSiteActor>(
        expedition.QuestTarget(journey.level_.Graph()));
    ok &= require(relicsAdvanced && expedition.QuestStep() == 15 && finalStation
                      && finalStation->site == TownSite::StoryWitness
                      && finalStation->villageIndex == 1,
                  "defeating room bosses preserves the required village testimony sequence");
    const int goldBeforeReplay = expedition.gold;
    const int goodsBeforeReplay = expedition.goods;
    interact();
    auto& replay = journey.level_.society;
    auto* replayBoss = journey.level_.Graph().Get<NpcActor>(replay.arenaBoss);
    bool replayWorks = journey.overworld_ && replayBoss
                       && replayBoss->health == replayBoss->maximumHealth
                       && !replay.arenaCleared && replay.arenaTrial.phase == 0;
    if (replayWorks)
    {
        journey.Move(0, ArenaCenter + 32 - ArenaEntry);
        interact();
        replayWorks &= journey.overworld_.has_value();
        if (journey.overworld_)
        {
            auto replayContext = journey.level_.Context(services.walkable);
            for (int phase = 1; phase <= 2; ++phase)
            {
                replay.Damage(*replayBoss, 1000, nullptr, replayContext);
                replayWorks &= replay.arenaTrial.active && replay.arenaTrial.phase == phase;
                replayWorks &= solveTrial(*replayBoss, replayContext);
            }
            replay.Damage(*replayBoss, 1000, nullptr, replayContext);
            replayWorks &= replay.arenaCleared;
            replay.UpdateNpc(*replayBoss, 3.f, replayContext);
            interact();
            replayWorks &= !journey.overworld_ && expedition.bossRelics == 7
                           && expedition.QuestStep() == 15
                           && expedition.gold == goldBeforeReplay + 85
                           && expedition.goods == goodsBeforeReplay + 6;
        }
    }
    ok &= require(replayWorks, "cleared boss rooms replay both phases and grant only regular loot");
    {
        auto route = std::make_unique<PrototypeWorld>(2026);
        route->level_.society.story = expedition.story;
        route->level_.society.bossRelics = 0;
        route->TravelToVillage(6);
        route->Move(0, 110);
        route->Key('e', true);
        route->Key('e', false);
        if (route->DialogueOpen()) route->CloseMenu();
        bool ordered = route->level_.society.story.villageStep == 0;
        bool accessible = true, continued = false;
        for (int index = 0; index < VillageStoryCount; ++index)
        {
            const auto& quest = VillageStoryQuests()[index];
            auto& sim = route->level_.society;
            ordered &= sim.VillageQuestIndex() == index;
            if (quest.kind == VillageObjectiveKind::Boss)
            {
                auto* gate = route->level_.Graph().Get<TownSiteActor>(sim.QuestTarget(route->level_.Graph()));
                ordered &= gate && gate->bossRegion == quest.bossRegion;
                sim.bossRelics |= 1u << quest.bossRegion;
                continue;
            }
            const auto& village = VillageLayouts()[quest.village];
            Location destination{village.x, village.y, 90,
                                 90.0 + (quest.kind == VillageObjectiveKind::Witness ? 140 : -90)};
            destination.Normalize();
            route->Relocate(destination);
            auto* target = route->level_.Graph().Get<TownSiteActor>(sim.QuestTarget(route->level_.Graph()));
            accessible &= target && target->villageIndex == quest.village
                          && Length(target->Position()) < 1 && route->Walkable(0, 0, 12);
            route->Key('e', true);
            route->Key('e', false);
        if (route->DialogueOpen()) route->CloseMenu();
            ordered &= sim.story.villageStep == index + 1;
            if (index == 7)
            {
                try
                {
                    route->SaveGame(saveTest);
                    route = LoadGame(saveTest, true);
                    continued = route->level_.society.story.villageStep == 8
                                && route->level_.society.story.soryeongContracted
                                && route->level_.society.story.mesContracted
                                && route->level_.society.StoryTargetVillage() == 4;
                }
                catch (...) { continued = false; }
            }
        }
        auto& result = route->level_.society;
        ok &= require(ordered && accessible,
                      "E interactions across six destination villages require ordered evidence and reachable markers");
        ok &= require(continued && result.story.harinRescued && result.story.learnedMukOrigin
                          && result.QuestStep() == 30 && result.QuestTarget(route->level_.Graph()) == NoActor,
                      "village campaign resumes saved testimony and completes in Dawn village");
        std::filesystem::remove(saveTest, ignored);
    }
    PrototypeWorld skillInput(2026);
    skillInput.level_.Player().weapon = true;
    skillInput.level_.Player().yokaiGrowth[0].level = 3;
    skillInput.Key('k', true);
    skillInput.Key('k', false);
    ok &= require(skillInput.level_.Weapon().skillTime < 0, "K no longer casts a skill");
    skillInput.MouseSkill();
    ok &= require(skillInput.level_.Weapon().skillTime == 0
                      && skillInput.level_.Player().Companion().skillCooldown > 0,
                  "right mouse skill entry starts casting and cooldown");

    PrototypeWorld mouse(2026);
    mouse.Key('m', true);
    mouse.Key('m', true);
    ok &= require(mouse.mapExpanded_, "M expands map once while held");
    mouse.Key('m', false);
    mouse.Key('m', true);
    mouse.Key('m', false);
    ok &= require(!mouse.mapExpanded_, "second M press restores minimap");
    mouse.Key('3', true);
    mouse.Key('3', false);
    mouse.Key('q', true);
    mouse.Key('q', false);
    ok &= require(mouse.level_.Player().weapon && mouse.level_.Player().yokai == YokaiForm::Claw,
                  "number three then Q equips claw");
    mouse.Key('2', true);
    mouse.Key('2', false);
    ok &= require(!mouse.level_.Player().weapon && mouse.level_.Player().yokai == YokaiForm::Ranged,
                  "number two unequips claw and selects ranged companion");
    mouse.Key('1', true);
    mouse.Key('1', false);
    ok &= require(!mouse.level_.Player().weapon && mouse.level_.Player().yokai == YokaiForm::Sword,
                  "number one selects sword companion");
    for (unsigned char key : {'4', '5'})
    {
        mouse.Key(key, true);
        mouse.Key(key, false);
        bool companion = !mouse.level_.Player().weapon
                         && int(mouse.level_.Player().yokai) == key - '1';
        mouse.Key('q', true);
        mouse.Key('q', false);
        ok &= require(companion && mouse.level_.Player().weapon,
                      "keys four and five select new companions and Q equips their weapons");
    }
    mouse.Key('1', true);
    mouse.Key('1', false);
    auto residents = mouse.level_.Graph().Query<NpcActor>();
    for (auto* npc : residents)
    {
        npc->local = {1000, 1000};
    }
    auto* human = residents.front();
    auto* monster = residents[11];
    human->local = {55, 0};
    monster->local = {0, 55};
    auto click = [&](NpcActor& target, int width, int height)
    {
        mouse.MouseAttack(0, 0, width, height);
        auto point = mouse.Project(target.Position().x, target.Position().y);
        mouse.MouseAttack(int(point.x), int(point.y - 27 * mouse.zoom_), width, height);
    };
    float humanHealth = human->health, monsterHealth = monster->health;
    click(*human, 1280, 800);
    ok &= require(human->health == humanHealth, "mouse human attack respects PK opt-in");
    click(*monster, 1280, 800);
    ok &= require(monster->health == monsterHealth - 14 && human->health == humanHealth,
                  "mouse attacks selected monster before contract without hitting closer humans");
    click(*monster, 1280, 800);
    ok &= require(monster->health == monsterHealth - 14,
                  "rapid clicks cannot bypass attack cooldown");
    auto mouseContext = mouse.level_.Context(
        [](float, float, float)
        {
            return true;
        });
    mouse.level_.society.Tick(.6f, mouseContext);
    mouse.level_.Weapon().Update(.6f, mouseContext);
    mouse.level_.society.TogglePK();
    click(*human, 961, 601);
    ok &= require(human->health == humanHealth - 24 && mouse.level_.society.notoriety > 0,
                  "mouse picking scales with odd window sizes and preserves PK consequences");
    mouse.level_.society.Tick(.6f, mouseContext);
    mouse.level_.Weapon().Update(.6f, mouseContext);
    mouse.MouseAttack(500, 150, 961, 601);
    ok &= require(human->health == humanHealth - 24 && monster->health == monsterHealth - 14,
                  "empty-space click never falls back to nearest target");
    auto blockedContext = mouse.level_.Context(
        [](float, float, float)
        {
            return false;
        });
    mouse.level_.society.PlayerStrike(false, blockedContext, monster->Id(), true);
    ok &= require(monster->health == monsterHealth - 14,
                  "selected mouse target cannot be hit through walls");
    mouse.cameraLag_ = {-300, -170};
    click(*monster, 1280, 800);
    ok &=
        require(monster->health == monsterHealth - 14, "HUD consumes clicks over a nearby target");
    mouse.cameraLag_ = {};
    monster->local = {0, 110};
    click(*monster, 1280, 800);
    ok &= require(monster->health == monsterHealth - 14, "mouse attack respects melee range");
    mouse.level_.state = RunState::Lost;
    click(*human, 1280, 800);
    ok &= require(human->health == humanHealth - 24, "dead player cannot mouse attack");
    return ok;
}

void PrototypeWorld::PreviewRoadJunction()
{
    for (int step = 0; step < 128; ++step)
    {
        Move(10, 0);
    }
    cameraLag_ = {0, 0};
}

void PrototypeWorld::PreviewRuins()
{
    PreviewRoadJunction();
    for (int step = 0; step < 64; ++step)
    {
        Move(0, 10);
    }
    cameraLag_ = {0, 0};
}

void PrototypeWorld::PreviewArena(int region, bool released)
{
    auto& sim = level_.society;
    auto& story = sim.story;
    story.homeInvestigated = story.hasHarinStudentCard = story.metRecorder = story.mukContracted =
        story.reported = story.relayAligned = story.signalDecoded = story.gateOpened =
            story.guardianDefeated = story.echoRecovered = story.weaponAwakened = story.caseClosed =
                true;
    story.hunted = 3;
    story.suppliesDelivered = 2;
    sim.bossRelics = (1u << region) - 1;
    const auto& arena = BossArenas[region];
    Relocate({arena.cx, arena.cy, ArenaCenter, ArenaGate + 12});
    Key('e', true);
    Key('e', false);
    auto& room = level_.society;
    if (auto* boss = level_.Graph().Get<NpcActor>(room.arenaBoss))
    {
        Move(0, ArenaCenter + 56 - ArenaEntry);
        auto context = level_.Context(
            [&](float x, float y, float radius) { return Walkable(x, y, radius); });
        room.Damage(*boss, 1000, nullptr, context);
        for (int i = 0; i < 640; ++i)
        {
            if (!released)
            {
                level_.Player().invulnerable = 2.f;
            }
            Update(1.f / 60);
            if (released ? room.arenaAttack.lingering
                               || room.arenaRelease.pattern != ArenaPattern::None
                         : room.arenaAttack.pattern != ArenaPattern::None
                               && room.arenaAttack.remaining < room.arenaAttack.windup * .55f)
            {
                if (released)
                {
                    for (int frame = 0; frame < 5; ++frame)
                    {
                        Update(1.f / 60);
                    }
                }
                break;
            }
        }
    }
    cameraLag_ = {};
}

void PrototypeWorld::PreviewVillage(int village, bool menu)
{
    TravelToVillage(village);
    // Frame the central square while retaining the portal in view.
    Move(0, 120);
    if (menu)
    {
        Move(0, -120);
        OpenVillagePortal();
    }
    cameraLag_ = {};
}

void PrototypeWorld::PreviewStoryVillage(int village)
{
    auto& story = level_.society.story;
    story.caseClosed = true;
    for (int i = 0; i < VillageStoryCount; ++i)
    {
        if (VillageStoryQuests()[i].village == village)
        {
            story.villageStep = i;
            break;
        }
    }
    PreviewVillage(village);
    level_.society.dialogue = "전령: " + level_.society.Objective() + ". 금색 목표에서 E로 이야기를 확인하세요.";
}

void PrototypeWorld::PreviewInventory(bool shop)
{
    CloseMenu();
    auto& sim = level_.society;
    sim.gold = 80;
    sim.goods = 3;
    if (shop)
    {
        for (auto* site : level_.Graph().Query<TownSiteActor>())
        {
            site->local.x += 10000;
        }
        NpcActor* merchant = nullptr;
        for (auto* npc : level_.Graph().Query<NpcActor>())
        {
            auto position = npc->Position();
            npc->local.x += 10000;
            if (!merchant && npc->job == NpcJob::Merchant && npc->health > 0)
            {
                merchant = npc;
                npc->local.x += 45 - position.x - 10000;
                npc->local.y -= position.y;
                npc->gold = 100;
                npc->goods = 5;
            }
        }
        level_.Player().health = 52;
        Key('e', true);
        Key('e', false);
    }
    else
    {
        Key('i', true);
        Key('i', false);
    }
}

void PrototypeWorld::PreviewDialogue()
{
    OpenDialogue("백연: 하린이 남긴 기억은 하나의 장소에 갇혀 있지 않아요. 황혼 마을의 전령에게 편지를 전하고, 안개 마을의 기록에서 다음 단서를 찾아보세요. 혼자 기억할 수 없다면 우리가 함께 기억하면 됩니다. 이 이야기가 끝난 뒤에도 왼쪽의 퀘스트 목표를 따라갈 수 있어요.");
}

void PrototypeWorld::PreviewNpcPanel(int village, int page)
{
    if (village < 0)
    {
        Relocate({4, 4, 90, 90});
    }
    else
    {
        PreviewVillage(village);
    }
    level_.society.panel = true;
    ChangeNpcPage(page);
}

void PrototypeWorld::PreviewExpedition()
{
    auto& story = level_.society.story;
    story.homeInvestigated = story.hasHarinStudentCard = story.metRecorder = story.mukContracted =
        true;
    story.hunted = 3;
    story.reported = true;
    story.suppliesDelivered = 2;
    for (int i = 0; i < 110; ++i)
    {
        Move(10, 0);
    }
    cameraLag_ = {0, 0};
}

void PrototypeWorld::PreviewAttack(YokaiForm form, float phase)
{
    level_.Player().SelectYokai(form);
    level_.Player().weapon = true;
    level_.Player().transformPhase = 0;
    auto& weapon = level_.Weapon();
    weapon.skillTime = -1;
    for (auto* effect : level_.Graph().Query<WeaponVfxActor>())
    {
        effect->Destroy();
    }
    weapon.StartSwing({80, 30});
    weapon.swingSide = 1;
    weapon.swingTime = weapon.swingDuration * (1 - std::max(0.f, std::min(.99f, phase)));
    weapon.animationTime = weapon.animationDuration * std::clamp(phase, 0.f, .99f);
    for (auto* effect : level_.Graph().Query<WeaponVfxActor>())
    {
        effect->elapsed += weapon.animationTime;
    }
}

void PrototypeWorld::PreviewYokai(YokaiForm form, int level, bool weaponForm, bool skill)
{
    for (auto* effect : level_.Graph().Query<WeaponVfxActor>())
    {
        effect->Destroy();
    }
    level_.Graph().CollectDestroyed();
    auto& player = level_.Player();
    player.SelectYokai(form);
    player.yokaiGrowth[int(form)].level = level;
    player.transformPhase = 0;
    player.weapon = weaponForm;
    auto& weapon = level_.Weapon();
    weapon.skillForm = form;
    weapon.skillTime = weaponForm && skill ? .43f : -1.f;
    weapon.animationTime = -1;
    weapon.aim = {1, 0};
    if (weaponForm && skill)
    {
        weapon.BeginAttackAnimation(form, form == YokaiForm::Ranged ? .20f : .50f);
        weapon.animationTime = weapon.animationDuration * .43f;
        weapon.skillAim = weapon.aim;
        ++weapon.skillSerial;
        auto* effect = WeaponVfxActor::Spawn(level_.Graph(),
                                             int(form),
                                             Art::WeaponEffectKind::Skill,
                                             weapon.Position(),
                                             weapon.aim,
                                             player.Id(),
                                             player.Evolution(),
                                             -1);
        if (effect)
        {
            effect->elapsed += .43f * effect->rate;
        }
    }
}

void PrototypeWorld::PreviewBoss()
{
    // Only invoked by the screenshot harness, never by a gameplay key.
    *this = PrototypeWorld(seed_, false);
    level_.Player().level = 4;
    level_.Player().weaponRank = 3;
    level_.kills = 12;
    level_.pickups = 24;
    level_.Player().health = level_.MaximumHealth();
    level_.state = RunState::BossReady;
    level_.Portal().SetPosition({80, 0});
    level_.Interact(
        [&](float x, float y, float radius)
        {
            return Walkable(x, y, radius);
        });
    level_.Player().weapon = true;
}

void PrototypeWorld::Draw(const PlayerActor& actor)
{
    Player(*activeRenderer_, actor);
}

void PrototypeWorld::Draw(const WeaponActor& actor)
{
    Weapon(*activeRenderer_, actor);
}

void PrototypeWorld::Draw(const WeaponVfxActor& actor)
{
    if (!art_)
    {
        return;
    }
    auto p = actor.Position();
    auto screen = Project(p.x, p.y);
    if (screen.x < -250 || screen.x > activeRenderer_->Width() + 250 || screen.y < -100
        || screen.y > activeRenderer_->Height() + 250)
    {
        return;
    }
    art_->Vfx(*activeRenderer_, actor, screen, zoom_);
}

void PrototypeWorld::Draw(const RangeActor& actor)
{
    auto* player = level_.Graph().Get<PlayerActor>(actor.Parent());
    if (player && player->weapon && player->showRange)
    {
        auto p = actor.Position();
        Ring(*activeRenderer_, p.x, p.y, player->StrikeRange(), Color(90, 220, 199, .4f));
    }
}

void PrototypeWorld::Draw(const EnemyActor& actor)
{
    Enemy(*activeRenderer_, actor);
}

void PrototypeWorld::Draw(const LootActor& actor)
{
    Loot(*activeRenderer_, actor);
}

void PrototypeWorld::Draw(const PortalActor& actor)
{
    auto p = actor.Position();
    Rift(*activeRenderer_, p.x, p.y);
}

void PrototypeWorld::Draw(const TelegraphActor& actor)
{
    auto p = actor.Position();
    Ring(*activeRenderer_, p.x, p.y, 105, Emissive(Color(255, 60, 90), 2), 3);
    Ring(*activeRenderer_, p.x, p.y, 105 * (1 - actor.remaining / 1.1f), Color(255, 130, 120), 2);
}

void PrototypeWorld::Draw(const ProjectileActor& actor)
{
    auto& r = *activeRenderer_;
    auto position = actor.Position();
    Point p = Project(position.x, position.y, 29);
    Point tail =
        Project(position.x - actor.velocity.x * .025f, position.y - actor.velocity.y * .025f, 29);
    auto ink = actor.sourceNpc != NoActor ? Color(255, 204, 116) : Color(136, 255, 225);
    r.Line(tail, p, (actor.sourceNpc != NoActor ? 2.f : 4.f) * zoom_, Emissive(ink, 5));
    r.Glow(p, actor.sourceNpc != NoActor ? 8 * zoom_ : 15 * zoom_, ink);
}

void PrototypeWorld::Draw(const EffectActor& actor)
{
    auto position = actor.Position();
    Point p = Project(position.x, position.y, 65 + (1 - actor.life) * 25);
    activeRenderer_->Text(p.x, p.y, actor.text, Color(255, 225, 173, actor.life), .7f * zoom_);
}

void PrototypeWorld::Draw(const FloorActor& actor)
{
    auto p = actor.Position();
    Floor(*activeRenderer_, p.x, p.y, actor.data);
}

void PrototypeWorld::Draw(const BuildingActor& actor)
{
    auto p = actor.Position();
    Point screen = Project(p.x + actor.width * .5f, p.y + actor.depth * .5f);
    if (screen.x < -250 || screen.x > activeRenderer_->Width() + 250 || screen.y < 0
        || screen.y > activeRenderer_->Height() + 350)
    {
        return;
    }
    if (art_ && actor.style != 0)
    {
        if (actor.style == 2)
        {
            bool vertical = actor.depth > actor.width;
            float length = vertical ? actor.depth : actor.width;
            int count = int(std::ceil(length / 64));
            float span = length / count;
            for (int i = 0; i < count; ++i)
            {
                float w = vertical ? actor.width : span, d = vertical ? span : actor.depth;
                auto base = Project(p.x + (vertical ? w * .5f : (i + .5f) * span),
                                    p.y + (vertical ? (i + .5f) * span : d * .5f));
                art_->Static(*activeRenderer_, "structure", 0, base, w, d, zoom_, 1, vertical);
            }
        }
        else
        {
            float opacity = 1;
            float half = (actor.width + actor.depth) * .425f * zoom_;
            if (std::abs(screen.x - center_.x) < half && screen.y > center_.y
                && screen.y - 250 * zoom_ < center_.y)
            {
                opacity = .35f;
            }
            art_->Static(*activeRenderer_,
                         "building",
                         art_->RuinBuildingIndex(actor.seed),
                         screen,
                         actor.width,
                         actor.depth,
                         zoom_,
                         opacity,
                         ((actor.seed >> 1) & 1) != 0);
        }
        return;
    }
    if (actor.style == 0)
    {
        if (art_)
        {
            float opacity = 1;
            float half = (actor.width + actor.depth) * .425f * zoom_;
            if (std::abs(screen.x - center_.x) < half && screen.y > center_.y
                && screen.y - 250 * zoom_ < center_.y)
            {
                opacity = .35f;
            }
            art_->Static(*activeRenderer_,
                         "building",
                         art_->BuildingIndex(actor.villageIndex, actor.seed),
                         screen,
                         actor.width,
                         actor.depth,
                         zoom_,
                         opacity);
        }
        else
        {
            Building(*activeRenderer_,
                     p.x,
                     p.y,
                     actor.width,
                     actor.depth,
                     actor.height,
                     actor.seed,
                     actor.homeSlot >= 0);
        }
        if (actor.homeSlot >= 0)
        {
            auto* settlement = level_.society.Village(level_.Graph(), actor.villageIndex);
            auto* owner = settlement
                              ? level_.Graph().Get<NpcActor>(settlement->homes[actor.homeSlot])
                              : nullptr;
            auto label = Project(p.x + actor.width * .5f, p.y + actor.depth + 6, 8);
            activeRenderer_->Text(
                label.x - 25 * zoom_,
                label.y,
                owner ? owner->Name() + (owner->Parent() == settlement->Id() ? "의 집" : " 예약")
                      : "빈집 " + std::to_string(actor.homeSlot + 1),
                owner ? Color(195, 213, 185) : Color(133, 143, 137),
                .4f * zoom_);
        }
        return;
    }
    auto& r = *activeRenderer_;
    LocalMesh(r,
              "fort-ruin-v3:" + std::to_string(actor.style) + ":" + std::to_string(actor.seed) + ":"
                  + std::to_string(actor.width) + ":" + std::to_string(actor.depth),
              p.x,
              p.y,
              1,
              [&]()
              {
                  auto at = [&](float x, float y, float z = 0.f)
                  {
                      return Project(x, y, z);
                  };
                  auto box = [&](float x, float y, float w, float d, float h, float bottom = 0.f)
                  {
                      Ink front = actor.style == 2 ? Color(76, 82, 77) : Color(70, 62, 58);
                      Ink side = actor.style == 2 ? Color(49, 60, 57) : Color(45, 42, 40);
                      r.Quad(at(x, y + d, bottom),
                             at(x + w, y + d, bottom),
                             at(x + w, y + d, bottom + h),
                             at(x, y + d, bottom + h),
                             front);
                      r.Quad(at(x + w, y, bottom),
                             at(x + w, y + d, bottom),
                             at(x + w, y + d, bottom + h),
                             at(x + w, y, bottom + h),
                             side);
                      r.Quad(at(x, y, bottom + h),
                             at(x + w, y, bottom + h),
                             at(x + w, y + d, bottom + h),
                             at(x, y + d, bottom + h),
                             Color(95, 100, 87));
                  };
                  if (actor.style == 2)
                  {
                      box(0, 0, actor.width, actor.depth, 30);
                      bool horizontal = actor.width > actor.depth;
                      float length = horizontal ? actor.width : actor.depth;
                      // A continuous masonry face, shallow battlements and heavy terminal piers.
                      for (int row = 0; row < 3; ++row)
                      {
                          float z = 8.f + row * 8;
                          r.Line(at(0, actor.depth + .1f, z),
                                 at(actor.width, actor.depth + .1f, z),
                                 .7f,
                                 Color(45, 55, 51));
                          r.Line(at(actor.width + .1f, 0, z),
                                 at(actor.width + .1f, actor.depth, z),
                                 .7f,
                                 Color(37, 47, 44));
                          for (float t = row % 2 ? 12.f : 24.f; t < length; t += 24)
                          {
                              float x = horizontal ? t : actor.width + .1f;
                              float y = horizontal ? actor.depth + .1f : t;
                              r.Line(at(x, y, z), at(x, y, z + 8), .7f, Color(47, 55, 50));
                          }
                      }
                      for (float t = 0; t < length; t += 38)
                      {
                          box(horizontal ? t : 0,
                              horizontal ? 0 : t,
                              horizontal ? std::min(24.f, length - t) : actor.width,
                              horizontal ? actor.depth : std::min(24.f, length - t),
                              7,
                              30);
                      }
                      for (float t : {0.f, std::max(0.f, length - 17)})
                      {
                          box(horizontal ? t : 0,
                              horizontal ? 0 : t,
                              horizontal ? std::min(17.f, length) : actor.width,
                              horizontal ? actor.depth : std::min(17.f, length),
                              41);
                      }
                  }
                  else
                  {
                      box(0, 0, actor.width, actor.depth, 4);
                      for (int i = 0; i < 5; ++i)
                      {
                          float x = actor.width * i / 5.f;
                          float h = actor.height * (.4f + float(Mix(actor.seed + i) % 60) / 100.f);
                          box(x, 0, actor.width / 5.f - 2, 8, h);
                          box(x, actor.depth - 9, actor.width / 5.f - 3, 9, h * .55f);
                      }
                      box(actor.width - 8, 10, 8, actor.depth * .5f, 18);
                      for (int piece = 0; piece < 9; ++piece)
                      {
                          auto detail = Mix(actor.seed + piece * 891);
                          float x =
                              10 + float(detail % 1000) / 1000.f * std::max(1.f, actor.width - 28);
                          float y = 12
                                    + float((detail >> 16) % 1000) / 1000.f
                                          * std::max(1.f, actor.depth - 32);
                          box(x,
                              y,
                              7 + float(detail % 9),
                              5 + float((detail >> 8) % 8),
                              4 + float((detail >> 24) % 10));
                      }
                  }
              });
}

void PrototypeWorld::Draw(const LampActor& actor)
{
    auto& r = *activeRenderer_;
    auto p = actor.Position();
    Location location = player_;
    location.x += p.x;
    location.y += p.y;
    location.Normalize();
    int village = VillageIndex(location.cx, location.cy);
    const auto& light = VillageLayouts().at(village < 0 ? 0 : village).light;
    auto glow = Color(light[0], light[1], light[2], .65f);
    if (art_)
    {
        auto screen = Project(p.x, p.y);
        if (screen.x < -120 || screen.x > r.Width() + 120 || screen.y < -100
            || screen.y > r.Height() + 150)
        {
            return;
        }
        art_->Static(r, "structure", 5, screen, 24, 18, zoom_);
        r.Glow({screen.x, screen.y - 80 * zoom_}, 38 * zoom_, glow);
        return;
    }
    Point a = Project(p.x, p.y), b = Project(p.x, p.y, 95), c{b.x + 24 * zoom_, b.y};
    r.Ellipse(a, 43 * zoom_, 15 * zoom_, Color(79, 199, 177, .09f));
    r.Line(a, b, 3 * zoom_, Color(69, 90, 100));
    r.Line(b, c, 3 * zoom_, Color(114, 148, 146));
    r.Glow(c, 65 * zoom_, glow);
    r.Line(c, {c.x - 13 * zoom_, c.y}, 3 * zoom_, Emissive(Color(183, 251, 215), 5));
}

void PrototypeWorld::Draw(const NatureActor& actor)
{
    if (!art_)
    {
        return;
    }
    auto p = actor.Position();
    auto s = Project(p.x, p.y);
    auto& r = *activeRenderer_;
    if (s.x < -150 || s.x > r.Width() + 150 || s.y < -120 || s.y > r.Height() + 250)
    {
        return;
    }
    float size = actor.slot == "tree" ? 32.f : 22.f;
    art_->Static(r, actor.slot, actor.index, s, size, size, zoom_);
}

void PrototypeWorld::Draw(const RainActor&)
{
    auto& r = *activeRenderer_;
    int village = VillageIndex(player_.cx, player_.cy);
    bool rain = village <= 0;
    const auto& theme = VillageLayouts().at(village < 0 ? 0 : village);
    if (village >= 0)
    {
        auto tint = Color(theme.light[0], theme.light[1], theme.light[2], .035f);
        r.Rect(0, 0, float(r.Width()), float(r.Height()), tint);
    }
    if (village == 2 || village == 6)
    {
        for (int i = 0; i < 3; ++i)
        {
            float x = std::fmod(time_ * 13 + i * r.Width() * .45f, r.Width() * 1.4f);
            r.Ellipse({x, r.Height() * (.35f + i * .22f)}, r.Width() * .55f, 48 * zoom_,
                      Color(theme.light[0], theme.light[1], theme.light[2], .055f));
        }
    }
    for (int i = 0; i < (rain ? 145 : 36); ++i)
    {
        float x = std::fmod(float(Mix(i) % 10000) + time_ * 42, float(r.Width()));
        float y = std::fmod(float(Mix(i + 150) % 10000) + time_ * (rain ? 380 : 17),
                            float(r.Height()));
        if (rain)
        {
            r.Line({x, y}, {x - 5, y + 16}, 1, Color(117, 155, 171, .16f));
        }
        else
        {
            r.Ellipse({x + std::sin(time_ + i) * 9, y}, 1.5f, 1.5f,
                      Color(theme.light[0], theme.light[1], theme.light[2], .35f));
        }
    }
}

void PrototypeWorld::Draw(const HudActor&)
{
    Hud(*activeRenderer_);
}
