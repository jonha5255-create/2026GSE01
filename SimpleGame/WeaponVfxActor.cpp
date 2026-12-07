#include "stdafx.h"
#include "WeaponVfxActor.h"
#include "ActorRenderContext.h"
#include "GameplayActors.h"
#include "SceneGraph.h"
#include "RenderDiagnostics.h"
#include <algorithm>
#include <iostream>

WeaponVfxActor::WeaponVfxActor(int effect, int family, float duration, float rate)
    : Actor("WeaponVFX"), effectIndex(effect), family(family), duration(duration), rate(rate)
{
    layer = RenderLayer::Effect;
}

WeaponVfxActor* WeaponVfxActor::Spawn(SceneGraph& scene,
                                      int family,
                                      Art::WeaponEffectKind kind,
                                      FarmPoint position,
                                      FarmPoint direction,
                                      ActorId owner,
                                      int evolution,
                                      float delay,
                                      float rate)
{
    try
    {
        if (owner != NoActor)
        {
            auto* player = scene.Get<PlayerActor>(owner);
            if (!player || !player->weapon || player->health <= 0 || int(player->yokai) != family)
            {
                return nullptr;
            }
        }
        const auto& effect = Art::YokaiAssets::Shared().Effect(family, kind);
        if (kind == Art::WeaponEffectKind::Basic)
        {
            // Keep rapid attacks crisp instead of layering half-second trails on every hit.
            float lifetime = family == 0 ? .28f : family == 3 ? .10f : family == 4 ? .16f : .14f;
            rate = (effect.duration - effect.onset) / lifetime;
        }
        if (kind == Art::WeaponEffectKind::Skill && delay < 0)
        {
            rate = family == 2 ? (4.f / 30) / .14f : 1;
            delay = .25f - effect.onset / rate;
        }
        auto active = scene.Query<WeaponVfxActor>();
        if (active.size() >= 64)
        {
            active.front()->Destroy();
        }
        auto& actor =
            scene.Spawn<WeaponVfxActor>(NoActor, effect.index, family, effect.duration, rate);
        actor.SetPosition(position);
        actor.direction = Unit(direction);
        actor.owner = owner;
        actor.onset = effect.onset;
        actor.evolution = std::clamp(evolution, 0, 3);
        actor.elapsed =
            kind == Art::WeaponEffectKind::Skill ? -delay * rate : effect.onset - delay * rate;
        actor.released = actor.elapsed >= actor.onset;
        RenderDiagnostics::Get().Event("weapon_vfx_spawn",
                                       effect.id + "; owner=" + std::to_string(owner)
                                           + "; delay=" + std::to_string(delay)
                                           + "; playback_rate=" + std::to_string(rate)
                                           + "; visible_seconds="
                                           + std::to_string((effect.duration - effect.onset) / rate));
        return &actor;
    }
    catch (const std::exception& error)
    {
        static bool reported = false;
        if (!reported)
        {
            std::cerr << "[VFX] " << error.what() << '\n';
            RenderDiagnostics::Get().Event("weapon_vfx_error", error.what());
            reported = true;
        }
        return nullptr;
    }
}

void WeaponVfxActor::Update(float dt, ActorUpdateContext&)
{
    auto* player = owner ? Scene().Get<PlayerActor>(owner) : nullptr;
    if (player && !released)
    {
        SetPosition(player->Position());
    }
    elapsed += std::max(0.f, dt) * rate;
    released |= elapsed >= onset;
    if (elapsed >= duration
        || (owner
            && (!player || !player->weapon || player->health <= 0 || int(player->yokai) != family)))
    {
        Destroy();
    }
}

float WeaponVfxActor::Opacity() const
{
    float age = (elapsed - onset) / rate;
    float remaining = (duration - elapsed) / rate;
    float fade = std::clamp(age / .025f, 0.f, 1.f)
                 * std::clamp(remaining / .06f, 0.f, 1.f);
    return fade * fade * (3 - 2 * fade);
}

void WeaponVfxActor::Render(ActorRenderContext& renderer) const
{
    if (owner)
    {
        auto* player = Scene().Get<PlayerActor>(owner);
        if (!player || !player->weapon || player->health <= 0 || int(player->yokai) != family)
        {
            return;
        }
    }
    if (elapsed >= 0)
    {
        renderer.Draw(*this);
    }
}
