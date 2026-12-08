#pragma once
#include "PrototypeRenderer.h"
#include "LevelOne.h"
#include "WorldActors.h"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <map>
#include <utility>

namespace Art
{
    class WorldArt;
}

class PrototypeWorld : private ActorRenderContext
{
  public:
    explicit PrototypeWorld(uint32_t seed = 2026, bool living = true);
    void Update(float dt);
    void Key(unsigned char key, bool down);
    void MouseAttack(int x, int y, int width, int height);
    void MouseSkill();
    void MouseRight(int x, int y, int width, int height);
    void BeginTutorial();
    void PrepareArt();
    void SaveGame(const std::filesystem::path& path) const;
    static std::unique_ptr<PrototypeWorld> LoadGame(const std::filesystem::path& path, bool living,
                                                   uint32_t seed = 2026);
    void Respawn();
    int ProgressCheckpoint() const;
    bool TravelMenuOpen() const { return portalTown_ >= 0; }
    bool CloseTravelMenu();
    bool DialogueOpen() const { return !dialogueLines_.empty(); }
    bool MenuOpen() const { return TravelMenuOpen() || itemPanel_ != ItemPanel::None || DialogueOpen(); }
    bool CloseMenu();
    uint32_t Seed() const { return seed_; }
    void Draw(PrototypeRenderer& r);
    void DrawUI(PrototypeRenderer& r);
    void Draw(const WeaponVfxActor& actor) override;
    static bool SelfTest();
    void PreviewBoss();
    void PreviewAttack(YokaiForm form, float phase);
    void PreviewYokai(YokaiForm form, int level, bool weaponForm, bool skill = true);
    void PreviewExpedition();
    void PreviewRoadJunction();
    void PreviewRuins();
    void PreviewArena(int region, bool released = false);
    void PreviewVillage(int village, bool menu = false);
    void PreviewStoryVillage(int village);
    void PreviewDialogue();
    void PreviewInventory(bool shop);
    void PreviewNpcPanel(int village, int page = 0);

  private:
    using Coord = std::pair<int64_t, int64_t>;
    static CityChunk Generate(Coord coord, uint32_t seed = 2026);
    void Stream();
    void PopulateChunk(Coord coord, ChunkActor& chunk);
    bool Blocked(const Location& p, float radius = 12) const;
    bool Walkable(float x, float y, float radius) const;
    void Move(float dx, float dy);
    void Relocate(const Location& target);
    bool OpenVillagePortal();
    void TravelToVillage(int village);
    void DrawTravelMenu(PrototypeRenderer& r);
    void DrawItemPanel(PrototypeRenderer& r);
    void DrawDialogue(PrototypeRenderer& r);
    void DrawPlayerStatus(PrototypeRenderer& r);
    void OpenDialogue(const std::string& text);
    void AdvanceDialogue();
    std::vector<std::string> dialogueLines_;
    std::string dialogueSpeaker_;
    size_t dialoguePage_ = 0;
    int tutorialLesson_ = -1;
    void ShowTutorialLesson(int lesson);
    void TradeFromPanel(bool buy, ShopItem item = ShopItem::Heal);
    void ClickItemPanel(int x, int y, int width, int height, bool sell = false);
    std::vector<NpcActor*> NpcPanelResidents();
    void ChangeNpcPage(int delta);
    float NpcPanelHeight(size_t count) const;
    static constexpr int NpcPageSize = 8;
    int npcPage_ = 0, npcPanelVillage_ = -2;
    void EnterBossRoom(int region);
    void LeaveBossRoom(bool defeated);
    void DrawBossRoom(PrototypeRenderer& r);
    void BossRoomHud(PrototypeRenderer& r);
    Point Project(float x, float y, float z = 0) const;
    void Floor(PrototypeRenderer& r, float x, float y, const CityChunk& chunk);
    void FloorGeometry(PrototypeRenderer& r, float x, float y, const CityChunk& chunk);
    void LocalMesh(PrototypeRenderer& r,
                   const std::string& key,
                   float x,
                   float y,
                   float opacity,
                   const std::function<void()>& build);
    void BuildingGeometry(PrototypeRenderer& r,
                          float x,
                          float y,
                          float w,
                          float d,
                          float h,
                          uint32_t seed,
                          float alpha,
                          bool haunted,
                          bool residential);
    void Building(PrototypeRenderer& r,
                  float x,
                  float y,
                  float w,
                  float d,
                  float height,
                  uint32_t seed,
                  bool residential = false);
    void Player(PrototypeRenderer& r, const PlayerActor& actor);
    void Weapon(PrototypeRenderer& r, const WeaponActor& actor);
    void Rift(PrototypeRenderer& r, float x, float y);
    void Hud(PrototypeRenderer& r);
    void LivingHud(PrototypeRenderer& r);
    void Draw(const NpcActor& actor) override;
    void Draw(const TownSiteActor& actor) override;
    void Enemy(PrototypeRenderer& r, const EnemyActor& enemy);
    void Loot(PrototypeRenderer& r, const LootActor& item);
    void Ring(PrototypeRenderer& r, float x, float y, float radius, Ink color, float width = 1);
    void Draw(const PlayerActor& actor) override;
    void Draw(const WeaponActor& actor) override;
    void Draw(const RangeActor& actor) override;
    void Draw(const EnemyActor& actor) override;
    void Draw(const ProjectileActor& actor) override;
    void Draw(const LootActor& actor) override;
    void Draw(const EffectActor& actor) override;
    void Draw(const PortalActor& actor) override;
    void Draw(const TelegraphActor& actor) override;
    void Draw(const FloorActor& actor) override;
    void Draw(const BuildingActor& actor) override;
    void Draw(const LampActor& actor) override;
    void Draw(const RainActor& actor) override;
    void Draw(const HudActor& actor) override;
    void Draw(const NatureActor& actor) override;
    std::shared_ptr<Art::WorldArt> art_;
    bool artFailed_ = false;
    PrototypeRenderer* activeRenderer_ = nullptr;
    std::map<Coord, ActorId> chunkActors_;
    std::map<Coord, CityChunk> chunks_;
    mutable std::map<Coord, CityChunk> collisionChunks_;
    uint64_t monitorWorldId_ = 0;
    Location player_;
    uint32_t seed_ = 2026;
    LevelOne level_;
    std::optional<LevelOne> overworld_;
    int arenaRegion_ = -1;
    FarmPoint arenaPosition_{};
    bool keys_[256] = {};
    bool mapExpanded_ = false;
    int portalTown_ = -1, portalDestination_ = 0;
    enum class ItemPanel { None, Inventory, Shop };
    ItemPanel itemPanel_ = ItemPanel::None;
    bool distortion_ = true, memory_ = false, debug_ = false;
    float time_ = 0, zoom_ = 1;
    Point center_{640, 400}, cameraLag_{0, 0};
};
