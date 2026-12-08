#pragma once
#include "AssetPreview.h"
#include "LivingWorld.h"
#include "GameplayActors.h"
#include "PlayerAnimator.h"
#include "YokaiAssets.h"
#include "WeaponVfxActor.h"
#include <unordered_map>

namespace Art
{
    class WorldArt
    {
      public:
        static std::shared_ptr<WorldArt> Shared();
        WorldArt();
        void Npc(PrototypeRenderer& r, const NpcActor& npc, Point p, float zoom, float time,
                 float hurtAge = -1.f);
        void Player(PrototypeRenderer& r,
                    const PlayerActor& player,
                    const WeaponActor& weapon,
                    Point p,
                    float zoom,
                    float time);
        void Enemy(PrototypeRenderer& r, const EnemyActor& enemy, Point p, float zoom, float time);
        bool Arena(PrototypeRenderer& r, int region, Point p, float scale);
        Point BossScreenBounds(int region);
        void BossAttackFx(PrototypeRenderer& r, int region, const ArenaAttack& attack,
                          Point p, float zoom, float releaseAge = -1.f);
        void BossDevice(PrototypeRenderer& r, int region, unsigned index, Point p,
                        float zoom, float opacity, float age);
        Point BossDeviceEffect(int region, unsigned index, float zoom) const;
        void BossHitFx(PrototypeRenderer& r, Point p, float zoom, float age);
        void Companion(
            PrototypeRenderer& r, const PlayerActor& player, Point p, float zoom, float time);
        void Vfx(PrototypeRenderer& r, const WeaponVfxActor& actor, Point p, float zoom);
        void Static(PrototypeRenderer& r,
                    const std::string& slot,
                    int index,
                    Point p,
                    float width,
                    float depth,
                    float zoom,
                    float opacity = 1,
                    bool vertical = false);
        int BuildingIndex(int region, uint32_t variant) const;
        int RuinBuildingIndex(uint32_t variant) const;
        bool VerifyBuildingPlacement() const;
        bool VerifyBossBuildings(PrototypeRenderer& r);
        bool VerifyBossFootprints(PrototypeRenderer& r);

      private:
        struct Source
        {
            struct SkinFrame
            {
                Pose pose;
                std::vector<std::array<float, 16>> bones;
                uint64_t used = 0;
            };

            std::shared_ptr<const Model> model;
            Pose bind;
            std::map<std::string, SkinFrame> frames;
            std::map<std::string, std::vector<PrototypeRenderer::ModelVertex>> geometry;
            std::vector<std::array<float, 16>> bindBones;
            std::vector<float> npcUpperBody;
            Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
            Vec3 effectAnchor;
            Vec3 effectAnchorLocal;
            size_t effectAnchorNode = size_t(-1);
            bool effectAnchorReady = false;
        };

        Source& File(const std::string& path);
        Source::SkinFrame& PoseFrame(Source& source, const std::string& name, float seconds);
        void Animated(PrototypeRenderer& r,
                      Point origin,
                      float scale,
                      const std::string& file,
                      const std::string& clip,
                      float time,
                      float yaw,
                      const std::map<std::string, int>& parts,
                      float opacity = 1,
                      bool authoredNormals = false,
                      bool linearMaterial = false);
        std::vector<std::array<float, 16>> Palette(const Model& model, const Pose& pose) const;
        const std::vector<PrototypeRenderer::ModelVertex>& Geometry(
            Source& source,
            const std::map<std::string, int>& parts,
            std::string& key,
            bool rigidNodes = false,
            bool authoredNormals = false);
        void NodeDraw(PrototypeRenderer& r,
                      Source& source,
                      const std::string& file,
                      const Pose& pose,
                      const Matrix& attachment,
                      const YokaiFormAsset* form,
                      int evolution,
                      Point p,
                      float scale,
                      float yaw,
                      float opacity = 1,
                      bool sharedDepth = false,
                      bool additive = false,
                      const PrototypeRenderer::ModelFootprint& footprint = {});
        Matrix HandAttachment(const Model& model,
                              const Pose& bind,
                              const Pose& pose,
                              int family,
                              bool left = false) const;
        void AttachWeapon(PrototypeRenderer& r,
                          const PlayerActor& player,
                          Pose& pose,
                          Source& body,
                          Point p,
                          float zoom,
                          float opacity);
        void FitRifleHands(Source& body, Pose& pose, float gripBlend);
        const Creature& CreatureModel(int index) const;
        void CreatureDraw(PrototypeRenderer& r,
                          const Creature& creature,
                          const std::string& action,
                          float seconds,
                          Point p,
                          float zoom,
                          float facingX,
                          float facingY,
                          bool boss = false);
        AssetLibrary library_;
        struct BossEffect
        {
            std::string file;
            float release = 0, radius = 0, reach = 0;
        };
        std::map<std::string, BossEffect> bossEffects_;
        std::array<std::string, 3> bossDevices_;
        struct GimmickBuilding
        {
            std::string file, clip;
            Vec3 interaction, effect;
        };
        std::array<std::array<GimmickBuilding, 3>, 3> gimmickBuildings_;
        std::string bossHit_;
        float bossFxScale_ = 1;
        std::map<std::string, Source> sources_;
        std::map<std::string, std::map<int, std::string>> files_;
        std::vector<std::vector<int>> regions_;
        uint64_t access_ = 0;
        PlayerAnimator playerAnimator_;
        Pose rifleReady_;
        const YokaiAssets* yokai_ = nullptr;
        Vec3 muzzleBody_;
        Vec3 pistolMuzzleRight_, pistolMuzzleLeft_;
        float muzzleYaw_ = 0;
        ActorId muzzleOwner_ = NoActor;
    };
} // namespace Art
