#include "stdafx.h"
#include "VillageStory.h"
#include "LivingWorld.h"
#include "GameplayContext.h"
#include "GameplayActors.h"
#include "WorldTypes.h"
#include <algorithm>

const std::array<VillageStoryQuest, VillageStoryCount>& VillageStoryQuests()
{
    using Kind = VillageObjectiveKind;
    static const std::array<VillageStoryQuest, VillageStoryCount> quests{{
        {1, Kind::Witness, -1, "황혼 전령의 편지 확인",
         "황혼의 전령: 하린은 마을들의 이름이 차례로 지워진다고 경고했어요. 마지막 편지는 제단에서 끊겼죠. 핏빛 제단의 뿔왕을 쓰러뜨리고 편지의 뒷장을 찾아주세요."},
        {1, Kind::Boss, 0, "핏빛 제단에서 편지 회수", ""},
        {1, Kind::Record, -1, "소령의 막차표 조사",
         "소령: 나는 돌아오지 않는 사람들의 막차를 기다렸어. 하린도 안개 마을로 떠났지. 이제 기다리는 대신 함께 찾겠어. 이 표를 구호 기록과 맞춰봐. [소령 동행 약속]"},
        {2, Kind::Witness, -1, "안개 구호소의 증언 듣기",
         "구호소 간호인: 치료받은 주민들이 가족의 이름을 잊고 있어요. 하린은 독안개가 기억을 운반한다는 사실을 알아냈죠. 포식견이 삼킨 기록을 되찾아 주세요."},
        {2, Kind::Boss, 1, "독안개 분지의 기록 회수", ""},
        {2, Kind::Record, -1, "메스의 봉합 기록 읽기",
         "메스: 상처를 닫아도 잃어버린 기억은 돌아오지 않았어. 하린은 기억을 나눠 보존하려 했지. 청명 마을의 관리국 장부에 그 실험이 남아 있어. 나도 함께 가겠어. [메스 동행 약속]"},
        {3, Kind::Witness, -1, "청명의 강태혁과 대화",
         "강태혁: 기록을 지운 건 사실이다. 왜곡을 막기 위한 명령이었지. 하지만 하린은 피해를 줄일 다른 길을 찾았다. 내 말을 믿지 않아도 좋다. 봉인 장부의 서명을 확인해라."},
        {3, Kind::Record, -1, "기억관리국 봉인 장부 조사",
         "하린의 기록: 기억을 한 사람에게 가두면 그 사람도 사라진다. 여러 존재가 서로의 이름을 기억하면 버틸 수 있다. 달그늘의 융합교단은 이 연구를 빼앗아 강제 융합을 시도했다."},
        {4, Kind::Witness, -1, "달그늘 순례자의 증언 듣기",
         "달그늘의 순례자: 교단은 하나가 되면 잊히지 않는다고 했어요. 하지만 남은 건 서로의 이름도 모르는 목소리뿐이었죠. 하린은 동의 없는 융합을 막으려 연구 노트를 숨겼어요."},
        {4, Kind::Record, -1, "하린의 융합 연구 노트 조사",
         "하린의 연구 노트: 기억을 나누는 것은 인격을 지우는 일이 아니다. 묵에게 내 기억을 맡겼다. 잿빛 석정의 핵으로 연결을 안정시키면 새벽의 봉인을 열 수 있다. 반드시 각자의 이름을 남겨야 한다."},
        {5, Kind::Witness, -1, "잿빛 수리공에게 접지 문의",
         "잿빛의 수리공: 석정의 거신이 모든 기억 신호를 끌어당기고 있어. 피뢰 기둥으로 폭주를 끊고 석정 핵을 가져와 줘. 세 유물이 모이면 묵에게 남은 목소리의 주인을 알 수 있을 거야."},
        {5, Kind::Boss, 2, "붕괴 석정에서 기억핵 회수", ""},
        {5, Kind::Record, -1, "석정에 남은 묵의 이름 확인",
         "묵: 나는 하린이 남긴 기억에서 태어났어. 하지만 함께 걸어온 시간은 내 것이기도 해. 하린을 되찾는다고 누군가의 이름을 지우지 말자. 새벽 마을의 기억등에 우리가 모은 증언을 전하자."},
        {6, Kind::Witness, -1, "새벽 기억지기에게 증언 전달",
         "새벽의 기억지기: 일곱 마을의 편지와 증언이 이어졌어요. 하린을 기억하는 건 이제 서진 씨 혼자가 아니에요. 기억등에서 하린의 이름을 불러주세요. 이 이름은 우리가 함께 지킬게요."},
        {6, Kind::Record, -1, "기억등에서 하린의 이름 부르기",
         "하린: 서진아, 내 이름이 들려. 묵과 소령, 메스, 마을 사람들의 목소리도. 누군가를 지우지 않고 돌아올 수 있었구나. 이제 우리도 다른 사람들의 이름을 기억하자. [하린 귀환 / 마을 탐험 계속 가능]"},
    }};
    return quests;
}

int LivingWorld::VillageQuestIndex() const
{
    if (story.harinRescued)
    {
        return VillageStoryCount;
    }
    int index = std::clamp(story.villageStep, 0, VillageStoryCount);
    const auto& quests = VillageStoryQuests();
    while (index < VillageStoryCount && quests[index].kind == VillageObjectiveKind::Boss
           && (bossRelics & (1u << quests[index].bossRegion)))
    {
        ++index;
    }
    return index;
}

int LivingWorld::StoryTargetVillage() const
{
    int index = VillageQuestIndex();
    return !story.caseClosed ? 0 : index < VillageStoryCount ? VillageStoryQuests()[index].village : 6;
}

std::string LivingWorld::ChapterTitle() const
{
    static const char* titles[] = {"사라진 이름", "막차에 남은 편지", "봉합되지 않는 기억",
                                  "지워진 명령", "융합의 대가", "묵에게 남은 이름", "함께 기억하는 새벽"};
    int village = StoryTargetVillage();
    return std::to_string(village + 1) + "장 " + titles[village];
}

std::pair<int, int> LivingWorld::ChapterProgress() const
{
    if (!story.caseClosed)
    {
        return {QuestStep() - 1, 14};
    }
    int current = VillageQuestIndex(), begin = 0, end = VillageStoryCount;
    int village = StoryTargetVillage();
    for (int i = 0; i < VillageStoryCount; ++i)
    {
        if (VillageStoryQuests()[i].village < village) begin = i + 1;
        if (VillageStoryQuests()[i].village > village) { end = i; break; }
    }
    return {std::min(current, end) - begin, end - begin};
}

bool LivingWorld::InteractVillageStory(const TownSiteActor& site, GameplayContext& context)
{
    if (site.site != TownSite::StoryWitness && site.site != TownSite::StoryRecord)
    {
        return false;
    }
    int index = VillageQuestIndex();
    if (!story.caseClosed || index >= VillageStoryCount)
    {
        dialogue = story.harinRescued ? "기억지기: 돌아온 이름을 함께 기억하겠습니다. 마을들의 이야기는 계속됩니다."
                                     : "전령: 먼저 잔명 마을의 백연에게 하린의 흔적을 전해주세요.";
        return true;
    }
    const auto& quest = VillageStoryQuests()[index];
    auto kind = site.site == TownSite::StoryRecord ? VillageObjectiveKind::Record : VillageObjectiveKind::Witness;
    if (site.villageIndex != quest.village || kind != quest.kind)
    {
        dialogue = "전령: 지금 필요한 단서는 " + std::string(VillageLayouts()[quest.village].name)
                   + "에 있습니다. " + quest.objective;
        return true;
    }
    dialogue = quest.dialogue;
    story.villageStep = index + 1;
    story.soryeongContracted |= index == 2;
    story.mesContracted |= index == 5;
    story.learnedMukOrigin |= index == 12;
    gold += 15;
    context.player.AddExperience(15, context);
    if (story.villageStep == VillageStoryCount)
    {
        story.harinRescued = true;
        gold += 100;
        context.player.AddExperience(100, context);
        context.Effect({}, "하린의 귀환 / 100전", 2.5f);
    }
    Note(dialogue, "village_story");
    return true;
}
