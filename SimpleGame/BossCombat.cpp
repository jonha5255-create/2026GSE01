#include "stdafx.h"
#include "LivingWorld.h"
#include "GameplayContext.h"
#include "GameplayActors.h"
#include "WorldTypes.h"
#include <algorithm>
#include <cmath>

namespace
{
    struct PatternSpec
    {
        ArenaPattern pattern;
        const char* name;
        float windup, radius, reach, damage;
    };

    constexpr PatternSpec Patterns[3][3] = {
        {{ArenaPattern::Circle, "제단 강타", .85f, 64, 0, 23},
         {ArenaPattern::Charge, "뿔 돌진 / 옆으로 회피", 1.1f, 30, 340, 29},
         {ArenaPattern::Ring, "핏빛 고리 / 안쪽 또는 바깥으로", 1.45f, 63, 146, 25}},
        {{ArenaPattern::Pounce, "사냥 도약 / 착지 지점에서 이탈", .85f, 57, 230, 23},
         {ArenaPattern::Fan, "부채꼴 독액 / 포식견의 옆으로", 1.05f, .52f, 270, 25},
         {ArenaPattern::Poison, "독웅덩이 / 오염된 바닥에서 이탈", 1.15f, 64, 0, 14}},
        {{ArenaPattern::Circle, "거신 내려찍기", 1.05f, 72, 0, 28},
         {ArenaPattern::Cross, "십자 균열 / 대각선으로 회피", 1.3f, 36, 310, 32},
         {ArenaPattern::Ring, "붕괴 파동 / 고리 바깥이나 안으로", 1.65f, 92, 200, 31}},
    };

    constexpr PatternSpec TrialPatterns[] = {
        {ArenaPattern::Charge, "봉인 돌진 / 표시된 봉인석 뒤로 유도", 1.75f, 38, 370, 29},
        {ArenaPattern::Poison, "독을 정화 배수구에 유도하세요", 1.15f, 61, 0, 14},
        {ArenaPattern::Core, "붕괴 폭주 / 빛나는 기둥 뒤로", 3.2f, 42, 0, 32},
    };
    constexpr PatternSpec PoisonLeap =
        {ArenaPattern::Pounce, "포식 도약 / 정화수로 유인한 뒤 회피", 1.6f, 57, 340, 26};
    constexpr PatternSpec BloodWave =
        {ArenaPattern::BloodSeal, "핏빛 파동 / 중앙 원으로", 2.6f, 78, 0, 27};
}

FarmPoint ArenaDevice(int region, unsigned index)
{
    constexpr FarmPoint positions[3][3] = {
        {{320, 432}, {222, 301}, {414, 273}},
        {{246, 396}, {395, 357}, {315, 215}},
        {{227, 360}, {408, 381}, {342, 214}},
    };
    return positions[region][index];
}

const char* ArenaDeviceName(int region)
{
    constexpr const char* names[] = {"봉인석", "정화 배수구", "피뢰 기둥"};
    return names[region];
}

bool ArenaAttack::Hits(FarmPoint target) const
{
    const auto delta = Minus(target, origin);
    switch (pattern)
    {
    case ArenaPattern::Circle:
    case ArenaPattern::Poison:
    case ArenaPattern::Pounce:
        return Length(delta) <= radius;
    case ArenaPattern::Ring:
        return Length(delta) >= radius && Length(delta) <= reach;
    case ArenaPattern::BloodSeal:
        return Length(delta) > radius;
    case ArenaPattern::Fan:
        return Length(delta) <= reach
               && delta.x * direction.x + delta.y * direction.y >= Length(delta) * std::cos(radius);
    case ArenaPattern::Cross:
        return (std::abs(delta.x) <= radius && std::abs(delta.y) <= reach)
               || (std::abs(delta.y) <= radius && std::abs(delta.x) <= reach);
    case ArenaPattern::Charge:
    {
        float forward = delta.x * direction.x + delta.y * direction.y;
        float side = delta.x * direction.y - delta.y * direction.x;
        return forward >= 0 && forward <= reach && std::abs(side) <= radius;
    }
    case ArenaPattern::Core:
        return Length(delta) > radius;
    default:
        return false;
    }
}

int ArenaAttack::FootprintShape() const
{
    switch (pattern)
    {
    case ArenaPattern::Circle:
    case ArenaPattern::Poison:
    case ArenaPattern::Pounce: return 1;
    case ArenaPattern::Charge: return 2;
    case ArenaPattern::Fan: return 3;
    case ArenaPattern::Cross: return 4;
    case ArenaPattern::Ring: return 5;
    case ArenaPattern::BloodSeal:
    case ArenaPattern::Core: return 6;
    default: return 0;
    }
}

float LivingWorld::LimitArenaDamage(NpcActor& boss, float damage)
{
    if (arenaTrial.active)
    {
        return 0;
    }
    if (arenaTrial.phase >= 2)
    {
        return damage;
    }
    const float threshold = boss.maximumHealth * (arenaTrial.phase == 0 ? .50f : .15f);
    const float toThreshold = std::max(0.f, boss.health - threshold);
    if (damage < toThreshold)
    {
        return damage;
    }
    ++arenaTrial.phase;
    arenaTrial.active = true;
    arenaTrial.used = arenaTrial.casts = 0;
    arenaTrial.neutralizedPool = -1;
    arenaTrial.mechanismAge.fill(-1);
    arenaAttack = {};
    boss.attackTime = -1;
    boss.cooldown = 1.3f;
    constexpr const char* instructions[] = {
        "뿔왕의 돌진을 빛나는 봉인석에 맞혀 흉갑을 깨뜨리세요.",
        "배수구에 독을 떨어뜨려 정화한 뒤, 포식견의 도약을 정화수로 유인하세요.",
        "빛나는 피뢰 기둥의 원 안에서 폭주를 피하세요. 성공할 때마다 거신이 과열됩니다."};
    dialogue = instructions[boss.bossRegion];
    return toThreshold;
}

void LivingWorld::CompleteArenaDevice(NpcActor& boss, unsigned index)
{
    arenaTrial.used |= 1u << index;
    arenaTrial.mechanismAge[index] = 0;
    if (arenaTrial.UsedCount() == arenaTrial.DeviceCount())
    {
        arenaTrial.active = false;
        arenaAttack = {};
        arenaBreakTime = .45f;
        boss.attackTime = -1;
        boss.cooldown = 2.8f;
        constexpr const char* success[] = {
            "흉갑이 깨져 뿔왕이 기절했습니다. 지금 공격하세요.",
            "정화수를 삼킨 포식견이 쓰러졌습니다. 지금 공격하세요.",
            "과열된 핵이 노출됐습니다. 거신이 냉각되기 전에 공격하세요."};
        dialogue = success[boss.bossRegion];
    }
}

void LivingWorld::UpdateArenaBoss(NpcActor& boss, float dt, GameplayContext& context)
{
    if (boss.health <= 0)
    {
        arenaAttack = {};
        boss.attackTime = -1;
        boss.recovery -= dt;
        if (boss.recovery <= 0)
        {
            boss.Destroy();
            arenaBoss = NoActor;
        }
        return;
    }
    if (context.state == RunState::Lost)
    {
        arenaAttack = {};
        boss.attackTime = -1;
        return;
    }
    const auto origin = Minus(boss.Position(), boss.local);
    const auto player = Minus(context.player.Position(), origin);
    auto hitPlayer = [&](float damage)
    {
        float previous = context.player.health;
        context.player.DamagePlayer(damage, context);
        if (context.player.health < previous)
        {
            arenaHitPoint = player;
            arenaHitTime = .37f;
            arenaPlayerHit = true;
        }
    };
    auto& attack = arenaAttack;
    if (boss.attackTime >= boss.arenaWindup)
    {
        boss.attackTime += dt;
        if (boss.attackTime >= boss.arenaWindup + .36f)
        {
            boss.attackTime = -1;
        }
    }
    if (attack.pattern != ArenaPattern::None)
    {
        attack.remaining -= dt;
        if (attack.lingering)
        {
            attack.pulse -= dt;
            if (attack.pulse <= 0)
            {
                attack.pulse = .9f;
                if (attack.Hits(player))
                {
                    hitPlayer(attack.damage);
                }
            }
        }
        else if (boss.attackTime >= 0)
        {
            boss.attackTime = boss.arenaWindup
                              * std::clamp(1.f - attack.remaining / attack.windup, 0.f, 1.f);
        }
        if (attack.remaining > 0)
        {
            return;
        }
        if (!attack.lingering && attack.pattern == ArenaPattern::Core && arenaTrial.active)
        {
            const auto shelter = ArenaDevice(2, arenaTrial.UsedCount());
            if (Length(Minus(player, shelter)) <= attack.radius)
            {
                CompleteArenaDevice(boss, arenaTrial.UsedCount());
                if (!arenaTrial.active)
                {
                    return;
                }
            }
            else
            {
                hitPlayer(attack.damage);
                arenaTrial.used = 0;
                arenaTrial.mechanismAge.fill(-1);
                dialogue = "피뢰에 실패했습니다. 기둥의 빛과 안전 원을 확인하세요.";
            }
        }
        else if (!attack.lingering && attack.Hits(player))
        {
            hitPlayer(attack.damage);
        }
        if (!attack.lingering && attack.pattern != ArenaPattern::Poison)
        {
            arenaRelease = attack;
            arenaReleaseAge = 0;
        }
        if (attack.pattern == ArenaPattern::Charge)
        {
            const auto start = boss.Position();
            for (float distance = 8; distance <= attack.reach; distance += 8)
            {
                FarmPoint next{start.x + attack.direction.x * distance,
                               start.y + attack.direction.y * distance};
                if (!context.walkable(next.x, next.y, 18))
                {
                    break;
                }
                boss.SetPosition(next);
                unsigned index = arenaTrial.UsedCount();
                if (arenaTrial.active
                    && Length(Minus(boss.local, ArenaDevice(0, index))) < attack.radius)
                {
                    CompleteArenaDevice(boss, index);
                    if (!arenaTrial.active)
                    {
                        return;
                    }
                    break;
                }
            }
        }
        if (attack.pattern == ArenaPattern::Pounce)
        {
            boss.SetPosition({origin.x + attack.origin.x, origin.y + attack.origin.y});
            if (arenaTrial.active && boss.bossRegion == 1 && arenaTrial.neutralizedPool >= 0)
            {
                unsigned pool = unsigned(arenaTrial.neutralizedPool);
                if (Length(Minus(boss.local, ArenaDevice(1, pool))) < 46)
                {
                    arenaTrial.neutralizedPool = -1;
                    CompleteArenaDevice(boss, pool);
                    if (!arenaTrial.active)
                    {
                        return;
                    }
                }
            }
        }
        if (!attack.lingering)
        {
            boss.attackTime = boss.arenaWindup;
        }
        if (attack.pattern == ArenaPattern::Poison && !attack.lingering)
        {
            attack.lingering = true;
            attack.remaining = 3.6f;
            attack.pulse = .9f;
            if (arenaTrial.active && boss.bossRegion == 1)
            {
                for (unsigned i = 0; i < arenaTrial.DeviceCount(); ++i)
                {
                    if (!(arenaTrial.used & (1u << i))
                        && Length(Minus(attack.origin, ArenaDevice(1, i))) < 34)
                    {
                        arenaTrial.neutralizedPool = int(i);
                        arenaTrial.mechanismAge[i] = 0;
                        attack = {};
                        boss.cooldown = 1.2f;
                        dialogue = "정화수가 생성됐습니다. 포식견을 이 원으로 유인하세요.";
                        return;
                    }
                }
            }
            return;
        }
        attack = {};
        boss.cooldown = arenaTrial.phase == 2 ? .9f : 1.35f;
        return;
    }
    boss.cooldown = std::max(0.f, boss.cooldown - dt);
    boss.repath = std::max(0.f, boss.repath - dt);
    boss.action = NpcAction::Hunt;
    const unsigned phase = arenaTurn_ % 3;
    const bool bloodWave = arenaTrial.active && boss.bossRegion == 0
                           && arenaTrial.phase == 2 && arenaTrial.casts % 2 == 1;
    const auto& spec = !arenaTrial.active ? Patterns[boss.bossRegion][phase]
                       : bloodWave ? BloodWave
                       : boss.bossRegion == 1 && arenaTrial.neutralizedPool >= 0 ? PoisonLeap
                       : TrialPatterns[boss.bossRegion];
    const auto delta = Minus(player, boss.local);
    if (boss.cooldown > 0)
    {
        return;
    }
    bool needsApproach = (spec.pattern == ArenaPattern::Circle && Length(delta) > spec.radius - 12)
                         || (spec.pattern == ArenaPattern::Pounce && Length(delta) > spec.reach);
    if (needsApproach && arenaChase_ < 2.f)
    {
        arenaChase_ += dt;
        MoveTo(boss, player, dt, context);
        return;
    }
    if (arenaTrial.active && spec.pattern == ArenaPattern::Charge
        && Length(Minus(boss.local, ArenaDevice(0, arenaTrial.UsedCount()))) > spec.reach - 60.f)
    {
        MoveTo(boss, boss.home, dt, context);
        return;
    }
    arenaChase_ = 0;
    attack.pattern = spec.pattern;
    attack.name = spec.name;
    attack.origin = boss.local;
    if (spec.pattern == ArenaPattern::Poison)
    {
        attack.origin = player;
    }
    if (spec.pattern == ArenaPattern::BloodSeal)
    {
        attack.origin = {ArenaCenter, ArenaCenter};
    }
    if (spec.pattern == ArenaPattern::Core)
    {
        attack.origin = ArenaDevice(2, arenaTrial.UsedCount());
    }
    attack.direction = Length(delta) > .01f ? Unit(delta) : boss.moveFacing;
    attack.remaining = attack.windup = spec.windup * (arenaTrial.phase == 2 ? .82f : 1.f);
    attack.radius = spec.radius;
    attack.reach = spec.reach;
    if (spec.pattern == ArenaPattern::Charge || spec.pattern == ArenaPattern::Pounce)
    {
        float travel = spec.pattern == ArenaPattern::Pounce ? std::min(spec.reach, Length(delta))
                                                           : spec.reach;
        const auto start = boss.Position();
        float reachable = 0;
        while (reachable < travel)
        {
            float next = std::min(travel, reachable + 8.f);
            if (!context.walkable(start.x + attack.direction.x * next,
                                  start.y + attack.direction.y * next, 18))
            {
                break;
            }
            reachable = next;
            if (arenaTrial.active && spec.pattern == ArenaPattern::Charge)
            {
                const auto device = ArenaDevice(0, arenaTrial.UsedCount());
                const FarmPoint point{boss.local.x + attack.direction.x * next,
                                      boss.local.y + attack.direction.y * next};
                if (Length(Minus(point, device)) < attack.radius)
                {
                    break;
                }
            }
        }
        if (spec.pattern == ArenaPattern::Pounce)
        {
            attack.origin = {boss.local.x + attack.direction.x * reachable,
                             boss.local.y + attack.direction.y * reachable};
        }
        else
        {
            attack.reach = reachable;
        }
    }
    attack.damage = spec.damage * (arenaTrial.phase == 2 ? 1.2f : 1.f);
    boss.attackDirection = attack.direction;
    boss.arenaWindup = attack.windup;
    if (spec.pattern == ArenaPattern::Pounce)
    {
        boss.arenaClip = Length(delta) < 72 ? "_AttackPrimary" : "_Jump";
    }
    else if (spec.pattern == ArenaPattern::Poison || spec.pattern == ArenaPattern::Core
             || spec.pattern == ArenaPattern::BloodSeal)
    {
        boss.arenaClip = "_TrialCast";
    }
    else
    {
        boss.arenaClip = spec.pattern == ArenaPattern::Circle ? "_AttackPrimary" : "_AttackSecondary";
    }
    boss.attackTime = 0;
    if (arenaTrial.active)
    {
        ++arenaTrial.casts;
    }
    else
    {
        ++arenaTurn_;
    }
}
