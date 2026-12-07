#include "stdafx.h"
#include "GameplayActors.h"
#include "GameplayContext.h"
#include "LivingWorld.h"
#include "WeaponVfxActor.h"
#include <algorithm>

bool WeaponActor::CastSkill(GameplayContext& context)
{
    auto* owner = Scene().Get<PlayerActor>(Parent());
    if (!owner || !owner->weapon || owner->weaponRaise > 0 || owner->health <= 0
        || context.state == RunState::Lost
        || context.state == RunState::Won || skillTime >= 0)
    {
        return false;
    }
    auto& growth = owner->yokaiGrowth[int(owner->yokai)];
    if (growth.level < 3 || growth.skillCooldown > 0)
    {
        context.Effect(
            Position(), growth.level < 3 ? "요괴 LV.3에 스킬 해금" : "스킬 재사용 대기 중", 1);
        return false;
    }
    skillForm = owner->yokai;
    skillTime = 0;
    skillPulses = 0;
    skillDamage = (skillForm == YokaiForm::Claw ? 13.f : 32.f) + growth.level * 3.f;
    if (skillForm == YokaiForm::Soryeong)
    {
        skillDamage = 12.f + growth.level * 1.5f;
    }
    growth.skillCooldown = skillForm == YokaiForm::Claw ? 6.f : 8.f;
    float nearest = owner->Range();
    for (auto* npc : context.scene.Query<NpcActor>())
    {
        float distance = Length(Minus(npc->Position(), Position()));
        if (npc->job == NpcJob::Wraith && npc->health > 0 && distance < nearest
            && Navigation::Sight(Position(), npc->Position(), context.walkable))
        {
            nearest = distance;
            aim = Unit(Minus(npc->Position(), Position()));
        }
    }
    for (auto* enemy : context.scene.Query<EnemyActor>())
    {
        float distance = Length(Minus(enemy->Position(), Position()));
        if (enemy->health > 0 && distance < nearest
            && Navigation::Sight(Position(), enemy->Position(), context.walkable))
        {
            nearest = distance;
            aim = Unit(Minus(enemy->Position(), Position()));
        }
    }
    context.Effect(Position(), owner->SkillName(), 1.1f);
    skillAim = aim;
    ++skillSerial;
    WeaponVfxActor::Spawn(Scene(),
                          int(skillForm),
                          Art::WeaponEffectKind::Skill,
                          Position(),
                          aim,
                          owner->Id(),
                          owner->Evolution(),
                          -1);
    return true;
}

void WeaponActor::UpdateSkill(float dt, GameplayContext& context)
{
    if (skillTime < 0)
    {
        return;
    }
    auto* owner = Scene().Get<PlayerActor>(Parent());
    if (!owner || !owner->weapon || owner->yokai != skillForm || owner->health <= 0
        || context.state == RunState::Lost || context.state == RunState::Won)
    {
        skillTime = -1;
        return;
    }
    skillTime += dt;
    int pulses = skillForm == YokaiForm::Claw || skillForm == YokaiForm::Soryeong ? 3 : 1;
    while (skillPulses < pulses && skillTime >= .25f + skillPulses * .14f)
    {
        ++skillPulses;
        if (IsRangedYokai(skillForm))
        {
            int spread = skillForm == YokaiForm::Soryeong ? 1 : 2;
            for (int ray = -spread; ray <= spread; ++ray)
            {
                float angle = ray * .16f;
                FarmPoint direction{aim.x * std::cos(angle) - aim.y * std::sin(angle),
                                    aim.x * std::sin(angle) + aim.y * std::cos(angle)};
                auto& bullet = context.scene.Spawn<ProjectileActor>(
                    NoActor,
                    FarmPoint{direction.x * 620, direction.y * 620},
                    owner->Range(),
                    skillDamage);
                bullet.SetPosition(Position());
            }
            muzzleFlash = .3f;
            owner->ApplyShotRecoil(aim, true);
            BeginAttackAnimation(owner->yokai, owner->yokai == YokaiForm::Soryeong ? .40f : .20f);
        }
        else
        {
            float radius = skillForm == YokaiForm::Sword ? 145.f
                           : skillForm == YokaiForm::Mes ? 125.f : 100.f;
            auto inReach = [&](Actor& target)
            {
                auto delta = Minus(target.Position(), Position());
                return Length(delta) <= radius
                       && (skillForm == YokaiForm::Sword
                           || delta.x * aim.x + delta.y * aim.y >= -10)
                       && Navigation::Sight(Position(), target.Position(), context.walkable);
            };
            for (auto* npc : context.scene.Query<NpcActor>())
            {
                if (npc->job == NpcJob::Wraith && npc->health > 0 && inReach(*npc)
                    && context.society)
                {
                    context.society->Damage(*npc, skillDamage, nullptr, context);
                }
            }
            for (auto* enemy : context.scene.Query<EnemyActor>())
            {
                if (enemy->health > 0 && inReach(*enemy))
                {
                    enemy->TakeDamage(skillDamage, context);
                }
            }
            StartSwing({Position().x + aim.x * 70, Position().y + aim.y * 70});
        }
    }
    if (skillTime >= 1.f)
    {
        skillTime = -1;
    }
}

void WeaponActor::StartSwing(FarmPoint target)
{
    auto* owner = Scene().Get<PlayerActor>(Parent());
    if (!owner || !owner->weapon || IsRangedYokai(owner->yokai))
    {
        return;
    }
    auto direction = Unit(Minus(target, Position()));
    if (Length(direction) > 0)
    {
        aim = direction;
    }
    swingSide = -swingSide;
    bool quick = owner->yokai == YokaiForm::Claw || owner->yokai == YokaiForm::Mes;
    swingDuration = quick ? .18f : .42f;
    swingTime = swingDuration;
    BeginAttackAnimation(owner->yokai, quick ? .20f : .50f);
    if (skillTime < 0)
    {
        float contact = owner->yokai == YokaiForm::Sword ? .23f
                        : owner->yokai == YokaiForm::Mes ? .08f : .065f;
        auto* effect = WeaponVfxActor::Spawn(Scene(),
                              int(owner->yokai),
                              Art::WeaponEffectKind::Basic,
                              Position(),
                              aim,
                              owner->Id(),
                              owner->Evolution(),
                              contact);
        if (effect)
        {
            effect->strokeSide = animationStroke;
        }
    }
}

void WeaponActor::BeginAttackAnimation(YokaiForm form, float duration)
{
    animationForm = form;
    animationTime = 0;
    animationDuration = duration;
    animationAim = aim;
    animationStroke = swingSide;
    ++animationSerial;
}

float WeaponActor::SwingProgress() const
{
    return swingTime > 0 ? 1 - swingTime / swingDuration : 0;
}

float WeaponActor::SwingLunge() const
{
    return swingTime > 0 ? std::sin(SwingProgress() * 3.14159265f) * 7 : 0;
}

void WeaponActor::Update(float dt, ActorUpdateContext& services)
{
    auto& context = dynamic_cast<GameplayContext&>(services);
    if (animationTime >= 0)
    {
        animationTime += dt;
        if (animationTime >= animationDuration)
        {
            animationTime = -1;
        }
    }
    UpdateSkill(dt, context);
    shotTimer_ = std::max(0.f, shotTimer_ - dt);
    muzzleFlash = std::max(0.f, muzzleFlash - dt);
    auto* owner = Scene().Get<PlayerActor>(Parent());
    if (!owner || !owner->weapon || owner->health <= 0 || owner->yokai != animationForm)
    {
        animationTime = -1;
    }
    swingTime = std::max(0.f, swingTime - dt);
    if (!owner || !owner->weapon || IsRangedYokai(owner->yokai))
    {
        swingTime = 0;
    }
    if (owner && owner->weapon && IsRangedYokai(owner->yokai) && skillTime < 0
        && context.state != RunState::Won && context.state != RunState::Lost)
    {
        Shoot(context);
    }
}

bool WeaponActor::Shoot(GameplayContext& context)
{
    auto* owner = Scene().Get<PlayerActor>(Parent());
    if (!owner || owner->weaponRaise > 0 || !IsRangedYokai(owner->yokai) || shotTimer_ > 0)
    {
        return false;
    }
    Actor* target = nullptr;
    float nearest = owner->Range();
    for (auto* enemy : context.scene.Query<EnemyActor>())
    {
        FarmPoint delta = Minus(enemy->Position(), Position());
        float distance = Length(delta);
        if (enemy->health > 0 && distance <= nearest
            && Navigation::Sight(Position(), enemy->Position(), context.walkable))
        {
            target = enemy;
            nearest = distance;
        }
    }
    if (context.society)
    {
        for (auto* npc : context.scene.Query<NpcActor>())
        {
            float distance = Length(Minus(npc->Position(), Position()));
            if (npc->job == NpcJob::Wraith && npc->health > 0 && distance < nearest
                && Navigation::Sight(Position(), npc->Position(), context.walkable))
            {
                target = npc;
                nearest = distance;
            }
        }
    }
    if (!target)
    {
        return false;
    }
    return ShootAt(*target, context);
}

bool WeaponActor::ShootAt(Actor& target, GameplayContext& context)
{
    auto* owner = Scene().Get<PlayerActor>(Parent());
    if (!owner || owner->weaponRaise > 0 || !IsRangedYokai(owner->yokai) || shotTimer_ > 0
        || context.state == RunState::Lost || context.state == RunState::Won
        || Length(Minus(target.Position(), Position())) > owner->Range()
        || !Navigation::Sight(Position(), target.Position(), context.walkable))
    {
        return false;
    }
    auto* npc = dynamic_cast<NpcActor*>(&target);
    if (npc
        && (npc->health <= 0
            || (npc->job != NpcJob::Wraith && (!context.society || !context.society->pk))))
    {
        return false;
    }
    aim = Unit(Minus(target.Position(), Position()));
    FarmPoint origin = Position();
    if (owner->yokai == YokaiForm::Soryeong)
    {
        pistolHand = -pistolHand;
        origin.x -= aim.y * 7 * pistolHand;
        origin.y += aim.x * 7 * pistolHand;
    }
    auto direction = Unit(Minus(target.Position(), origin));
    auto& bullet = context.scene.Spawn<ProjectileActor>(
        NoActor, FarmPoint{direction.x * 560, direction.y * 560}, owner->Range(), owner->Damage());
    bullet.SetPosition(origin);
    if (npc && npc->job != NpcJob::Wraith)
    {
        bullet.humanTarget = npc->Id();
    }
    shotTimer_ = owner->Cooldown();
    muzzleFlash = .12f;
    owner->ApplyShotRecoil(aim);
    BeginAttackAnimation(owner->yokai, owner->yokai == YokaiForm::Soryeong
                                         ? std::min(.18f, owner->Cooldown()) : .20f);
    auto* effect = WeaponVfxActor::Spawn(Scene(),
                          int(owner->yokai),
                          Art::WeaponEffectKind::Basic,
                          Position(),
                          aim,
                          owner->Id(),
                          owner->Evolution());
    if (effect && owner->yokai == YokaiForm::Soryeong)
    {
        effect->firingHand = pistolHand;
    }
    return true;
}
