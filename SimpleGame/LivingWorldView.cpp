#include "stdafx.h"
#include "WorldArt.h"
#include "PrototypeWorld.h"
#include <algorithm>

namespace
{
    // Clip map polygons on the CPU so the minimap remains in the existing UI batch.
    void MapQuad(PrototypeRenderer& r,
                 Point a,
                 Point b,
                 Point c,
                 Point d,
                 float left,
                 float top,
                 float right,
                 float bottom,
                 Ink ink)
    {
        Point polygon[12] = {a, b, c, d}, output[12];
        int count = 4;
        for (int edge = 0; edge < 4 && count; ++edge)
        {
            auto distance = [&](Point p)
            {
                return edge == 0   ? p.x - left
                       : edge == 1 ? right - p.x
                       : edge == 2 ? p.y - top
                                   : bottom - p.y;
            };
            int nextCount = 0;
            Point previous = polygon[count - 1];
            float previousDistance = distance(previous);
            for (int i = 0; i < count; ++i)
            {
                Point current = polygon[i];
                float currentDistance = distance(current);
                if ((previousDistance >= 0) != (currentDistance >= 0))
                {
                    float t = previousDistance / (previousDistance - currentDistance);
                    output[nextCount++] = {previous.x + (current.x - previous.x) * t,
                                           previous.y + (current.y - previous.y) * t};
                }
                if (currentDistance >= 0)
                {
                    output[nextCount++] = current;
                }
                previous = current;
                previousDistance = currentDistance;
            }
            count = nextCount;
            std::copy(output, output + count, polygon);
        }
        for (int i = 1; i + 1 < count; ++i)
        {
            r.Triangle(polygon[0], polygon[i], polygon[i + 1], ink);
        }
    }

    Ink RoleColor(NpcJob job)
    {
        switch (job)
        {
        case NpcJob::Hunter:
            return Color(113, 199, 163);
        case NpcJob::Raider:
            return Color(234, 103, 117);
        case NpcJob::Merchant:
            return Color(244, 195, 106);
        case NpcJob::Seeker:
            return Color(174, 142, 243);
        case NpcJob::Guard:
            return Color(111, 182, 243);
        case NpcJob::Recorder:
            return Color(230, 222, 201);
        default:
            return Color(217, 87, 150);
        }
    }
} // namespace

void PrototypeWorld::Draw(const NpcActor& npc)
{
    auto& r = *activeRenderer_;
    Point p = Project(npc.Position().x, npc.Position().y);
    const bool arenaBoss = npc.bossRegion >= 0;
    auto bounds = arenaBoss && art_ ? art_->BossScreenBounds(npc.bossRegion) : Point{};
    if (p.x < -120 - bounds.x * zoom_ || p.x > r.Width() + 120 + bounds.x * zoom_
        || p.y < -120 || p.y > r.Height() + 140 + bounds.y * zoom_)
    {
        return;
    }
    float z = zoom_ * (npc.storyGuardian || npc.fieldBoss ? 1.6f : 1.f);
    Ink color = RoleColor(npc.job);
    if (npc.fieldBoss)
    {
        color = Color(246, 132, 78);
        r.Ellipse(p, 30 * zoom_, 12 * zoom_, Color(206, 78, 37, .45f));
    }
    r.Ellipse(p, 14 * z, 5 * z, Color(0, 0, 0, .65f));
    if (art_)
    {
        const auto& sim = level_.society;
        float hurt = arenaBoss && !sim.arenaTrial.active && !sim.arenaPlayerHit
                             && sim.arenaHitTime > .13f
                         ? .37f - sim.arenaHitTime : -1.f;
        art_->Npc(r, npc, p, z, time_, hurt);
    }
    if (npc.health <= 0)
    {
        if (!art_)
        {
            r.Line({p.x - 12 * z, p.y - 5 * z}, {p.x + 12 * z, p.y - 5 * z}, 7 * z, color);
        }
        if (npc.bossRegion >= 0)
        {
            return;
        }
        r.Text(p.x - 24 * z,
               p.y - 24 * z,
               "회복 " + std::to_string(int(npc.recovery)),
               color,
               .48f * z);
        return;
    }
    if (!art_)
    {
        if (npc.job == NpcJob::Wraith)
        {
            float windup = npc.AttackWindup();
            auto ease = [](float value)
            {
                float t = std::max(0.f, std::min(1.f, value));
                return t * t * (3 - 2 * t);
            };
            float phase = npc.attackTime / windup;
            float progress = npc.attackTime < 0 ? 0
                             : phase < .65f     ? -.2f * ease(phase / .65f)
                             : phase < 1        ? -.2f + 1.2f * ease((phase - .65f) / .35f)
                                                : 1 - ease((npc.attackTime - windup) / .4f);
            auto heading = npc.attackTime >= 0 ? npc.attackDirection : npc.moveFacing;
            Point origin = Project(0, 0), direction = Project(heading.x * 12, heading.y * 12);
            p.x += (direction.x - origin.x) * progress;
            p.y += (direction.y - origin.y) * progress;
            float walk = npc.attackTime < 0 ? npc.moveBlend : 0.f;
            float bob = (npc.monsterForm == 0 ? std::sin(time_ * 2 + float(npc.Id())) * 1.8f
                                              : -.7f * std::abs(std::sin(npc.gaitPhase)) * walk)
                        * z;
            auto at = [&](float x, float y)
            {
                return Point{p.x + x * z, p.y + y * z + bob};
            };
            Ink hide = Color(62, 29, 61), bone = Color(190, 164, 181);
            auto limb = [&](Point a, Point joint, Point b, float width, Ink ink)
            {
                r.Line(a, joint, (width + 1.5f) * z, Color(23, 27, 29));
                r.Line(joint, b, (width + .5f) * z, Color(23, 27, 29));
                r.Line(a, joint, width * z, ink);
                r.Line(joint, b, std::max(1.f, width - 1) * z, ink);
                r.Ellipse(joint, width * .5f * z, width * .5f * z, ink);
            };
            if (npc.monsterForm == 1)
            {
                Ink fur = Color(105, 48, 38);
                for (int leg = 0; leg < 4; ++leg)
                {
                    float x = leg < 2 ? -16.f : 15.f;
                    float cycle = npc.gaitPhase + (leg == 0 || leg == 3 ? 0.f : 3.14159f);
                    float stride = std::sin(cycle) * 7 * walk;
                    float lift = std::max(0.f, std::cos(cycle)) * 5 * walk;
                    limb(at(x, -22),
                         at(x - stride * .5f, -12),
                         at(x + stride, -2 - lift),
                         4,
                         leg % 2 ? fur : Color(59, 35, 32));
                    r.Ellipse(at(x + stride + 2, -2 - lift), 5 * z, 2.4f * z, bone);
                }
                r.Ellipse(at(0, -24), 25 * z, 13 * z, Color(43, 29, 28));
                r.Ellipse(at(0, -25), 23 * z, 11 * z, fur);
                r.Ellipse(at(-5, -29), 15 * z, 5 * z, Color(133, 68, 49));
                float facing = direction.x >= origin.x ? 1.f : -1.f;
                r.Ellipse(at(facing * 23, -28), 13 * z, 10 * z, fur);
                r.Ellipse(at(facing * 31, -26), 9 * z, 5 * z, Color(161, 120, 83));
                r.Ellipse(at(facing * 38, -27), 3 * z, 3 * z, Color(27, 27, 28));
                r.Triangle(at(facing * 16, -33), at(facing * 19, -48), at(facing * 26, -34), bone);
                r.Line(at(facing * 23, -24),
                       at(facing * 38, -24 + std::abs(progress) * 5),
                       4 * z,
                       bone);
                r.Ellipse(at(facing * 26, -31), 3 * z, 2 * z, Emissive(Color(255, 170, 51), 2));
                limb(at(-facing * 20, -24),
                     at(-facing * 29, -29),
                     at(-facing * 37, -32 + std::sin(time_ * 3) * 3),
                     4,
                     fur);
            }
            else if (npc.monsterForm == 2)
            {
                Ink stone = Color(83, 102, 89);
                r.Quad(at(-23, -47), at(21, -49), at(18, -13), at(-18, -13), stone);
                r.Quad(at(-23, -47), at(-8, -52), at(4, -28), at(-18, -13), Color(104, 122, 102));
                r.Quad(at(4, -47), at(21, -49), at(18, -13), at(4, -20), Color(51, 71, 64));
                r.Ellipse(at(0, -56), 12 * z, 11 * z, Color(48, 64, 57));
                r.Quad(at(-9, -65), at(8, -65), at(11, -51), at(-10, -48), Color(121, 135, 109));
                for (int side = -1; side <= 1; side += 2)
                {
                    float stride = std::sin(npc.gaitPhase + (side < 0 ? 3.14159f : 0)) * 5 * walk;
                    limb(at(side * 12.f, -18),
                         at(side * 14.f + stride * .5f, -10),
                         at(side * 16.f + stride, -1),
                         10,
                         stone);
                    r.Ellipse(at(side * 16.f + stride, -1), 8 * z, 4 * z, Color(110, 120, 101));
                    float lift = npc.attackTime < 0 ? -stride
                                 : phase < .65f     ? -22 * ease(phase / .65f)
                                 : phase < 1        ? -22 + 34 * ease((phase - .65f) / .35f)
                                                    : 12 * progress;
                    limb(at(side * 22.f, -43),
                         at(side * 29.f, -34 + lift * .5f),
                         at(side * 32.f, -24 + lift),
                         11,
                         stone);
                    r.Ellipse(at(side * 32.f, -24 + lift), 9 * z, 10 * z, Color(130, 133, 106));
                }
                r.Line(at(-7, -55), at(7, -55), 3 * z, Emissive(Color(147, 233, 92), 2));
                r.Line(at(0, -45), at(-7, -28), 2 * z, Color(34, 49, 42));
            }
            else
            {
                r.Glow(at(0, -25), 25 * z, Color(163, 43, 110, .3f));
                r.Quad(at(-15, -39), at(13, -42), at(10, -17), at(-12, -15), hide);
                r.Quad(at(-15, -39), at(-4, -44), at(0, -18), at(-12, -15), Color(93, 48, 83));
                r.Quad(at(3, -40), at(13, -42), at(10, -17), at(2, -22), Color(38, 26, 45));
                for (int i = 0; i < 4; ++i)
                {
                    float x = -13 + i * 7.f;
                    r.Triangle(at(x, -23), at(x + 8, -23), at(x + 3, -5 - (i % 2) * 5.f), hide);
                }
                r.Ellipse(at(0, -45), 10 * z, 11 * z, Color(39, 23, 42));
                for (int side = -1; side <= 1; side += 2)
                {
                    r.Triangle(
                        at(side * 6.f, -50), at(side * 16.f, -62), at(side * 11.f, -42), bone);
                    limb(at(side * 13.f, -35),
                         at(side * 24.f, -26 - progress * 5),
                         at(side * 25.f, -10),
                         5,
                         hide);
                    for (int finger = 0; finger < 3; ++finger)
                    {
                        r.Line(at(side * (22.f + finger * 3), -12),
                               at(side * (23.f + finger * 4), -3 + finger * 2.f),
                               1.5f * z,
                               bone);
                    }
                    r.Line(at(side * 2.f, -46),
                           at(side * 7.f, -48),
                           2 * z,
                           Emissive(Color(255, 81, 136), 2));
                }
                r.Line(at(-4, -39), at(4, -39), 2 * z, Color(191, 75, 110));
                r.Quad(at(0, -34),
                       at(4, -28),
                       at(0, -20),
                       at(-4, -28),
                       Emissive(Color(238, 75, 158), 1.8f));
            }
            if (npc.attackTime >= 0)
            {
                Ink warning =
                    npc.attackTime < windup ? Color(240, 163, 62, .7f) : Color(255, 88, 57, .8f);
                r.Ellipse(
                    p, (npc.monsterForm == 2 ? 37 : 25) * z, 10 * z, Color(210, 83, 41, .15f));
                if (npc.attackTime < windup)
                {
                    r.Text(p.x - 10 * z, p.y - 80 * z, "!", warning, 1.2f * z);
                }
                else
                {
                    r.Line(
                        at(-22, -29), at(26, npc.monsterForm == 2 ? 0.f : -16.f), 3 * z, warning);
                    r.Line(
                        at(-15, -34), at(30, npc.monsterForm == 2 ? 2.f : -21.f), 2 * z, warning);
                }
            }
        }
        else
        {
            float gait = std::sin(npc.gaitPhase) * 3 * z * npc.moveBlend;
            r.Line(
                {p.x - 4 * z, p.y - 12 * z}, {p.x - 6 * z + gait, p.y}, 4 * z, Color(27, 34, 43));
            r.Line(
                {p.x + 4 * z, p.y - 12 * z}, {p.x + 6 * z - gait, p.y}, 4 * z, Color(27, 34, 43));
            r.Quad({p.x - 9 * z, p.y - 34 * z},
                   {p.x + 9 * z, p.y - 34 * z},
                   {p.x + 11 * z, p.y - 10 * z},
                   {p.x - 11 * z, p.y - 10 * z},
                   color);
            r.Quad({p.x + 3 * z, p.y - 34 * z},
                   {p.x + 9 * z, p.y - 34 * z},
                   {p.x + 11 * z, p.y - 10 * z},
                   {p.x + 4 * z, p.y - 12 * z},
                   Color(29, 40, 48, .42f));
            r.Triangle({p.x - 6 * z, p.y - 35 * z},
                       {p.x, p.y - 25 * z},
                       {p.x + 6 * z, p.y - 35 * z},
                       Color(201, 200, 180));
            r.Ellipse({p.x - 6 * z + gait, p.y}, 4.5f * z, 2.5f * z, Color(20, 27, 32));
            r.Ellipse({p.x + 6 * z - gait, p.y}, 4.5f * z, 2.5f * z, Color(20, 27, 32));
            r.Ellipse({p.x, p.y - 42 * z},
                      7 * z,
                      9 * z,
                      npc.job == NpcJob::Wraith ? Color(69, 29, 59) : Color(211, 184, 165));
            r.Rect(p.x - 8 * z, p.y - 50 * z, 16 * z, 5 * z, Color(26, 29, 38));
            r.Ellipse({p.x - 1 * z, p.y - 48 * z}, 7 * z, 4.5f * z, Color(31, 35, 43));
            r.Line({p.x + 5 * z, p.y - 43 * z},
                   {p.x + 3 * z, p.y - 36 * z},
                   1.5f * z,
                   Color(169, 137, 118));
            if (npc.job == NpcJob::Hunter || npc.job == NpcJob::Guard || npc.job == NpcJob::Raider)
            {
                r.Line({p.x + 11 * z, p.y - 30 * z},
                       {p.x + 22 * z, p.y - 48 * z},
                       3 * z,
                       Emissive(color, 1.5f));
            }
            if (npc.job == NpcJob::Merchant)
            {
                r.Rect(p.x - 16 * z, p.y - 23 * z, 9 * z, 12 * z, Color(128, 91, 52));
            }
            // Human faces, sleeves, belts and occupation-specific equipment remain non-emissive.
            r.Line({p.x - 10 * z, p.y - 31 * z}, {p.x - 13 * z, p.y - 18 * z}, 4 * z, color);
            r.Line({p.x + 10 * z, p.y - 31 * z}, {p.x + 13 * z, p.y - 18 * z}, 4 * z, color);
            r.Ellipse({p.x - 13 * z, p.y - 17 * z}, 2.5f * z, 3 * z, Color(211, 184, 165));
            r.Ellipse({p.x + 13 * z, p.y - 17 * z}, 2.5f * z, 3 * z, Color(211, 184, 165));
            r.Rect(p.x - 9 * z, p.y - 16 * z, 18 * z, 3 * z, Color(49, 39, 35));
            r.Rect(p.x - 2 * z, p.y - 16 * z, 4 * z, 3 * z, Color(199, 171, 113));
            r.Line({p.x, p.y - 32 * z}, {p.x, p.y - 18 * z}, 1 * z, Color(44, 51, 58));
            r.Rect(p.x - 4 * z, p.y - 44 * z, 2 * z, 2 * z, Color(39, 32, 36));
            r.Rect(p.x + 2 * z, p.y - 44 * z, 2 * z, 2 * z, Color(39, 32, 36));
            if (npc.job == NpcJob::Hunter)
            {
                r.Line({p.x - 7 * z, p.y - 33 * z},
                       {p.x + 7 * z, p.y - 17 * z},
                       3 * z,
                       Color(106, 75, 48));
                r.Rect(p.x - 15 * z, p.y - 35 * z, 6 * z, 16 * z, Color(58, 78, 63));
            }
            else if (npc.job == NpcJob::Guard)
            {
                r.Rect(p.x - 9 * z, p.y - 52 * z, 18 * z, 6 * z, Color(53, 77, 102));
                r.Quad({p.x - 17 * z, p.y - 30 * z},
                       {p.x - 8 * z, p.y - 29 * z},
                       {p.x - 8 * z, p.y - 15 * z},
                       {p.x - 15 * z, p.y - 11 * z},
                       Color(91, 114, 137));
            }
            else if (npc.job == NpcJob::Raider)
            {
                r.Rect(p.x - 7 * z, p.y - 41 * z, 14 * z, 6 * z, Color(66, 29, 36));
                r.Line({p.x - 8 * z, p.y - 35 * z},
                       {p.x + 7 * z, p.y - 17 * z},
                       3 * z,
                       Color(43, 29, 33));
            }
            else if (npc.job == NpcJob::Merchant)
            {
                r.Rect(p.x - 11 * z, p.y - 49 * z, 22 * z, 3 * z, Color(113, 79, 48));
                r.Rect(p.x - 5 * z, p.y - 28 * z, 10 * z, 14 * z, Color(220, 206, 169));
            }
            else
            {
                r.Line({p.x - 6 * z, p.y - 34 * z},
                       {p.x - 6 * z, p.y - 14 * z},
                       4 * z,
                       Color(213, 208, 185));
                r.Rect(p.x + 9 * z, p.y - 25 * z, 8 * z, 11 * z, Color(78, 57, 84));
                r.Rect(p.x + 11 * z, p.y - 23 * z, 4 * z, 7 * z, Color(213, 208, 185));
            }
        }
    }
    if (arenaBoss && overworld_)
    {
        return;
    }
    const float barY = p.y - (arenaBoss && art_ ? bounds.y * zoom_
                              : (npc.job == NpcJob::Wraith ? 64 : 54) * z);
    r.Text(p.x - 25 * z,
           arenaBoss && art_ ? barY - 20 * z : p.y - 84 * z,
           (npc.courier                            ? "[전령] "
            : npc.migrating && npc.travelTown >= 0 ? "[이사 중] "
            : npc.bossRegion >= 0                  ? "[스토리 보스] "
            : npc.fieldBoss                        ? "[중간 보스] "
            : npc.job == NpcJob::Wraith            ? "[괴물] "
                                                   : "[주민] ")
               + npc.Name(),
           color,
           .55f * z);
    r.Text(p.x - 25 * z,
           arenaBoss && art_ ? barY - 4 * z : p.y - 68 * z,
           npc.travelTown >= 0 ? (npc.migrating      ? "이사 이동 중"
                                  : npc.letter.known ? "편지 운반 중"
                                                     : "마을로 귀환 중")
                               : LivingWorld::ActionName(npc.action),
           Color(205, 214, 220),
           .43f * z);
    r.Rect(p.x - 17 * z, barY, 34 * z, 3 * z, Color(31, 31, 42));
    r.Rect(p.x - 17 * z, barY, 34 * z * npc.health / npc.maximumHealth, 3 * z, color);
    if (npc.job == NpcJob::Merchant && Length(npc.Position()) < 72)
    {
        r.Text(p.x - 22 * z, p.y + 10 * z, "E 상점", Color(244, 219, 147), .58f * z);
    }
}

void PrototypeWorld::Draw(const TownSiteActor& site)
{
    auto& r = *activeRenderer_;
    Point p = Project(site.Position().x, site.Position().y);
    if (p.x < -180 || p.x > r.Width() + 180 || p.y < -150 || p.y > r.Height() + 160)
    {
        return;
    }
    float z = zoom_;
    if (site.site == TownSite::VillagePortal)
    {
        auto cyan = Color(112, 235, 255);
        Ring(r, site.Position().x, site.Position().y, 34, Color(112, 235, 255, .75f), 2.5f);
        r.Glow({p.x, p.y - 24 * z}, 48 * z, Color(107, 202, 255, .65f));
        for (int i = 0; i < 28; ++i)
        {
            float a = i * 6.2831853f / 28, b = (i + 1) * 6.2831853f / 28;
            r.Line({p.x + std::cos(a) * 22 * z, p.y - 30 * z + std::sin(a) * 33 * z},
                   {p.x + std::cos(b) * 22 * z, p.y - 30 * z + std::sin(b) * 33 * z},
                   3 * z, cyan);
        }
        r.Text(p.x - 45 * z, p.y - 78 * z, "마을 이동 포탈", cyan, .65f * z);
        r.Text(p.x - 33 * z, p.y + 12 * z, "E 목적지 선택", Color(234, 247, 255), .57f * z);
        return;
    }
    Ink ink = site.site == TownSite::Shrine   ? Color(179, 118, 231)
              : site.site == TownSite::Clinic ? Color(114, 223, 171)
                                              : Color(235, 185, 107);
    r.Ellipse(p, 30 * z, 12 * z, Color(28, 42, 45));
    r.Glow({p.x, p.y - 18 * z}, 45 * z, ink);
    // Outdoor interaction marker, never a separate interactive house or interior.
    r.Line({p.x, p.y}, {p.x, p.y - 30 * z}, 3 * z, ink);
    r.Ellipse({p.x, p.y - 30 * z}, 8 * z, 8 * z, ink);
    r.Line({p.x - 11 * z, p.y - 18 * z}, {p.x + 11 * z, p.y - 18 * z}, 2 * z, ink);
    if (site.site == TownSite::Clinic)
    {
        r.Line({p.x, p.y - 26 * z}, {p.x, p.y - 10 * z}, 3 * z, ink);
    }
    if (site.site == TownSite::Relay || site.site == TownSite::Signal)
    {
        r.Line({p.x, p.y - 32 * z}, {p.x, p.y - 82 * z}, 4 * z, Color(146, 163, 166));
        r.Line({p.x - 17 * z, p.y - 68 * z}, {p.x + 17 * z, p.y - 68 * z}, 3 * z, ink);
        r.Ellipse({p.x, p.y - 82 * z}, 4 * z, 4 * z, Emissive(ink, 2));
        r.Rect(p.x - 9 * z, p.y - 26 * z, 18 * z, 10 * z, Color(29, 66, 69));
    }
    if (site.site == TownSite::Station)
    {
        for (int side = -1; side <= 1; side += 2)
        {
            r.Line({p.x + side * 32 * z, p.y},
                   {p.x + side * 32 * z, p.y - 86 * z},
                   6 * z,
                   Color(94, 91, 108));
        }
        r.Line({p.x - 36 * z, p.y - 86 * z}, {p.x + 36 * z, p.y - 86 * z}, 8 * z, ink);
        r.Text(p.x - 26 * z, p.y - 80 * z, "지워진 역", ink, .6f * z);
    }
    std::string label = LivingWorld::SiteName(site.site);
    if (site.site == TownSite::StoryWitness || site.site == TownSite::StoryRecord)
    {
        label = level_.society.QuestTarget(level_.Graph()) == site.Id()
                    ? level_.society.Objective() : LivingWorld::SiteName(site.site);
    }
    if (site.bossRegion >= 0)
    {
        const auto& sim = level_.society;
        label = std::string(BossArenas[site.bossRegion].name)
                + (sim.bossRelics & (1u << site.bossRegion) ? " / E 재도전"
                   : sim.story.caseClosed                ? " / E 보스방 진입"
                                                          : " / 잔명 사건 후 개방");
    }
    r.Text(p.x - 40 * z, p.y + 9 * z, label, ink, .62f * z);
    if (site.site == TownSite::Market)
    {
        auto* town = level_.Graph().Get<TownActor>(site.Parent());
        if (town)
        {
            r.Text(p.x - 70 * z, p.y - 58 * z, town->Name(), ink, .58f * z);
        }
    }
    if (Length(site.Position()) < 72)
    {
        r.Text(p.x - 18 * z, p.y + 27 * z, "E 조사", Color(245, 243, 222), .53f * z);
    }
}

void PrototypeWorld::DrawPlayerStatus(PrototypeRenderer& r)
{
    float scale = std::min(1.f, std::min(r.Width() / 1280.f, r.Height() / 800.f));
    float w = r.Width() / scale;
    const auto& hero = level_.Player();
    const auto& sim = level_.society;
    auto white = Color(235, 242, 243), cyan = Color(110, 226, 204);
    auto text = [&](float x, float y, const std::string& value, Ink ink, float size)
    {
        r.Text(x + 1, y + 1, value, Color(0, 0, 0, .8f), size);
        r.Text(x, y, value, ink, size);
    };
    text(24, 12, "윤서진  LV." + std::to_string(hero.level), white, .95f);
    r.Rect(24, 40, 250, 8, Color(55, 30, 40));
    r.Rect(24, 40, 250 * hero.health / hero.MaximumHealth(), 8, Color(235, 105, 128));
    text(290, 34, "체력 " + std::to_string(int(hero.health)) + "/"
                       + std::to_string(int(hero.MaximumHealth())), white, .7f);
    // Base font is 20px: 0.95 -> 0.925 is a half-pixel smaller at the reference size.
    text(24, 59, std::string(hero.YokaiName()) + "  LV." + std::to_string(hero.Companion().level)
                     + (hero.weapon ? "  무기화" : "  동행"), cyan, .925f);
    text(320, 64, "EXP " + std::to_string(hero.Companion().experience) + "/"
                       + std::to_string(hero.YokaiExperienceRequired()), cyan, .65f);
    std::string skill = hero.Companion().level < 3 ? "LV.3 스킬 해금"
                       : hero.Companion().skillCooldown > 0
                           ? "재사용 " + std::to_string(int(std::ceil(hero.Companion().skillCooldown))) + "초"
                           : std::string(hero.SkillName()) + " 준비";
    text(460, 64, skill, Color(239, 205, 144), .65f);
    text(w - 295, 14, std::to_string(sim.gold) + "전 / 잔향석 " + std::to_string(sim.goods),
           Color(239, 205, 144), .75f);
    if (sim.pk || sim.notoriety > 0)
    {
        text(w - 295, 45, "PK 허용 / 수배 " + std::to_string(sim.notoriety), Color(242, 126, 139), .7f);
    }
}

void PrototypeWorld::LivingHud(PrototypeRenderer& r)
{
    const auto& sim = level_.society;
    float scale = std::min(1.f, std::min(r.Width() / 1280.f, r.Height() / 800.f));
    r.SetScale(scale);
    float w = r.Width() / scale, h = r.Height() / scale;
    Ink panel = Color(8, 15, 24, .94f), white = Color(226, 235, 229);
    Ink muted = Color(148, 167, 181), gold = Color(242, 195, 110);
    Ink cyan = Color(104, 227, 196), red = Color(241, 112, 132);
    int village = VillageIndex(player_.cx, player_.cy);
    DrawPlayerStatus(r);

    auto* goal = level_.Graph().Get<Actor>(sim.QuestTarget(level_.Graph()));
    bool complete = sim.story.harinRescued;
    int step = sim.QuestStep();
    int stage = sim.QuestStage();
    const auto progress = sim.ChapterProgress();
    const int current = progress.first, count = progress.second;
    r.Rect(20, 109, 340, 190, panel);
    r.Rect(20, 109, 4, 190, gold);
    r.Text(34, 120, sim.ChapterTitle(), gold, .8f);
    r.Text(34,
           148,
           complete ? "스토리 완료" : "목표 " + std::to_string(current + 1) + " / " + std::to_string(count),
           muted,
           .65f);
    for (int i = 0; i < count; ++i)
    {
        r.Rect(34 + i * 22.f,
               173,
               17,
               4,
               complete || i < current ? cyan
               : i == current          ? gold
                                        : Color(48, 60, 69));
    }
    r.Text(34, 190, sim.Objective(), white, .82f);
    r.Text(34, 222, sim.Hint(level_.Graph()), cyan, .68f);
    r.Text(34, 250, sim.QuestInstruction(), white, .57f);
    r.Text(34,
           273,
           complete            ? "구출 보상 100전 / 경험치 100"
           : sim.CombatQuest() ? "가까이 접근하세요. 주민은 사냥 대상이 아닙니다."
                               : "WASD 이동 / 건물을 피해 도로를 이용하세요.",
           muted,
           .53f);

    r.Rect(20, 314, 340, 77, panel);
    r.Text(34, 323, "마을 소식", cyan, .64f);
    int line = 0;
    for (const auto& event : sim.events)
    {
        if (line >= 2)
        {
            break;
        }
        r.Text(34, 348 + line * 18.f, event, muted, .46f);
        ++line;
    }

    float mx = w - 175, my = 224;
    r.Rect(20, 401, 340, 94, panel);
    int collected = int((sim.bossRelics & 1) != 0) + int((sim.bossRelics & 2) != 0)
                    + int((sim.bossRelics & 4) != 0);
    r.Text(34, 410, "삼역의 유물 / " + std::to_string(collected) + "/3", gold, .7f);
    if (sim.bossRelicReward)
    {
        r.Text(34, 439, "완료: 150전 / 경험치 120 지급", cyan, .58f);
    }
    else if (!sim.story.caseClosed)
    {
        r.Text(34, 439, "잔명 사건 후 각 마을에서 단서를 모으세요.", muted, .58f);
    }
    else
    {
        int next = !(sim.bossRelics & 1) ? 0 : !(sim.bossRelics & 2) ? 1 : 2;
        const char* names[] = {
            "핏빛 제단 / 핏빛 인장", "독안개 분지 / 독안개 심장", "붕괴 석정 / 석정 핵"};
        int cx = BossArenas[next].cx, cy = BossArenas[next].cy;
        double dx = (double(cx) - double(player_.cx)) * 640 + ArenaCenter - player_.x;
        double dy = (double(cy) - double(player_.cy)) * 640 + ArenaGate - player_.y;
        r.Text(34, 435, names[next], white, .58f);
        r.Text(34,
               459,
               std::string(VillageLayouts()[BossArenas[next].village].name)
                   + " / " + std::to_string(int(std::min(999999.0, std::hypot(dx, dy)))) + "m / E 진입",
               cyan,
               .53f);
    }
    float mapLeft = w - 314, mapRight = w - 34, mapTop = 153, mapBottom = 294;
    if (mapExpanded_)
    {
        mapLeft = w * .2f;
        mapRight = w * .85f;
        mapTop = 155;
        mapBottom = h - 185;
        mx = (mapLeft + mapRight) * .5f;
        my = (mapTop + mapBottom) * .5f;
    }
    r.Rect(mapLeft - 14, mapTop - 44, mapRight - mapLeft + 28, mapBottom - mapTop + 81, panel);
    r.Text(mapLeft,
           mapTop - 33,
           std::string(village < 0 ? "마을 밖" : VillageLayouts()[village].name)
               + (mapExpanded_ ? " / M 축소" : " / M 확대"),
           cyan,
           .7f);
    r.Text(mapLeft,
           mapTop - 13,
           "청크 " + std::to_string(player_.cx) + "," + std::to_string(player_.cy),
           muted,
           .46f);
    auto mini = [&](FarmPoint relative)
    {
        float factor = mapExpanded_ ? .22f : 1.f;
        return Point{mx + (relative.x - relative.y) * .12f * factor,
                     my + (relative.x + relative.y) * .06f * factor};
    };
    auto inside = [&](Point p)
    {
        return p.x >= mapLeft + 5 && p.x <= mapRight - 5 && p.y >= mapTop + 5
               && p.y <= mapBottom - 5;
    };
    if (mapExpanded_)
    {
        for (auto* town : level_.Graph().Query<TownActor>())
        {
            for (auto* other : level_.Graph().Query<TownActor>())
            {
                auto a = town->Position(), b = other->Position();
                if (other->Id() <= town->Id() || Length(Minus(a, b)) > 5800)
                {
                    continue;
                }
                MapQuad(r,
                        mini({std::min(a.x, b.x) - 25, std::min(a.y, b.y) - 25}),
                        mini({std::max(a.x, b.x) + 25, std::min(a.y, b.y) - 25}),
                        mini({std::max(a.x, b.x) + 25, std::max(a.y, b.y) + 25}),
                        mini({std::min(a.x, b.x) - 25, std::max(a.y, b.y) + 25}),
                        mapLeft,
                        mapTop,
                        mapRight,
                        mapBottom,
                        Color(106, 111, 101));
            }
        }
        for (auto* town : level_.Graph().Query<TownActor>())
        {
            auto a = town->Position();
            MapQuad(r,
                    mini({a.x - 730, a.y - 730}),
                    mini({a.x + 1190, a.y - 730}),
                    mini({a.x + 1190, a.y + 1190}),
                    mini({a.x - 730, a.y + 1190}),
                    mapLeft,
                    mapTop,
                    mapRight,
                    mapBottom,
                    Color(42, 73, 56));
        }
    }
    for (const auto& entry : chunkActors_)
    {
        auto* chunk = level_.Graph().Get<ChunkActor>(entry.second);
        auto layout = chunks_.find(entry.first);
        if (!chunk || layout == chunks_.end())
        {
            continue;
        }
        auto origin = chunk->Position();
        auto mapRect = [&](float x, float y, float width, float depth, Ink ink)
        {
            MapQuad(r,
                    mini({origin.x + x, origin.y + y}),
                    mini({origin.x + x + width, origin.y + y}),
                    mini({origin.x + x + width, origin.y + y + depth}),
                    mini({origin.x + x, origin.y + y + depth}),
                    mapLeft,
                    mapTop,
                    mapRight,
                    mapBottom,
                    ink);
        };
        const auto& data = layout->second;
        mapRect(0, 0, 640, 640, data.village ? Color(31, 48, 39) : Color(49, 43, 37));
        if (data.bossRegion >= 0)
        {
            const Ink colors[] = {Color(110, 43, 43), Color(48, 86, 49), Color(65, 65, 103)};
            mapRect(140, 140, 360, 360, colors[data.bossRegion]);
        }
        for (size_t i = 0; i < data.plots.size(); ++i)
        {
            const auto& plot = data.plots[i];
            mapRect(plot.x,
                    plot.y,
                    plot.width,
                    plot.depth,
                    data.styles[i] == 2 ? Color(140, 148, 133)
                    : data.village      ? Color(53, 69, 78)
                                        : Color(86, 74, 63));
        }
        for (const auto& road : layout->second.roads)
        {
            if (!data.village && !road.arterial)
            {
                continue;
            }
            mapRect(road.x, road.y, road.width, road.depth, Color(106, 111, 101));
        }
    }
    for (auto* site : level_.Graph().Query<TownSiteActor>())
    {
        Point p = mini(site->Position());
        if (inside(p))
        {
            if (site->site == TownSite::VillagePortal)
            {
                r.Ellipse(p, 5, 5, cyan);
            }
            else
            {
                r.Rect(p.x - 3, p.y - 3, 6, 6, gold);
            }
        }
    }
    for (auto* npc : level_.Graph().Query<NpcActor>())
    {
        Point p = mini(npc->Position());
        if (npc->health > 0 && inside(p))
        {
            r.Ellipse(p,
                      npc->storyGuardian || npc->fieldBoss ? 5.f : 3.f,
                      3,
                      npc->fieldBoss ? gold : RoleColor(npc->job));
        }
    }
    if (goal)
    {
        Point p = mini(goal->Position());
        p.x = std::max(mapLeft + 8, std::min(mapRight - 8, p.x));
        p.y = std::max(mapTop + 12, std::min(mapBottom - 8, p.y));
        r.Triangle({p.x - 5, p.y - 7}, {p.x + 5, p.y - 7}, {p.x, p.y + 1}, gold);
    }
    r.Ellipse({mx, my}, 5, 5, white);
    if (mapExpanded_)
    {
        for (auto* town : level_.Graph().Query<TownActor>())
        {
            auto p = mini(town->Position());
            if (inside(p))
            {
                int residents = 0;
                for (auto* npc : level_.Graph().Query<NpcActor>())
                {
                    residents += npc->Parent() == town->Id() && npc->job != NpcJob::Wraith ? 1 : 0;
                }
                r.Text(p.x - 25,
                       p.y - 18,
                       town->Name() + " " + std::to_string(residents) + "명",
                       gold,
                       .52f);
            }
        }
    }
    r.Line({mx, my - 8}, {mx, my - 4}, 2, cyan);
    r.Text(mapLeft, mapBottom + 11, "흰색: 나 / 청록: 포탈 / 금색: 목표 / 분홍: 괴물", muted, .48f);
    if (goal && !mapExpanded_ && level_.state != RunState::Lost)
    {
        Point world = Project(goal->Position().x, goal->Position().y);
        const auto* targetBoss = dynamic_cast<const NpcActor*>(goal);
        float markerOffset = targetBoss && targetBoss->bossRegion >= 0 ? 12.f : -65.f;
        Point marker{world.x / scale, (world.y + markerOffset * zoom_) / scale};
        Point raw = marker;
        marker.x = std::max(390.f, std::min(w - 350, marker.x));
        marker.y = std::max(125.f, std::min(h - 190, marker.y));
        float dx = raw.x - marker.x, dy = raw.y - marker.y;
        float length = std::sqrt(dx * dx + dy * dy);
        bool edge = length > 1;
        if (edge)
        {
            dx /= length;
            dy /= length;
            r.Triangle({marker.x + dx * 14, marker.y + dy * 14},
                       {marker.x - dx * 7 - dy * 7, marker.y - dy * 7 + dx * 7},
                       {marker.x - dx * 7 + dy * 7, marker.y - dy * 7 - dx * 7},
                       gold);
        }
        else
        {
            r.Triangle({marker.x - 9, marker.y - 12}, {marker.x + 9, marker.y - 12}, marker, gold);
        }
        float labelX = std::max(370.f, std::min(w - 530, marker.x - 50));
        r.Rect(labelX - 6, marker.y + 19, 174, 27, panel);
        // Overlay markers stay visible even when a building covers the target.
        r.Text(labelX,
               marker.y + 24,
               "목표 " + std::to_string(int(Length(goal->Position()))) + "m",
               gold,
               .7f);
        if (!sim.CombatQuest() && sim.QuestStep() != 7 && Length(goal->Position()) < 72)
        {
            r.Rect(w * .5f - 155, h - 190, 310, 33, panel);
            r.Text(w * .5f - 140, h - 183, "[E] 조사 / 대화 — 퀘스트 진행", gold, .78f);
        }
    }
    for (auto* village : level_.Graph().Query<TownActor>())
    {
        if (village->alarmRemaining > 0 && Length(village->Position()) < 2100)
        {
            r.Rect(w * .5f - 210, 110, 420, 62, panel);
            r.Text(w * .5f - 196, 120, village->Name() + " / 몬스터 접근 경보",
                   Color(255, 130, 105), .78f);
            r.Text(w * .5f - 196, 148,
                   village->gateSealed ? "경비가 성문을 봉쇄했습니다. 주민은 마을 안으로!"
                                       : "경비 지원이 필요합니다. 안전한 곳으로 대피하세요!",
                   white, .56f);
            break;
        }
    }
    if (sim.panel)
    {
        auto rows = NpcPanelResidents();
        float left = w - 328, top = 341;
        float height = NpcPanelHeight(rows.size());
        int pages = std::max(1, (int(rows.size()) + NpcPageSize - 1) / NpcPageSize);
        r.Rect(left, top, 308, height, panel);
        std::string title = village < 0 ? "마을 밖" : VillageLayouts()[village].name;
        r.Text(left + 14, top + 12, title + " / NPC " + std::to_string(rows.size()) + "명", cyan, .68f);
        if (rows.empty())
        {
            r.Text(left + 14, top + 53, village < 0 ? "마을에 들어가면 주민을 표시합니다."
                                                  : "현재 마을에 있는 주민이 없습니다.", muted, .60f);
        }
        else
        {
            r.Text(left + 14, top + 42, "주민", muted, .55f);
            r.Text(left + 122, top + 42, "행동", muted, .55f);
            r.Text(left + 184, top + 42, "HP", muted, .55f);
            r.Text(left + 224, top + 42, "자산", muted, .55f);
            r.Text(left + 267, top + 42, "깨달음", muted, .45f);
            for (int row = 0; row < NpcPageSize; ++row)
            {
                size_t index = size_t(npcPage_ * NpcPageSize + row);
                if (index >= rows.size()) break;
                const auto* npc = rows[index];
                std::string name = npc->Name();
                for (const auto& town : VillageLayouts())
                {
                    std::string prefix = std::string(town.name) + " ";
                    if (name.compare(0, prefix.size(), prefix) == 0)
                    {
                        name.erase(0, prefix.size());
                        break;
                    }
                }
                size_t end = 0;
                for (int character = 0; character < 7 && end < name.size(); ++character)
                {
                    unsigned char c = name[end];
                    end += c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
                }
                if (end < name.size()) name = name.substr(0, end) + "...";
                float y = top + 69 + row * 22.f;
                auto color = npc->health > 0 ? white : muted;
                r.Text(left + 14, y, name, color, .54f);
                r.Text(left + 122, y, LivingWorld::ActionName(npc->action), color, .52f);
                r.Text(left + 184, y, std::to_string(int(npc->health)), color, .52f);
                r.Text(left + 224, y, npc->gold >= 10000 ? "1만+" : std::to_string(npc->gold), gold, .52f);
                r.Text(left + 273, y, std::to_string(npc->insight), color, .52f);
            }
            float footer = top + height - 30;
            r.Text(left + 14, footer + 3,
                   std::to_string(npcPage_ + 1) + "/" + std::to_string(pages) + "  PgUp / PgDn", muted, .54f);
            r.Rect(left + 179, footer - 4, 52, 26, Color(32, 48, 61));
            r.Rect(left + 239, footer - 4, 52, 26, Color(32, 48, 61));
            r.Text(left + 188, footer + 3, "이전", npcPage_ > 0 ? cyan : muted, .55f);
            r.Text(left + 248, footer + 3, "다음", npcPage_ + 1 < pages ? cyan : muted, .55f);
        }
    }
    if (level_.state == RunState::Lost)
    {
        r.Rect(w * .5f - 210, h * .45f - 35, 420, 80, panel);
        r.Text(w * .5f - 185, h * .45f - 20, "쓰러졌습니다 / R로 다시 도전", red, 1);
        r.Text(w * .5f - 185, h * .45f + 13, "주민들의 생활은 계속됩니다.", white, .7f);
    }
    r.SetScale(1);
}

void PrototypeWorld::DrawTravelMenu(PrototypeRenderer& r)
{
    float scale = std::min(1.f, zoom_);
    r.SetScale(scale);
    float w = r.Width() / scale, h = r.Height() / scale;
    float left = w * .5f - 310, top = h * .5f - 273;
    r.Rect(0, 0, w, h, Color(3, 9, 17, .78f));
    r.Rect(left, top, 620, 546, Color(13, 25, 38, .99f));
    r.Text(left + 24, top + 22, "마을 이동", Color(143, 232, 255), 1.15f);
    r.Text(left + 24, top + 58, "W/S 선택 · E/Enter 이동 · 1~7 바로 이동 · ESC 닫기",
           Color(204, 221, 234), .62f);
    const auto& villages = VillageLayouts();
    for (int i = 0; i < int(villages.size()); ++i)
    {
        float y = top + 102 + i * 57;
        if (portalDestination_ == i)
        {
            r.Rect(left + 14, y - 7, 592, 52, Color(33, 70, 85));
        }
        std::string name = std::to_string(i + 1) + "  " + villages[i].name;
        if (!level_.society.story.harinRescued && i == level_.society.StoryTargetVillage())
        {
            name += " [스토리 목적지]";
        }
        if (i == portalTown_)
        {
            name += "  (현재 마을)";
        }
        for (const auto& arena : BossArenas)
        {
            if (arena.village == i)
            {
                name += "  / " + std::string(arena.name);
            }
        }
        r.Text(left + 26, y, name, Color(234, 245, 249), .78f);
        r.Text(left + 48, y + 23, villages[i].mood, Color(159, 191, 205), .58f);
    }
    r.SetScale(1);
}

void PrototypeWorld::DrawDialogue(PrototypeRenderer& r)
{
    float scale = std::min(1.f, std::min(r.Width() / 1280.f, r.Height() / 800.f));
    r.SetScale(scale);
    float w = r.Width() / scale, h = r.Height() / scale;
    float left = w * .5f - 560, top = h - 334;
    auto white = Color(245, 248, 250), gold = Color(249, 211, 143);
    r.Rect(left - 3, top - 3, 1126, 276, Color(96, 130, 147, .95f));
    r.Rect(left, top, 1120, 270, Color(8, 16, 26, .98f));
    r.Rect(left, top, 5, 270, gold);
    r.Text(left + 28, top + 20, dialogueSpeaker_, gold, 1.1f);
    r.Rect(left + 1000, top + 16, 96, 36, Color(41, 57, 71));
    r.Text(left + 1010, top + 25, "닫기 ESC", white, .67f);
    for (size_t row = 0; row < 4; ++row)
    {
        size_t line = dialoguePage_ * 4 + row;
        if (line >= dialogueLines_.size())
        {
            break;
        }
        r.Text(left + 28, top + 67 + row * 34.f, dialogueLines_[line], white, 1.08f);
    }
    size_t pages = (dialogueLines_.size() + 3) / 4;
    bool more = dialoguePage_ + 1 < pages || (tutorialLesson_ >= 0 && tutorialLesson_ < 6);
    r.Text(left + 28, top + 234,
           "E / Space / Enter / 대화창 클릭: " + std::string(more ? "다음" : "닫기")
               + "    WASD: 이동하며 닫기", Color(166, 199, 214), .7f);
    r.Text(left + 1000, top + 234,
           tutorialLesson_ >= 0 ? std::to_string(tutorialLesson_ + 1) + " / 7"
                                : std::to_string(dialoguePage_ + 1) + " / " + std::to_string(pages), gold, .75f);
    r.SetScale(1);
}

void PrototypeWorld::DrawItemPanel(PrototypeRenderer& r)
{
    float scale = std::min(1.f, std::min(r.Width() / 1280.f, r.Height() / 800.f));
    r.SetScale(scale);
    float w = r.Width() / scale, h = r.Height() / scale;
    float left = w * .5f - 380, top = h * .5f - 284;
    auto white = Color(235, 244, 247), muted = Color(158, 182, 197);
    auto cyan = Color(113, 226, 236), gold = Color(246, 207, 132);
    auto panel = Color(13, 24, 35, .99f), card = Color(25, 41, 53);
    const auto& sim = level_.society;
    const auto& hero = level_.Player();
    r.Rect(0, 0, w, h, Color(3, 8, 14, .76f));
    r.Rect(left, top, 760, 568, panel);
    r.Rect(left + 676, top + 16, 66, 37, Color(42, 57, 69));
    r.Text(left + 686, top + 26, "닫기", white, .66f);

    if (itemPanel_ == ItemPanel::Inventory)
    {
        r.Text(left + 24, top + 24, "인벤토리", cyan, 1.15f);
        r.Text(left + 24, top + 63, std::to_string(sim.gold) + "전   |   "
                   + std::string(hero.YokaiName()) + "  무기 강화 +" + std::to_string(hero.weaponRank),
               gold, .76f);
        r.Rect(left + 20, top + 108, 720, 72, card);
        r.Ellipse({left + 53, top + 143}, 13, 19, Color(97, 203, 207));
        r.Text(left + 83, top + 121, "잔향석  " + std::to_string(sim.goods) + "개", white, .94f);
        r.Text(left + 83, top + 151, "상인이 1개당 " + std::to_string(LivingWorld::StonePrice)
                   + "전에 매입합니다.", muted, .66f);

        const char* relicNames[] = {"핏빛 인장", "독안개 심장", "석정 핵"};
        for (int i = 0; i < 3; ++i)
        {
            float x = left + 20 + i * 242.f;
            bool owned = (sim.bossRelics & (1u << i)) != 0;
            r.Rect(x, top + 196, 236, 78, card);
            r.Text(x + 14, top + 208, relicNames[i], owned ? gold : muted, .8f);
            r.Text(x + 14, top + 242, owned ? "보유 1개" : "미획득", owned ? cyan : muted, .64f);
        }
        r.Text(left + 24, top + 292, "퀘스트 소지품", cyan, .75f);
        r.Text(left + 24, top + 322,
               std::string("하린의 학생증  ") + (sim.story.hasHarinStudentCard ? "보유" : "미획득")
                   + "    /    하린의 기억  " + (sim.story.echoRecovered ? "보유" : "미획득"),
               white, .71f);
        r.Text(left + 24, top + 365, "함께 성장하는 요괴", cyan, .75f);
        const char* yokai[] = {"묵 / 검", "영혼총", "쌍클로", "소령", "메스"};
        for (int i = 0; i < YokaiCount; ++i)
        {
            const auto& growth = hero.yokaiGrowth[i];
            float x = left + 20 + i * 144.f;
            r.Rect(x, top + 393, 138, 81, card);
            r.Text(x + 14, top + 404, std::string(yokai[i]) + "  LV." + std::to_string(growth.level),
                   int(hero.yokai) == i ? gold : white, .57f);
            r.Text(x + 14, top + 438, "경험치 " + std::to_string(growth.experience)
                       + (growth.level == 10 ? " / 최대 레벨"
                                            : " / " + std::to_string(30 + growth.level * 20)),
                   muted, .48f);
        }
        r.Text(left + 24, top + 494, "체력 " + std::to_string(int(hero.health)) + "/"
                   + std::to_string(int(hero.MaximumHealth()))
                   + "   자석 효과 " + std::to_string(int(std::ceil(hero.magnetTime))) + "초",
               muted, .68f);
        r.Text(left + 24, top + 536, "I / ESC 닫기", muted, .64f);
    }
    else
    {
        auto* merchant = sim.Merchant(level_.Graph(), sim.shopMerchant);
        r.Text(left + 24, top + 24, merchant ? merchant->Name() + "의 상점" : "거래 종료",
               cyan, 1.05f);
        r.Text(left + 24, top + 63, "소지금 " + std::to_string(sim.gold)
                   + "전   잔향석 " + std::to_string(sim.goods) + "개", gold, .76f);
        if (merchant)
        {
            r.Rect(left + 20, top + 108, 720, 128, card);
            r.Text(left + 36, top + 125, "회복 재료", white, 1.f);
            r.Text(left + 36, top + 160, "체력 +" + std::to_string(LivingWorld::HealAmount)
                       + " / 구매 즉시 사용", muted, .73f);
            r.Text(left + 36, top + 199, "가격 " + std::to_string(LivingWorld::HealPrice)
                       + "전    공용 재고 " + std::to_string(merchant->goods) + "개", gold, .77f);
            bool canBuy = merchant->goods > 0 && sim.gold >= LivingWorld::HealPrice
                          && hero.health < hero.MaximumHealth();
            r.Rect(left + 540, top + 178, 180, 40,
                   canBuy ? Color(40, 99, 96) : Color(50, 58, 65));
            r.Text(left + 558, top + 191,
                   merchant->goods <= 0 ? "품절"
                   : sim.gold < LivingWorld::HealPrice ? "소지금 부족"
                   : hero.health >= hero.MaximumHealth() ? "체력 가득"
                                                         : "좌클릭 구매",
                   white, .7f);

            r.Rect(left + 20, top + 263, 720, 128, card);
            r.Text(left + 36, top + 280, "잔향석", white, 1.f);
            r.Text(left + 36, top + 315, "좌클릭: 1개 구매 / 우클릭: 소지품에서 1개 판매", muted, .67f);
            r.Text(left + 36, top + 354, "구매 " + std::to_string(LivingWorld::StoneBuyPrice) + "전 / 판매 " + std::to_string(LivingWorld::StonePrice)
                       + "전    상인 자금 " + std::to_string(merchant->gold) + "전", gold, .77f);
            bool canSell = sim.goods > 0 && merchant->gold >= LivingWorld::StonePrice;
            bool canBuyStone = merchant->goods > 0 && sim.gold >= LivingWorld::StoneBuyPrice;
            r.Rect(left + 540, top + 333, 180, 40,
                   canBuyStone ? Color(40, 99, 96) : Color(50, 58, 65));
            r.Text(left + 555, top + 346, canBuyStone ? "좌클릭 구매" : "구매 불가", white, .7f);
            r.Text(left + 36, top + 373,
                   canSell ? "우클릭 판매 가능" : "판매 불가: 잔향석 또는 상인 자금 부족", muted, .58f);
            r.Text(left + 24, top + 417, "체력 " + std::to_string(int(hero.health)) + "/"
                       + std::to_string(int(hero.MaximumHealth())), cyan, .74f);
            r.Text(left + 24, top + 454, sim.dialogue, white, .62f);
        }
        r.Text(left + 24, top + 536, "상품 좌클릭: 구매 / 잔향석 우클릭: 판매    I 소지품    E / ESC 닫기",
               muted, .63f);
    }
    r.SetScale(1);
}
