#pragma once
#include "Actor.h"
#include "ActorRenderContext.h"
#include "GameTypes.h"
#include <deque>
#include <vector>
#include <array>

struct GameplayContext;
class SceneGraph;
enum class ShopItem { Heal, SoulStone };

enum class NpcJob
{
    Hunter,
    Raider,
    Merchant,
    Seeker,
    Guard,
    Recorder,
    Wraith
};
enum class NpcAction
{
    Rest,
    Hunt,
    Raid,
    Trade,
    Meditate,
    Patrol,
    Recover,
    Wander,
    Discover,
    Attack,
    Defend,
    Evacuate
};
enum class TownSite
{
    Market,
    Clinic,
    Archive,
    Home,
    School,
    Shrine,
    Relay,
    Signal,
    Station,
    ArenaGate,
    VillagePortal,
    StoryWitness,
    StoryRecord
};

struct StoryProgress
{
    bool homeInvestigated = false, hasHarinStudentCard = false;
    bool metRecorder = false, mukContracted = false;
    int mukSync = 0, hunted = 0;
    bool reported = false, relayAligned = false, signalDecoded = false, gateOpened = false;
    bool guardianDefeated = false, echoRecovered = false, weaponAwakened = false,
         caseClosed = false;
    int suppliesDelivered = 0;
    bool harinRescued = false;
    int villageStep = 0;
    bool soryeongContracted = false, mesContracted = false, learnedMukOrigin = false;
    bool tutorialComplete = false;
};

enum class ArenaPattern { None, Circle, Charge, Pounce, Fan, Cross, Ring, BloodSeal, Poison, Core };

struct ArenaAttack
{
    ArenaPattern pattern = ArenaPattern::None;
    const char* name = "";
    FarmPoint origin{}, direction{0, 1};
    float remaining = 0, windup = 0, radius = 0, reach = 0, damage = 0, pulse = 0;
    bool lingering = false;
    bool Hits(FarmPoint target) const;
    int FootprintShape() const;
};

struct ArenaTrial
{
    int phase = 0;
    bool active = false;
    unsigned used = 0;
    unsigned casts = 0;
    int neutralizedPool = -1;
    std::array<float, 3> mechanismAge{{-1, -1, -1}};

    unsigned DeviceCount() const { return unsigned(phase + 1); }
    unsigned UsedCount() const
    {
        return (used & 1) + ((used >> 1) & 1) + ((used >> 2) & 1);
    }
};

FarmPoint ArenaDevice(int region, unsigned index);
const char* ArenaDeviceName(int region);

struct TownNews
{
    bool known = false;
    int source = -1;
    float time = 0, wealth = 0, safety = 0, insight = 0;
    std::string text;
};

class TownActor : public Actor
{
  public:
    explicit TownActor(std::string name = "잔명 마을") : Actor(std::move(name))
    {
        tickEnabled = false;
    }

    int index = -1;
    std::array<ActorId, 36> homes{};
    std::array<TownNews, 7> news{};
    float dispatchTimer = 10, migrationTimer = 30;
    float alarmRemaining = 0;
    ActorId monsterThreat = NoActor;
    FarmPoint defenseGate{};
    bool gateSealed = false;
};

class TownSiteActor : public Actor
{
  public:
    explicit TownSiteActor(TownSite site) : Actor("TownSite"), site(site)
    {
        tickEnabled = false;
    }

    void Render(ActorRenderContext& context) const override
    {
        context.Draw(*this);
    }

    TownSite site;
    int bossRegion = -1;
    int villageIndex = -1;
};

class NpcActor : public Actor
{
  public:
    NpcActor(std::string name, NpcJob job);
    void Update(float dt, ActorUpdateContext& context) override;

    void Render(ActorRenderContext& context) const override
    {
        context.Draw(*this);
    }

    int UpdateOrder() const override
    {
        return 35;
    }

    NpcJob job;
    NpcAction action = NpcAction::Rest;
    float health = 100, maximumHealth = 100;
    float wealthWeight = .6f, survivalWeight = .8f, insightWeight = .2f, raidWeight = .1f;
    float decision = 0, cooldown = 0, recovery = 0, actionTime = 0, repath = 0;
    float sightTimer = 0;
    FarmPoint sightGoal{};
    bool directSight = false;
    int gold = 60, goods = 0, insight = 0, growth = 0, victories = 0;
    ActorId target = NoActor, aggressor = NoActor;
    bool playerHostile = false;
    bool offender = false;
    bool storyGuardian = false;
    bool wilderness = false;
    bool huntingGround = false, rangedCombat = false;
    bool fieldBoss = false;
    int bossRegion = -1;
    float arenaWindup = .6f;
    const char* arenaClip = "_AttackPrimary";
    float AttackWindup() const
    {
        if (job != NpcJob::Wraith)
        {
            return rangedCombat ? .28f : .30f;
        }
        if (bossRegion >= 0)
        {
            return arenaWindup;
        }
        return monsterForm == 1 ? .22f : monsterForm == 2 ? .55f : .35f;
    }
    int monsterForm = 0; // 0: horned wraith, 1: carrion hound, 2: stone brute.
    int appearancePreset = 0, artCreature = -1;
    float gaitPhase = 0, moveBlend = 0, animationClock = 0, locomotionTime = 0;
    FarmPoint moveFacing{1, 0};
    float attackTime = -1, attackDamage = 0;
    ActorId attackVictim = NoActor;
    FarmPoint attackDirection{1, 0};
    bool attackPlayer = false, attackHit = false;
    bool settlementResident = false;
    bool courier = false, storyResident = false;
    int homeSlot = -1, travelTown = -1, travelSlot = -1;
    bool migrating = false;
    float migrationCooldown = 0;
    TownNews letter;
    std::vector<FarmPoint> travelRoute;
    size_t travelStep = 0;
    FarmPoint wanderGoal;
    float wanderTimer = 0;
    float monsterScan = 0, monsterMemory = 0;
    bool monsterTargetsPlayer = false;
    FarmPoint monsterLastSeen{}; // Parent-local so camera origin rebasing preserves it.
    FarmPoint home, destination;
    std::vector<FarmPoint> path;
    size_t pathIndex = 0;
};

struct WorldIncident
{
    uint64_t id = 0, sourceId = 0;
    float time = 0;
    std::string type, text, actorName, victimName, witnessName;
    ActorId actor = NoActor, victim = NoActor, witness = NoActor, village = NoActor;
    bool rumorIssued = false;
};

// Simulation services are separate from rendering and story progression.
// SceneGraph owns all placed entities; this object stores IDs and session state only.
class LivingWorld
{
  public:
    void Initialize(SceneGraph& graph, uint32_t seed);
    void Tick(float dt, GameplayContext& context);
    void UpdateNpc(NpcActor& npc, float dt, GameplayContext& context);
    bool Interact(GameplayContext& context);
    void PlayerTrade(bool buy, GameplayContext& context, ActorId selected = NoActor,
                     ShopItem item = ShopItem::Heal);
    NpcActor* Merchant(const SceneGraph& graph, ActorId selected = NoActor) const;
    std::vector<NpcActor*> PresentVillagers(const SceneGraph& graph, int village) const;
    static constexpr int HealPrice = 15, StonePrice = 8, StoneBuyPrice = 12, HealAmount = 40;
    void PlayerStrike(bool human,
                      GameplayContext& context,
                      ActorId selected = NoActor,
                      bool basicAttack = false);
    void Damage(NpcActor& victim, float amount, NpcActor* attacker, GameplayContext& context);
    void TogglePK();
    std::string Objective() const;
    int QuestStep() const;
    int QuestStage() const;
    int VillageQuestIndex() const;
    int StoryTargetVillage() const;
    std::string ChapterTitle() const;
    std::pair<int, int> ChapterProgress() const;
    bool InteractVillageStory(const TownSiteActor& site, GameplayContext& context);
    void RestoreGuardian(SceneGraph& graph);
    void SpawnArenaBoss(SceneGraph& graph, ActorId parent, int region);
    float LimitArenaDamage(NpcActor& boss, float damage);
    ArenaAttack arenaAttack;
    ArenaAttack arenaRelease;
    float arenaReleaseAge = 0, arenaHitTime = 0, arenaBreakTime = 0;
    FarmPoint arenaHitPoint{};
    bool arenaPlayerHit = false;
    ArenaTrial arenaTrial;
    bool CombatQuest() const;
    std::string QuestInstruction() const;
    ActorId QuestTarget(const SceneGraph& graph) const;
    std::string Hint(const SceneGraph& graph) const;
    FarmPoint Center(const SceneGraph& graph) const;
    static const char* JobName(NpcJob job);
    static const char* ActionName(NpcAction action);
    static const char* SiteName(TownSite site);
    static NpcAction Choose(const NpcActor& npc);
    static bool Transfer(NpcActor& seller, NpcActor& buyer, int price);
    static bool SelfTest();
    static FarmPoint HomeDoor(int slot);
    TownActor* Village(SceneGraph& graph, int index) const;
    bool BeginTravel(NpcActor& npc, TownActor& target, bool migrate, GameplayContext& context);

    ActorId town = NoActor;
    ActorId guardian = NoActor;
    ActorId shopMerchant = NoActor;
    ActorId arenaBoss = NoActor;
    bool arenaCleared = false;
    unsigned bossRelics = 0;
    bool bossRelicReward = false;
    StoryProgress story;
    bool enabled = false, pk = false, panel = false;
    int gold = 80, goods = 0, notoriety = 0, trades = 0, raids = 0, hunts = 0;
    float clock = 0;
    std::string dialogue = "백연: 이곳은 잔명 마을. 사라진 이름을 기억하는 사람들이 모였어요.";
    std::deque<std::string> events;
    std::deque<WorldIncident> incidents;
    uint64_t murders = 0, rumors = 0;
    uint64_t lettersSent = 0, lettersDelivered = 0, migrations = 0;

  private:
    void BeginMonsterAttack(
        NpcActor& npc, ActorId target, bool player, float damage, FarmPoint position);
    void Note(const std::string& text, const std::string& kind = "world_event");
    void RecordIncident(WorldIncident incident);
    uint64_t nextIncident_ = 1;
    void Decide(NpcActor& npc, GameplayContext& context);
    TownNews MakeNews(const TownActor& town, GameplayContext& context) const;
    void UpdateSettlements(float dt, GameplayContext& context);
    bool Travel(NpcActor& npc, float dt, GameplayContext& context);
    void MoveTo(NpcActor& npc, FarmPoint localGoal, float dt, GameplayContext& context);
    void Trade(NpcActor& npc, GameplayContext& context);
    void Defeat(NpcActor& victim, NpcActor* attacker, GameplayContext& context);
    void AdvanceStory(TownSite site);
    void InteractArena(const TownSiteActor& gate, GameplayContext& context);
    void UpdateArenaBoss(NpcActor& boss, float dt, GameplayContext& context);
    void UpdateMonster(NpcActor& monster, float dt, GameplayContext& context);
    void UpdateVillageDefense(float dt, GameplayContext& context);
    bool UpdateDefender(NpcActor& npc, float dt, GameplayContext& context);
    bool MonsterEntryBlocked(FarmPoint from, FarmPoint to, const SceneGraph& graph) const;
    bool ProtectedByVillage(FarmPoint point, const SceneGraph& graph) const;
    void CompleteArenaDevice(NpcActor& boss, unsigned index);
    unsigned arenaTurn_ = 0;
    float arenaChase_ = 0;
    uint32_t Random();
    uint32_t random_ = 1;
    float summaryTimer_ = 0, strikeCooldown_ = 0;
    float villageDefenseScan_ = 0;
};
