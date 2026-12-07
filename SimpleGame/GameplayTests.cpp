#include "stdafx.h"
#include "LevelOne.h"
#include "WeaponVfxActor.h"
#include <iostream>

bool LevelOne::SelfTest()
{
    bool ok = SceneGraph::SelfTest();
    auto check = [&](bool pass, const char* name)
    {
        std::cout << (pass ? "PASS " : "FAIL ") << name << '\n';
        ok = ok && pass;
    };
    Walkable open = [](float, float, float)
    {
        return true;
    };
    Walkable wall = [](float x, float, float radius)
    {
        return x < 60 - radius || x > 90 + radius;
    };
    LevelOne a;
    {
        LevelOne trail;
        auto services = trail.Context(open);
        auto& hero = trail.Player();
        auto& weapon = trail.Weapon();
        hero.SelectYokai(YokaiForm::Mes);
        hero.weapon = true;
        weapon.StartSwing({75, 0});
        auto effects = trail.Graph().Query<WeaponVfxActor>();
        auto* effect = effects.empty() ? nullptr : effects.front();
        bool follow = effect && effect->Opacity() == 0;
        if (effect)
        {
            hero.SetPosition({20, 0});
            effect->Update(.04f, services);
            follow &= effect->Position().x == 20 && !effect->released;
            hero.SetPosition({30, 0});
            effect->Update(.05f, services);
            follow &= effect->released && effect->Position().x == 30 && effect->Opacity() > 0;
            hero.SetPosition({40, 0});
            effect->Update(.04f, services);
            follow &= effect->Position().x == 30;
        }
        check(follow, "delayed slash follows windup movement then leaves its trail at the release point");
        int first = weapon.animationStroke;
        weapon.StartSwing({90, 0});
        effects = trail.Graph().Query<WeaponVfxActor>();
        check(weapon.animationStroke == -first && weapon.animationDuration <= hero.StrikeCooldown()
                  && !effects.empty() && effects.back()->strokeSide == weapon.animationStroke,
              "Mes alternating cross cuts finish within the attack interval and mirror their VFX");
        if (effect)
        {
            effect->Update(.12f, services);
        }
        check(effect && effect->Opacity() == 0 && trail.Graph().Query<WeaponVfxActor>().size() == 1,
              "fast slash fades and expires before overlapping the next completed attack");
    }
    {
        LevelOne vfx;
        auto services = vfx.Context(open);
        auto& hero = vfx.Player();
        auto& item = vfx.Weapon();
        hero.SelectYokai(YokaiForm::Sword);
        item.StartSwing({80, 0});
        check(vfx.Graph().Query<WeaponVfxActor>().empty(),
              "companion mode does not emit a weapon slash");
        hero.weapon = true;
        item.StartSwing({80, 0});
        auto effects = vfx.Graph().Query<WeaponVfxActor>();
        bool delayed = effects.size() == 1 && effects[0]->elapsed < 0;
        if (delayed)
        {
            effects[0]->Update(.24f, services);
        }
        check(delayed && effects[0]->elapsed > 0,
              "weapon slash starts at the authored swing contact window");
        hero.weapon = false;
        if (delayed)
        {
            effects[0]->Update(.01f, services);
        }
        check(vfx.Graph().Query<WeaponVfxActor>().empty(),
              "transforming back cancels owner-bound weapon effects");
        auto* impact =
            WeaponVfxActor::Spawn(vfx.Graph(), -1, Art::WeaponEffectKind::Impact, {70, 0}, {1, 0});
        if (impact)
        {
            impact->Update(.6f, services);
        }
        check(impact && vfx.Graph().Query<WeaponVfxActor>().empty(),
              "impact effects expire without changing gameplay state");
    }
    {
        LevelOne motion;
        auto services = motion.Context(open);
        auto& hero = motion.Player();
        auto& item = motion.Weapon();
        hero.weapon = true;
        hero.yokai = YokaiForm::Ranged;
        services.movePlayer = [](float, float)
        {
        };
        auto& target = motion.SpawnEnemy({100, 0});
        check(item.ShootAt(target, services) && item.animationTime == 0,
              "a real projectile starts the visual attack clock");
        hero.Update(.17f, services);
        item.Update(.17f, services);
        check(hero.firingHold == 0 && item.animationTime > .16f,
              "gun animation recovery continues after the movement hold ends");
        hero.SelectYokai(YokaiForm::Claw);
        item.Update(.01f, services);
        check(item.animationTime < 0, "weapon switching cancels an old visual attack");
    }
    {
        LevelOne relics;
        auto services = relics.Context(open);
        for (int region = 0; region < 3; ++region)
        {
            auto& boss = relics.Graph().Spawn<NpcActor>(NoActor, "test relic boss", NpcJob::Wraith);
            boss.bossRegion = region;
            boss.fieldBoss = true;
            relics.society.Damage(boss, 10000, nullptr, services);
        }
        check(relics.society.bossRelics == 7 && relics.society.bossRelicReward,
              "three distinct bosses award relics and complete the side quest");
        int gold = relics.society.gold;
        auto& duplicate = relics.Graph().Spawn<NpcActor>(NoActor, "duplicate boss", NpcJob::Wraith);
        duplicate.bossRegion = 0;
        duplicate.gold = duplicate.goods = 0;
        relics.society.Damage(duplicate, 10000, nullptr, services);
        check(relics.society.gold == gold, "recreated boss cannot repeat relic completion reward");
    }
    {
        LevelOne recoil;
        auto services = recoil.Context(open);
        auto& hero = recoil.Player();
        FarmPoint displacement{};
        services.movePlayer = [&](float x, float y)
        {
            displacement.x += x;
            displacement.y += y;
        };
        hero.moveInput = {1, 0};
        hero.ApplyShotRecoil({1, 0});
        hero.Update(.08f, services);
        check(displacement.x < 0 && std::abs(displacement.y) < .001f && hero.walkPhase == 0,
              "shot recoil pushes backward and suppresses walking during firing hold");
        hero.Update(.3f, services);
        check(hero.firingHold == 0 && hero.walkPhase > 0,
              "movement resumes after the short firing hold");
        hero.ApplyShotRecoil({1, 0}, true);
        check(hero.firingHold > .16f && hero.recoilVelocity.x < -100,
              "shotgun skill has stronger recoil");
        recoil.state = RunState::Lost;
        hero.Update(.02f, services);
        check(hero.firingHold == 0 && Length(hero.recoilVelocity) == 0,
              "death clears recoil and firing hold");
    }
    {
        LevelOne growth;
        auto services = growth.Context(open);
        auto& hero = growth.Player();
        auto& weapon = growth.Weapon();
        FarmPoint displacement{};
        services.movePlayer = [&](float x, float y)
        {
            displacement.x += x;
            displacement.y += y;
        };
        hero.ApplyShotRecoil({1, 0}, true);
        hero.SelectYokai(YokaiForm::Soryeong);
        hero.weapon = true;
        auto& target = growth.SpawnEnemy({100, 0});
        bool fired = weapon.ShootAt(target, services);
        hero.Update(.1f, services);
        check(fired && hero.firingHold == 0 && Length(hero.recoilVelocity) == 0
                  && Length(displacement) == 0,
              "pistol selection clears previous recoil and normal firing never pushes the player");
        hero.moveInput = {1, 0};
        hero.Update(.1f, services);
        check(Length(displacement) >= hero.MoveSpeed() * .099f,
              "pistol firing does not interrupt walking");
        displacement = {};
        hero.moveInput = {};
        hero.yokaiGrowth[int(YokaiForm::Soryeong)].level = 3;
        bool cast = weapon.CastSkill(services);
        weapon.Update(.26f, services);
        hero.Update(.1f, services);
        check(cast && weapon.skillPulses == 1 && hero.firingHold == 0
                  && Length(hero.recoilVelocity) == 0 && Length(displacement) == 0,
              "pistol burst skill also has no displacement or movement hold");
    }
    {
        LevelOne growth;
        auto services = growth.Context(open);
        auto& hero = growth.Player();
        hero.SelectYokai(YokaiForm::Sword);
        hero.weapon = true;
        check(!growth.Weapon().CastSkill(services), "yokai skills are locked before level three");
        hero.AddYokaiExperience(120, services);
        check(hero.level == 1 && hero.Companion().level == 3 && hero.Evolution() == 1,
              "yokai experience evolves independently from the character");
        hero.SelectYokai(YokaiForm::Claw);
        check(hero.Companion().level == 1, "each yokai retains independent progression");
        hero.SelectYokai(YokaiForm::Sword);
        hero.weapon = true;
        auto& target = growth.SpawnEnemy({50, 0});
        target.health = target.maximumHealth = 200;
        auto& citizen = growth.Graph().Spawn<NpcActor>(NoActor, "시민", NpcJob::Merchant);
        citizen.local = {40, 0};
        check(growth.Weapon().CastSkill(services), "unlocked sword skill starts its cast");
        growth.Weapon().Update(.1f, services);
        check(target.health == 200, "skill charge animation precedes damage");
        growth.Weapon().Update(.16f, services);
        check(target.health < 200 && citizen.health == 100,
              "sword skill damages monsters without harming civilians");
        check(!growth.Weapon().CastSkill(services), "skill cooldown prevents repeated casts");
        hero.SelectYokai(YokaiForm::Claw);
        growth.Weapon().Update(.1f, services);
        check(growth.Weapon().skillTime < 0 && hero.yokaiGrowth[0].skillCooldown > 0,
              "switching cancels a skill without resetting its cooldown");
    }
    for (auto form : {YokaiForm::Soryeong, YokaiForm::Mes})
    {
        LevelOne combat;
        auto services = combat.Context(open);
        auto& hero = combat.Player();
        auto& weapon = combat.Weapon();
        hero.SelectYokai(form);
        check(!hero.weapon && hero.Companion().level == 1,
              "new yokai starts in companion form with independent growth");
        hero.weapon = true;
        auto& target = combat.SpawnEnemy({50, 0});
        target.health = target.maximumHealth = 500;
        if (form == YokaiForm::Soryeong)
        {
            bool first = weapon.ShootAt(target, services);
            auto bullets = combat.Graph().Query<ProjectileActor>();
            int hand = weapon.pistolHand;
            float firstY = first && !bullets.empty() ? bullets[0]->Position().y : 0;
            check(first && bullets.size() == 1 && bullets[0]->damage == hero.Damage(),
                  "Soryeong fires one low-damage projectile per trigger");
            bool blocked = !weapon.ShootAt(target, services) && weapon.pistolHand == hand;
            weapon.shotTimer_ = 0;
            bool second = weapon.ShootAt(target, services);
            bullets = combat.Graph().Query<ProjectileActor>();
            auto effects = combat.Graph().Query<WeaponVfxActor>();
            check(blocked && second && bullets.size() == 2 && weapon.pistolHand == -hand
                      && bullets[1]->Position().y * firstY < 0
                      && effects.back()->firingHand == -hand,
                  "pistols alternate hands and muzzle effects only on successful shots");
        }
        else
        {
            weapon.StartSwing(target.Position());
            auto effects = combat.Graph().Query<WeaponVfxActor>();
            check(weapon.animationForm == form && !effects.empty() && effects[0]->family == 4,
                  "Mes swing uses its own animation and cross-cut effect");
        }
        hero.AddYokaiExperience(120, services);
        bool cast = weapon.CastSkill(services);
        weapon.Update(.6f, services);
        check(cast && hero.Companion().skillCooldown > 0
                  && (form == YokaiForm::Soryeong
                          ? combat.Graph().Query<ProjectileActor>().size() == 11
                          : target.health < 500),
              "new yokai level-three skill deals damage with an independent cooldown");
        hero.SelectYokai(YokaiForm::Sword);
        weapon.Update(.01f, services);
        check(weapon.skillTime < 0 && hero.Companion().level == 1,
              "switching from new yokai cancels its skill without sharing growth");
    }
    {
        PlayerActor hero;
        hero.weapon = true;
        bool balanced = true;
        for (int level : {1, 10})
        {
            hero.level = level;
            hero.weaponRank = level == 1 ? 0 : 8;
            for (auto& growth : hero.yokaiGrowth)
            {
                growth.level = level;
            }
            hero.yokai = YokaiForm::Ranged;
            float rifleDamage = hero.Damage(), rifleInterval = hero.Cooldown();
            hero.yokai = YokaiForm::Soryeong;
            balanced &= hero.Damage() < rifleDamage && hero.Cooldown() < rifleInterval;
            balanced &= hero.Damage() / hero.Cooldown() < rifleDamage / rifleInterval;
            hero.yokai = YokaiForm::Claw;
            float clawDamage = hero.StrikeDamage(), clawInterval = hero.StrikeCooldown();
            hero.yokai = YokaiForm::Mes;
            balanced &= hero.StrikeDamage() == clawDamage && hero.StrikeCooldown() == clawInterval;
            hero.yokai = YokaiForm::Sword;
            balanced &= hero.StrikeDamage() > clawDamage && hero.StrikeCooldown() > clawInterval;
        }
        check(balanced, "weapon damage and speed roles remain distinct at base and maximum growth");
    }
    for (auto form : {YokaiForm::Ranged, YokaiForm::Claw})
    {
        LevelOne combat;
        auto services = combat.Context(open);
        combat.Player().SelectYokai(form);
        combat.Player().AddYokaiExperience(120, services);
        combat.Player().weapon = true;
        auto& target = combat.SpawnEnemy({40, 0});
        target.health = target.maximumHealth = 200;
        combat.Weapon().CastSkill(services);
        combat.Weapon().Update(.6f, services);
        check(form == YokaiForm::Ranged ? combat.Graph().Query<ProjectileActor>().size() == 5
                                        : target.health == 134,
              form == YokaiForm::Ranged ? "ranged skill launches five real projectiles"
                                        : "claw skill resolves three separate strikes");
    }
    a.spawnTimer_ = 999;
    auto& enemy = a.SpawnEnemy({150, 0});
    enemy.speed = 0;
    enemy.health = enemy.maximumHealth = 200;
    ActorId enemyId = enemy.Id();
    auto context = a.Context(open);
    check(a.Weapon().Shoot(context), "auto aim acquires a visible enemy");
    check(!a.Weapon().Shoot(context), "projectile cooldown cannot be bypassed");
    for (int i = 0; i < 30; ++i)
    {
        a.Update(.02f, open);
    }
    check(a.Graph().Get<EnemyActor>(enemyId)->health < 200, "ranged projectile deals damage");
    enemy.SetPosition({a.Range() + 1, 0});
    a.Weapon().shotTimer_ = 0;
    check(!a.Weapon().Shoot(context), "auto aim respects range");
    enemy.SetPosition({150, 0});
    auto wallContext = a.Context(wall);
    check(!a.Weapon().Shoot(wallContext), "auto aim cannot see through a wall");
    float damage = a.Damage(), cooldown = a.Cooldown(), health = a.MaximumHealth();
    a.Player().AddExperience(200, context);
    check(a.Player().level > 1 && a.Damage() > damage && a.Cooldown() < cooldown
              && a.MaximumHealth() > health,
          "XP improves damage cooldown and max health");
    a.Player().health = 10;
    a.Player().Collect(LootKind::Heal, 12, context);
    check(a.Player().health == 45, "healing drop restores health");
    a.Player().Collect(LootKind::Upgrade, 12, context);
    check(a.Player().weaponRank == 1, "upgrade drop improves weapon rank");
    a.Player().Collect(LootKind::Magnet, 12, context);
    check(a.Player().PickupRange() == 440, "magnet pickup extends collection range");
    context.Drop({220, 0}, LootKind::SoulStone, 12);
    int picked = a.pickups;
    for (int i = 0; i < 40; ++i)
    {
        a.Update(.02f, open);
    }
    check(a.pickups > picked && a.Loot().empty(), "magnetic attraction collects soul stones");
    auto& blockedLoot = wallContext.Drop({150, 0}, LootKind::Upgrade);
    ActorId lootId = blockedLoot.Id();
    for (int i = 0; i < 50; ++i)
    {
        a.Update(.02f, wall);
    }
    check(a.Graph().Get<LootActor>(lootId) && blockedLoot.Position().x == 150,
          "loot cannot pass through walls");

    LevelOne drops;
    auto dropContext = drops.Context(open);
    for (int i = 0; i < 3; ++i)
    {
        auto& victim = drops.SpawnEnemy({150, 0});
        victim.TakeDamage(1000, dropContext);
    }
    bool kinds[4] = {};
    for (auto* item : drops.Loot())
    {
        kinds[int(item->kind)] = true;
    }
    check(kinds[0] && kinds[1] && kinds[2] && kinds[3], "all four drop types are obtainable");
    check(drops.Enemies().empty() && drops.kills == 3,
          "dead actors immediately leave gameplay queries");
    drops.Graph().CollectDestroyed();

    LevelOne boss;
    boss.state = RunState::BossReady;
    boss.Portal().SetPosition({200, 0});
    boss.Interact(open);
    check(boss.state == RunState::BossReady, "boss summon requires proximity");
    boss.Portal().SetPosition({70, 0});
    boss.Interact(open);
    check(boss.state == RunState::BossFight && boss.Enemies().size() == 1
              && boss.Enemies()[0]->boss,
          "boss encounter starts once");
    boss.Enemies()[0]->speed = 0;
    boss.Enemies()[0]->attackTimer = 999;
    boss.Player().level = 10;
    boss.Player().weaponRank = 8;
    boss.Player().weapon = true;
    for (int i = 0; i < 1500 && boss.state == RunState::BossFight; ++i)
    {
        boss.Update(.02f, open);
    }
    check(boss.state == RunState::Won && boss.Enemies().empty(),
          "boss can be defeated through normal projectiles");

    LevelOne death;
    auto deathContext = death.Context(open);
    death.Player().DamagePlayer(200, deathContext);
    death.Update(.05f, open);
    check(death.state == RunState::Lost && death.Player().health == 0 && death.Enemies().empty(),
          "death stops encounter simulation");
    LevelOne cap;
    auto capContext = cap.Context(open);
    cap.Player().AddExperience(999999, capContext);
    for (int i = 0; i < 20; ++i)
    {
        cap.Player().Collect(LootKind::Upgrade, 12, capContext);
    }
    check(cap.Player().level == 10 && cap.Player().weaponRank == 8 && cap.Cooldown() >= .24f,
          "progression has safe caps");
    LevelOne unlock;
    unlock.kills = 12;
    unlock.Player().level = 3;
    unlock.Player().weaponRank = 1;
    unlock.pickups = 4;
    unlock.Update(.02f, open);
    check(unlock.state == RunState::BossReady && unlock.Portal().visible,
          "farming objectives unlock boss portal");
    LevelOne projectile;
    projectile.spawnTimer_ = 999;
    projectile.Graph().Spawn<ProjectileActor>(NoActor, FarmPoint{560, 0}, 100.f, 14.f);
    for (int i = 0; i < 30; ++i)
    {
        projectile.Update(.02f, open);
    }
    check(projectile.Bullets().empty(), "projectile expires at maximum travel distance");
    projectile.Graph().Spawn<ProjectileActor>(NoActor, FarmPoint{560, 0}, 320.f, 14.f);
    for (int i = 0; i < 10; ++i)
    {
        projectile.Update(.02f, wall);
    }
    check(projectile.Bullets().empty(), "in-flight projectiles collide with walls");
    LevelOne immunity;
    auto immunityContext = immunity.Context(open);
    immunity.Player().DamagePlayer(9, immunityContext);
    immunity.Player().DamagePlayer(9, immunityContext);
    check(immunity.Player().health == 91, "hit immunity prevents stacked contact damage");

    LevelOne warning;
    warning.spawnTimer_ = 999;
    auto& guard = warning.SpawnEnemy({150, 0}, true);
    guard.speed = 0;
    guard.attackTimer = 0;
    warning.Update(.02f, open);
    auto warnings = warning.Graph().Query<TelegraphActor>();
    check(warnings.size() == 1 && warnings[0]->Parent() == guard.Id(),
          "boss owns its telegraph child");
    warning.Shift(40, 10);
    warnings = warning.Graph().Query<TelegraphActor>();
    check(warnings.size() == 1 && warnings[0]->Position().x == -40
              && warnings[0]->Position().y == -10,
          "world rebasing shifts hierarchy exactly once and keeps telegraph anchored");
    guard.Destroy();
    warning.Graph().CollectDestroyed();
    check(warning.Graph().Query<TelegraphActor>().empty(),
          "boss destruction removes its telegraph");
    LevelOne disabled;
    disabled.spawnTimer_ = 999;
    disabled.Player().weapon = true;
    auto& visibleEnemy = disabled.SpawnEnemy({150, 0});
    visibleEnemy.speed = 0;
    disabled.Weapon().enabled = false;
    disabled.Update(.05f, open);
    check(disabled.Bullets().empty(), "disabled weapon actor stops automatic fire");
    disabled.Weapon().enabled = true;
    disabled.Update(.05f, open);
    check(!disabled.Bullets().empty(), "re-enabled weapon actor resumes automatic fire");
    LevelOne lifetime;
    auto temporaryContext = lifetime.Context(
        [](float, float, float)
        {
            return true;
        });
    check(temporaryContext.walkable(0, 0, 1),
          "gameplay context owns temporary collision callbacks");
    return ok;
}
