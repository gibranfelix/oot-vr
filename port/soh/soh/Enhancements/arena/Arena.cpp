#include "Arena.h"
#include "ArenaRules.h"
#include "ArenaShop.h"
#include "soh/ShipInit.hpp"
#include "soh/ShipUtils.h"
#include "soh/frame_interpolation.h"
#include "soh/OTRGlobals.h"
#include "soh/Enhancements/gameplaystats.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <spdlog/spdlog.h>

extern "C" {
#include <z64.h>
#include "functions.h"
#include "macros.h"
#include "variables.h"
#include "src/overlays/actors/ovl_Demo_Gj/z_demo_gj.h"
#include "src/overlays/actors/ovl_Door_Shutter/z_door_shutter.h"
#include "src/overlays/actors/ovl_En_GeldB/z_en_geldb.h"
#include "src/overlays/actors/ovl_En_Firefly/z_en_firefly.h"
#include "overlays/ovl_Boss_Ganon2/ovl_Boss_Ganon2.h"
#include "textures/icon_item_nes_static/icon_item_nes_static.h"
#include "textures/icon_item_ger_static/icon_item_ger_static.h"
#include "textures/icon_item_fra_static/icon_item_fra_static.h"

extern PlayState* gPlayState;
extern SaveContext gSaveContext;

Gfx* KaleidoScope_QuadTextureIA8(Gfx* gfx, void* texture, s16 width, s16 height, u16 point);
int16_t OTRGetRectDimensionFromLeftEdge(float v);
}

// A gate where enemies come out: the position of its bars, its yaw to the center, and the point where an enemy comes out.
struct ArenaGate {
    ArenaRules::Point bars;
    u16 yaw;
    ArenaRules::Point spawn;
};

// A closed scene for the waves. All positions are in the coordinates of the scene.
struct ArenaScene {
    s16 sceneNum;
    s16 entrance;
    Vec3f center;
    // The enemies spawn in this circle, minSpawnDistance to maxSpawnDistance from Link.
    f32 spawnRadius;
    f32 minSpawnDistance;
    f32 maxSpawnDistance;
    // Link and the enemies stay in this circle. 0: the walls of the scene close the arena.
    f32 boundaryRadius;
    Vec3f linkStart;
    s16 linkYaw;
    // The name in the quest menu.
    const char* name;
    // The scene resource in soh.o2r, for a scene of ARENA in the slot of a debug scene. nullptr: the scene of the game.
    const char* resourcePath;
    // The flames that ARENA spawns when the scene loads, for example in the braziers of the scene.
    const Vec3f* flames;
    int flameCount;
    // The shop stands around the center, and not around Link.
    bool shopAtCenter;
    // The light of the scene changes with the waves (ArenaRules::SkyPhaseOfWave). The display lists of the scene call
    // segment 8 for the tint of the scene and segment 9 for the tint of the sky (make_arena_scene.py).
    bool skyPhases;
    // The enemies come out of these gates. nullptr: the enemies spawn in the circle of the arena, in smoke.
    const ArenaGate* gates;
    int gateCount;
    // The display list of the bars of one gate, at the origin.
    const char* gateBarsDL;
};

// The braziers on the pillars of the Coliseum. make_arena_scene.py prints these positions (port/tools/arena-scene).
static const Vec3f sColiseumFlames[] = {
    { -66.0f, 200.0f, 500.0f },  { 66.0f, 200.0f, 500.0f },    { 400.0f, 200.0f, 307.0f },
    { 466.0f, 200.0f, 193.0f },  { 466.0f, 200.0f, -193.0f },  { 400.0f, 200.0f, -307.0f },
    { 66.0f, 200.0f, -500.0f },  { -66.0f, 200.0f, -500.0f },  { -400.0f, 200.0f, -307.0f },
    { -466.0f, 200.0f, -193.0f }, { -466.0f, 200.0f, 193.0f }, { -400.0f, 200.0f, 307.0f },
};

// The six gates of the Coliseum. make_arena_scene.py prints these values (port/tools/arena-scene).
static const ArenaGate sColiseumGates[] = {
    { { 0.0f, 530.0f }, 0x8000, { 0.0f, 476.0f } },     { { 459.0f, 265.0f }, 0xAAAB, { 412.0f, 238.0f } },
    { { 459.0f, -265.0f }, 0xD555, { 412.0f, -238.0f } }, { { 0.0f, -530.0f }, 0x0000, { 0.0f, -476.0f } },
    { { -459.0f, -265.0f }, 0x2AAB, { -412.0f, -238.0f } }, { { -459.0f, 265.0f }, 0x5555, { -412.0f, 238.0f } },
};

// The tint of the scene and of the sky in each sky phase, in the order of ArenaRules::SkyPhase. White keeps the colors
// of the scene: the sunset.
struct SkyTint {
    Color_RGB8 world;
    Color_RGB8 sky;
    // The music of the waves in this phase.
    u16 music;
    // Added to the near distance of the fog of the scene: a negative value gives more fog.
    s16 fogNear;
};
static const SkyTint sSkyTints[ArenaRules::kSkyPhases] = {
    // The headset showed that a lower fog near distance covers the walls and the sky, so the fog only changes color.
    { { 255, 255, 255 }, { 255, 255, 255 }, NA_BGM_MINI_BOSS, 0 },      // Sunset
    { { 205, 195, 235 }, { 170, 150, 225 }, NA_BGM_MINI_BOSS, 0 },      // Dusk
    { { 120, 135, 200 }, { 60, 72, 140 }, NA_BGM_BOSS, 0 },             // Night
    { { 215, 120, 115 }, { 230, 80, 70 }, NA_BGM_GANONDORF_BOSS, 0 },   // Blood moon
};

// Phantom Ganon: the room is about 300 units from the center to the paintings (z_en_fhg.c). The boss spawns the
// bars that close the room, so ARENA spawns them. Ganon: the fire ring of the boss has a radius of 784 units
// (z_boss_ganon2.c). ARENA draws the ring and keeps Link in it.
static const ArenaScene sArenaScenes[] = {
    { SCENE_FOREST_TEMPLE_BOSS,
      ENTR_FOREST_TEMPLE_BOSS_ENTRANCE,
      { 14.0f, -33.0f, -3315.0f },
      240.0f,
      160.0f,
      480.0f,
      0.0f,
      { 14.0f, -33.0f, -3160.0f },
      static_cast<s16>(0x8000),
      "Phantom Ganon",
      nullptr },
    { SCENE_GANON_BOSS,
      ENTR_GANON_BOSS_0,
      { -200.0f, 1086.0f, -200.0f },
      650.0f,
      300.0f,
      600.0f,
      750.0f,
      { -200.0f, 1086.0f, 300.0f },
      static_cast<s16>(0x8000),
      "Ganon",
      nullptr },
    // The Coliseum of issue #170 (port/tools/arena-scene): a round floor with a radius of 520 units, a wall of 128
    // units, and pillars that come 32 units out of the wall. The enemies spawn 440 units or less from the center, away
    // from the pillars. The shop stands on the dais in the center. The scene uses the slot of the debug scene
    // SCENE_TESTROOM.
    { SCENE_TESTROOM,
      ENTR_TESTROOM_0,
      { 0.0f, 0.0f, 0.0f },
      440.0f,
      160.0f,
      480.0f,
      0.0f,
      { 0.0f, 0.0f, 360.0f },
      static_cast<s16>(0x8000),
      "Coliseum",
      "scenes/shared/arena_scene/arena_scene",
      sColiseumFlames,
      ARRAY_COUNT(sColiseumFlames),
      true,
      true,
      sColiseumGates,
      ARRAY_COUNT(sColiseumGates),
      "__OTR__scenes/shared/arena_scene/arena_scene_dl_gate_bars_dl" },
};

struct ArenaEnemy {
    s16 id;
    s16 params;
    // Flying enemies spawn above the floor.
    f32 height;
};

// The levels of issue #115. The entries come from the table of EnemyRandomizer.cpp.
static const ArenaEnemy sLevel1[] = {
    { ACTOR_EN_SKB, 1, 0.0f },      // Stalchild (small)
    { ACTOR_EN_SKB, 20, 0.0f },     // Stalchild (big)
    { ACTOR_EN_FIREFLY, 2, 75.0f }, // Keese
    { ACTOR_EN_TITE, -1, 0.0f },    // Red Tektite
    { ACTOR_EN_DODOJR, 0, 0.0f },   // Baby Dodongo
};
static const ArenaEnemy sLevel2[] = {
    { ACTOR_EN_WF, 0, 0.0f },       // Wolfos
    { ACTOR_EN_ZF, -1, 0.0f },      // Lizalfos
    { ACTOR_EN_TITE, -2, 0.0f },    // Blue Tektite
    { ACTOR_EN_FIREFLY, 1, 75.0f }, // Fire Keese
    { ACTOR_EN_FIREFLY, 4, 75.0f }, // Ice Keese
    { ACTOR_EN_DODONGO, -1, 0.0f }, // Dodongo
    { ACTOR_EN_RR, 0, 0.0f },       // Like-Like
    { ACTOR_EN_MB, 0, 0.0f },       // Club Moblin
    { ACTOR_EN_MB, -1, 0.0f },      // Spear Moblin
};
static const ArenaEnemy sLevel3[] = {
    { ACTOR_EN_TEST, 2, 0.0f },   // Stalfos
    { ACTOR_EN_ZF, -2, 0.0f },    // Dinolfos
    { ACTOR_EN_GELDB, 0, 0.0f },  // Gerudo Fighter
    { ACTOR_EN_WF, 1, 0.0f },     // White Wolfos
    { ACTOR_EN_RD, 1, 0.0f },     // Redead
    { ACTOR_EN_RD, 32766, 0.0f }, // Gibdo
    { ACTOR_EN_BB, -1, 75.0f },   // Bubble
    { ACTOR_EN_TP, -1, 0.0f },    // Tailpasaran
};
static const ArenaEnemy sLevel4[] = {
    { ACTOR_EN_IK, 2, 0.0f },     // Iron Knuckle (black)
    { ACTOR_EN_IK, 3, 0.0f },     // Iron Knuckle (white)
    { ACTOR_EN_TORCH2, 0, 0.0f }, // Dark Link
};

struct EnemyLevel {
    const ArenaEnemy* enemies;
    int count;
};
static const EnemyLevel sLevels[ArenaRules::kLevels] = {
    { sLevel1, ARRAY_COUNT(sLevel1) },
    { sLevel2, ARRAY_COUNT(sLevel2) },
    { sLevel3, ARRAY_COUNT(sLevel3) },
    { sLevel4, ARRAY_COUNT(sLevel4) },
};

static const char* sWaveText[] = { "WAVE", "WELLE", "VAGUE" };
static const char* sEnemiesLeftText[] = { "Enemies", "Gegner", "Ennemis" };
static const char* sShopText[] = { "Shop", "Laden", "Boutique" };
static const char* sEliteText[] = { "ELITE", "ELITE", "ELITE" };

static void* sContinuePromptNoTexs[] = {
    (void*)gPauseNoENGTex,
    (void*)gPauseNoGERTex,
    (void*)gPauseNoFRATex,
};

// The state of one run. The file is temporary, so a run starts with each file.
static const ArenaScene* sArena = nullptr;
static ArenaRules::Director sDirector;
// The wave enemies that are alive or that wait for their deletion, with the request that spawned them.
static std::unordered_map<Actor*, ArenaRules::SpawnRequest> sWaveEnemies;
// The ambient light and the directional light that ARENA adds in the Ganon arena.
static const s16 kGanonExtraAmbient = 70;
static const s16 kGanonExtraLight = 50;

static bool sLinkPlaced = false;
// The music that ARENA plays now. NA_BGM_DISABLED: none yet.
static u16 sMusic = NA_BGM_DISABLED;
// How far the bars of each gate are down, from 0 (closed) to 1 (open), and the frames that the gate stays open.
static f32 sGateOpen[8] = {};
static int sGateOpenFrames[8] = {};
// The next gate of an ambush.
static int sAmbushGate = 0;
// The frames of the red flash of the sky at the start of an elite wave.
static int sEliteFlashFrames = 0;
// The Keese that fly to a brazier, and the frames that they still look for it.
static std::unordered_map<Actor*, int> sTorchKeese;
static constexpr int kTorchSeekFrames = 8 * 20;
// The tint of the scene and of the sky now, from 0 to 255. It goes to the tint of the sky phase of the wave.
static f32 sWorldTint[3] = { 255.0f, 255.0f, 255.0f };
static f32 sSkyTint[3] = { 255.0f, 255.0f, 255.0f };
static bool sDead = false;
static int sDeathWave = 0;
static char sDeathTime[32] = "";

static u8 TextLanguage() {
    return gSaveContext.language < ARRAY_COUNT(sWaveText) ? gSaveContext.language : LANGUAGE_ENG;
}

static ArenaRules::Point ArenaCenter() {
    return { sArena->center.x, sArena->center.z };
}

static bool InArenaScene(PlayState* play) {
    return sArena != nullptr && play != nullptr && play->sceneNum == sArena->sceneNum;
}

static void ResetRun() {
    sDirector.Start();
    // The actors of the last run can be gone: the game left ARENA, and the hooks did not see their deletion.
    ArenaShop::Reset();
    sWaveEnemies.clear();
    sLinkPlaced = false;
    sDead = false;
    sDeathWave = 0;
    sDeathTime[0] = '\0';
    for (int i = 0; i < 3; i++) {
        sWorldTint[i] = sSkyTint[i] = 255.0f;
    }
    sMusic = NA_BGM_DISABLED;
    sTorchKeese.clear();
    sAmbushGate = 0;
    sEliteFlashFrames = 0;
    for (int i = 0; i < ARRAY_COUNT(sGateOpen); i++) {
        sGateOpen[i] = 0.0f;
        sGateOpenFrames[i] = 0;
    }
}

// The scene loaded again, for example after a void-out. The actors of the wave are gone: the wave starts again.
static void RestartWave() {
    sDirector.RestartWave();
    ArenaShop::SceneLoaded();
    sWaveEnemies.clear();
    sLinkPlaced = false;
    // The scene loaded again and the music stopped.
    sMusic = NA_BGM_DISABLED;
    sTorchKeese.clear();
}

static int CountAliveEnemies() {
    int alive = 0;
    for (const auto& entry : sWaveEnemies) {
        // A killed actor keeps its place in the actor list for one frame (AlwaysOnFixes.cpp).
        if (entry.first->update != NULL) {
            alive++;
        }
    }
    return alive;
}

static f32 FloorBelow(PlayState* play, f32 x, f32 z) {
    CollisionPoly poly;
    Vec3f pos = { x, sArena->center.y + 300.0f, z };
    return BgCheck_AnyRaycastFloor1(&play->colCtx, &poly, &pos);
}

// Baby Dodongos and Tailpasarans stay in the floor until Link comes near. The Ganon arena is large, so the player must
// walk all of it to find them. They do not come in that arena.
static bool IsInArena(const ArenaEnemy& enemy) {
    return sArena->sceneNum != SCENE_GANON_BOSS || (enemy.id != ACTOR_EN_DODOJR && enemy.id != ACTOR_EN_TP);
}

// A gate stays open 2 seconds after its last enemy, and its bars move in a quarter of a second.
static constexpr int kGateOpenFrames = 40;
static constexpr f32 kGateStep = 1.0f / 5.0f;
// The bars of a gate are 112 units high (make_arena_scene.py). They go down a little more, into the floor.
static constexpr f32 kGateBarsDrop = 118.0f;

// Enemies that wait in one place: Redeads and Gibdos stand still, and Baby Dodongos and Tailpasarans wait in the
// floor. At a gate they are not a danger, so they come up in the arena, nearer to the center, in smoke.
static bool SpawnsInside(const ArenaEnemy& enemy) {
    return enemy.id == ACTOR_EN_RD || enemy.id == ACTOR_EN_TP || enemy.id == ACTOR_EN_DODOJR;
}

// The part of the spawn circle where the enemies that wait in one place come up.
static constexpr f32 kInsideSpawnScale = 0.6f;

// Each third brazier has an ice flame. A Keese that flies into a flame takes its element (UpdateTorchKeese).
static bool IsIceFlame(int index) {
    return index % 3 == 2;
}


// The frames that the gates stay open in an ambush, and of the red flash of an elite wave.
static constexpr int kAmbushOpenFrames = 100;
static constexpr int kEliteFlashFrames = 30;

static bool SpawnEnemy(PlayState* play, const ArenaRules::SpawnRequest& request);

// The pause ends and the enemies of the wave start to come.
static void StartWave(PlayState* play) {
    int wave = sDirector.Wave();
    if (sArena->gates != nullptr && ArenaRules::IsAmbushWave(wave)) {
        sAmbushGate = static_cast<int>(Rand_ZeroOne() * sArena->gateCount);
        for (int i = 0; i < sArena->gateCount && i < static_cast<int>(ARRAY_COUNT(sGateOpen)); i++) {
            sGateOpenFrames[i] = kAmbushOpenFrames;
        }
        Audio_PlaySoundGeneral(NA_SE_EV_METALGATE_OPEN, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                               &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
    }
    if (ArenaRules::IsEliteWave(wave)) {
        sEliteFlashFrames = kEliteFlashFrames;
        Audio_PlaySoundGeneral(NA_SE_EV_SHIP_BELL, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                               &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
    }
}

static bool SpawnEnemy(PlayState* play, const ArenaRules::SpawnRequest& request) {
    const EnemyLevel& level = sLevels[request.level];
    std::array<const ArenaEnemy*, 16> choices;
    int count = 0;
    for (int i = 0; i < level.count && count < static_cast<int>(choices.size()); i++) {
        if (IsInArena(level.enemies[i])) {
            choices[count++] = &level.enemies[i];
        }
    }
    const ArenaEnemy* pick = choices[static_cast<int>(Rand_ZeroOne() * count) % count];
    // An elite wave asks for named enemies of level 4 (ArenaRules::LevelFourEnemy, the order of sLevel4).
    if (request.level == ArenaRules::kLevels - 1 && request.enemy >= 0 && request.enemy < ARRAY_COUNT(sLevel4)) {
        pick = &sLevel4[request.enemy];
    }
    const ArenaEnemy& enemy = *pick;
    Player* player = GET_PLAYER(play);

    auto random = []() { return Rand_ZeroOne(); };
    ArenaRules::Point link = { player->actor.world.pos.x, player->actor.world.pos.z };
    int gate = -1;
    ArenaRules::Point point;
    if (sArena->gates != nullptr && !SpawnsInside(enemy)) {
        ArenaRules::Point spawns[ARRAY_COUNT(sGateOpen)];
        int count = std::min(sArena->gateCount, static_cast<int>(ARRAY_COUNT(sGateOpen)));
        for (int i = 0; i < count; i++) {
            spawns[i] = sArena->gates[i].spawn;
        }
        if (ArenaRules::IsAmbushWave(sDirector.Wave())) {
            // An ambush: the enemies come from all the gates in turn. Only the gate nearest to Link does not come.
            int nearest = 0;
            for (int i = 1; i < count; i++) {
                if (ArenaRules::DistanceBetween(spawns[i], link) < ArenaRules::DistanceBetween(spawns[nearest], link)) {
                    nearest = i;
                }
            }
            gate = sAmbushGate++ % count;
            if (gate == nearest && count > 1) {
                gate = sAmbushGate++ % count;
            }
        } else {
            gate = ArenaRules::PickGate(spawns, count, link, sArena->minSpawnDistance, random);
        }
        point = spawns[gate];
    } else {
        f32 radius = sArena->gates != nullptr ? sArena->spawnRadius * kInsideSpawnScale : sArena->spawnRadius;
        point = ArenaRules::PickSpawnPoint(ArenaCenter(), radius, link, sArena->minSpawnDistance,
                                           sArena->maxSpawnDistance, random);
    }

    // No floor, or a floor far above the arena: the director asks again in the next frame.
    f32 floorY = FloorBelow(play, point.x, point.z);
    if (floorY <= BGCHECK_Y_MIN || floorY > sArena->center.y + 150.0f) {
        return false;
    }

    Vec3f pos = { point.x, floorY + enemy.height, point.z };
    // An enemy from a gate looks to the center. It walks out of the gate, and does not jump on Link at once.
    s16 yaw = gate >= 0 ? static_cast<s16>(sArena->gates[gate].yaw) : Math_Vec3f_Yaw(&pos, &player->actor.world.pos);
    Actor* actor = Actor_Spawn(&play->actorCtx, play, enemy.id, pos.x, pos.y, pos.z, 0, yaw, 0, enemy.params);
    if (actor == NULL) {
        return false;
    }
    sWaveEnemies[actor] = request;
    // Half of the normal Keese fly to a brazier first, if the scene has braziers.
    if (enemy.id == ACTOR_EN_FIREFLY && actor->params == KEESE_NORMAL_FLY && sArena->flameCount > 0 &&
        Rand_ZeroOne() < 0.5f) {
        sTorchKeese[actor] = kTorchSeekFrames;
    }

    if (gate >= 0) {
        // The bars go down into the floor, with a sound, and some dust at the gate.
        if (sGateOpen[gate] < 0.5f) {
            Audio_PlayActorSound2(actor, NA_SE_EV_METALGATE_OPEN);
        }
        sGateOpenFrames[gate] = kGateOpenFrames;
        for (int i = 0; i < 4; i++) {
            Vec3f dustPos = { pos.x + Rand_CenteredFloat(60.0f), floorY + 5.0f, pos.z + Rand_CenteredFloat(60.0f) };
            Vec3f dustVel = { 0.0f, 1.0f, 0.0f };
            Vec3f dustAccel = { 0.0f, 0.1f, 0.0f };
            func_800286CC(play, &dustPos, &dustVel, &dustAccel, 100, 30);
        }
        return true;
    }

    // Smoke and a sound at the enemy, so the player sees and hears where it comes.
    Vec3f zero = { 0.0f, 0.0f, 0.0f };
    Vec3f smokePos = { pos.x, floorY + 20.0f, pos.z };
    EffectSsDeadDb_Spawn(play, &smokePos, &zero, &zero, 150, 20, 255, 255, 255, 200, 120, 120, 255, 1, 9, false);
    Audio_PlayActorSound2(actor, NA_SE_EN_PO_APPEAR);
    return true;
}

static void UpdateSkyTint(PlayState* play);
static void UpdateGates();
static void SpawnEmbers(PlayState* play);

static void PlaceLink(PlayState* play) {
    Player* player = GET_PLAYER(play);
    f32 floorY = FloorBelow(play, sArena->linkStart.x, sArena->linkStart.z);

    player->actor.world.pos.x = player->actor.home.pos.x = sArena->linkStart.x;
    player->actor.world.pos.z = player->actor.home.pos.z = sArena->linkStart.z;
    player->actor.world.pos.y = player->actor.home.pos.y = floorY > BGCHECK_Y_MIN ? floorY : sArena->linkStart.y;
    player->actor.world.rot.y = player->actor.shape.rot.y = sArena->linkYaw;
    player->actor.speedXZ = 0.0f;

    if (sArena->sceneNum == SCENE_FOREST_TEMPLE_BOSS) {
        // The same bars as in the intro of Phantom Ganon (z_en_fhg.c), behind Link.
        Actor_Spawn(&play->actorCtx, play, ACTOR_DOOR_SHUTTER, sArena->center.x, sArena->center.y - 97.0f,
                    sArena->center.z + 308.0f, 0, 0, 0, SHUTTER_PG_BARS << 6);
    }

    // The flame of a torch (z_en_light.c), with its light and its sound. It uses only gameplay_keep.
    for (int i = 0; i < sArena->flameCount; i++) {
        const Vec3f& pos = sArena->flames[i];
        // Params 2: the blue flame of the table of z_en_light.c.
        Actor_Spawn(&play->actorCtx, play, ACTOR_EN_LIGHT, pos.x, pos.y, pos.z, 0, 0, 0, IsIceFlame(i) ? 2 : 0);
    }
}

static void StartWaveAfterShop() {
    sDirector.LeaveShop();
}

static void OpenShop(PlayState* play) {
    int shop = sDirector.ShopNumber();
    ArenaRules::ShopPlan plan = ArenaShop::Plan(shop);
    int counts[ArenaRules::kStallCount];
    for (int stall = 0; stall < ArenaRules::kStallCount; stall++) {
        counts[stall] = static_cast<int>(plan.stalls[stall].size());
    }
    Player* player = GET_PLAYER(play);
    ArenaRules::Point link = { player->actor.world.pos.x, player->actor.world.pos.z };
    ArenaRules::ShopLayout layout;
    if (sArena->shopAtCenter) {
        layout = ArenaRules::ShopPositionsAtCenter(ArenaCenter(), link, counts);
    } else {
        f32 facing = player->actor.shape.rot.y * (static_cast<f32>(M_PI) / 32768.0f);
        layout = ArenaRules::ShopPositions(ArenaCenter(), sArena->spawnRadius, link, facing, counts);
    }

    auto toPlace = [play, player](const ArenaRules::Point& point) {
        f32 floorY = FloorBelow(play, point.x, point.z);
        if (floorY <= BGCHECK_Y_MIN || floorY > sArena->center.y + 150.0f) {
            floorY = player->actor.world.pos.y;
        }
        return ArenaShop::Place{ point.x, floorY, point.z };
    };
    ArenaShop::Places places;
    places.start = toPlace(layout.start);
    for (int stall = 0; stall < ArenaRules::kStallCount; stall++) {
        for (const ArenaRules::Point& point : layout.stalls[stall]) {
            places.stalls[stall].push_back(toPlace(point));
        }
    }
    ArenaShop::Open(shop, sDirector.Wave(), plan, places, StartWaveAfterShop);
}

static void KeepInBoundary(Actor* actor) {
    ArenaRules::Point inside =
        ArenaRules::KeepInside(ArenaCenter(), sArena->boundaryRadius, { actor->world.pos.x, actor->world.pos.z });
    actor->world.pos.x = inside.x;
    actor->world.pos.z = inside.z;
}

static void OnPlayerUpdate() {
    PlayState* play = gPlayState;
    if (!InArenaScene(play)) {
        return;
    }
    Player* player = GET_PLAYER(play);

    if (!sLinkPlaced) {
        PlaceLink(play);
        sLinkPlaced = true;
        SPDLOG_INFO("[ARENA] Link placed in scene {:#x} at ({}, {}, {})", play->sceneNum, player->actor.world.pos.x,
                    player->actor.world.pos.y, player->actor.world.pos.z);
    }

    // The light of the fight: BossGanon2_Update sets it each frame, and ARENA removes the boss. The fight is too dark
    // to find the enemies, so ARENA adds ambient light.
    if (sArena->sceneNum == SCENE_GANON_BOSS) {
        play->envCtx.unk_BF = 0;
        play->envCtx.unk_DC = 2;
        Math_ApproachZeroF(&play->envCtx.unk_D8, 1.0f, 0.1f);
        for (int i = 0; i < 3; i++) {
            play->envCtx.adjAmbientColor[i] = kGanonExtraAmbient;
            play->envCtx.adjLight1Color[i] = kGanonExtraLight;
        }
    }

    if (sArena->skyPhases) {
        UpdateSkyTint(play);
    }

    // Stalchildren die in the day (IS_DAY in z_en_skb.c). ARENA keeps the night.
    gSaveContext.dayTime = CLOCK_TIME(0, 0);
    gSaveContext.nightFlag = 1;

    if (sArena->boundaryRadius > 0.0f) {
        KeepInBoundary(&player->actor);
        for (const auto& entry : sWaveEnemies) {
            if (entry.first->update != NULL) {
                KeepInBoundary(entry.first);
            }
        }
    }

    if (sDead || gSaveContext.health <= 0) {
        return;
    }
    // The spin attack of a Gerudo fighter catches Link (EnGeldB_SpinAttack), and the draw of the fighter then sends him
    // to the jail. ARENA blocks the jail (EnemyRandomizer.cpp), and the game does not draw a fighter out of the view,
    // so Link stays caught. Release Link and let the fighter attack again: the catch only knocks Link down.
    if (player->csAction == PLAYER_CSACTION_24 && player->csActor != NULL && player->csActor->id == ACTOR_EN_GELDB) {
        reinterpret_cast<EnGeldB*>(player->csActor)->spinAttackState = 0;
        Player_SetCsAction(play, NULL, PLAYER_CSACTION_7);
        Message_CloseTextbox(play);
        SPDLOG_INFO("[ARENA] Link released from a Gerudo fighter");
    }
    if (Player_InBlockingCsMode(play, player)) {
        if (play->gameplayFrames % 40 == 0) {
            SPDLOG_INFO("[ARENA] Waves wait: csAction {} stateFlags1 {:#x} csState {} transition {}", player->csAction,
                        player->stateFlags1, play->csCtx.state, play->transitionTrigger);
        }
        return;
    }

    ArenaRules::SpawnRequest request;
    int wave = sDirector.Wave();
    bool wasInPause = sDirector.InPause();
    bool spawn = sDirector.Tick(CountAliveEnemies(), &request);
    if (wasInPause && !sDirector.InPause() && !sDirector.InShop()) {
        StartWave(play);
    }
    if (spawn && !SpawnEnemy(play, request)) {
        SPDLOG_INFO("[ARENA] Spawn failed, level {}", request.level + 1);
        sDirector.Requeue(request);
    }
    if (sDirector.Wave() != wave) {
        SPDLOG_INFO("[ARENA] Wave {} done", wave);
        Rupees_ChangeBy(ArenaRules::WaveBonus(wave));
        if (sDirector.InShop()) {
            OpenShop(play);
        }
    }
    if (ArenaShop::IsOpen() && !sDirector.InShop()) {
        ArenaShop::Close();
    }
    ArenaShop::Update(play);

    // The music: the shop music in the shop, and the music of the sky phase in a wave. The pause keeps the music.
    u16 music = sMusic;
    if (sDirector.InShop()) {
        music = NA_BGM_SHOP;
    } else if (!sDirector.InPause()) {
        music = sArena->skyPhases ? sSkyTints[ArenaRules::SkyPhaseOfWave(sDirector.Wave())].music : NA_BGM_MINI_BOSS;
    }
    if (music != sMusic) {
        Audio_QueueSeqCmd(SEQ_PLAYER_BGM_MAIN << 24 | music);
        sMusic = music;
    }

    UpdateGates();
    SpawnEmbers(play);
}

// The rubble of the Ganon fight: the piles where Ganondorf rises, and the rubble that Ganon breaks. It is in the way
// of the enemies. The rubble around the arena stays: it is the wall of the arena.
static bool IsRubbleInTheArena(s16 id, s16 params) {
    return id == ACTOR_DEMO_GJ && (params & 0xFF) != DEMOGJ_TYPE_AROUNDARENA;
}

// A second check after VB_SPAWN_ACTOR_ENTRY: other actors can spawn the boss, Zelda, pots, and grass. The boss of
// Phantom Ganon spawns its horse (EnfHG) in its init.
static void OnActorInit(void* refActor) {
    Actor* actor = static_cast<Actor*>(refActor);
    if (IsRubbleInTheArena(actor->id, actor->params)) {
        Actor_Kill(actor);
        return;
    }
    switch (actor->id) {
        case ACTOR_BOSS_GANONDROF:
        case ACTOR_EN_FHG:
        case ACTOR_BOSS_GANON2:
        case ACTOR_EN_ZL3:
        case ACTOR_EN_KUSA:
        case ACTOR_OBJ_TSUBO:
            SPDLOG_INFO("[ARENA] Kill actor {:#x} after its init", actor->id);
            Actor_Kill(actor);
            break;
        default:
            break;
    }
}

// A Keese flies to the nearest brazier, as it flies to a lit torch in the game (EnFirefly_SeekTorch). In a fire flame
// it becomes a Fire Keese (EnFirefly_Ignite), and in an ice flame an Ice Keese.
static void UpdateTorchKeese(Actor* actor) {
    auto entry = sTorchKeese.find(actor);
    if (entry == sTorchKeese.end()) {
        return;
    }
    EnFirefly* keese = reinterpret_cast<EnFirefly*>(actor);
    if (actor->update == NULL || keese->onFire || actor->params != KEESE_NORMAL_FLY || --entry->second <= 0) {
        sTorchKeese.erase(entry);
        return;
    }
    int nearest = 0;
    f32 nearestDistance = 0.0f;
    for (int i = 0; i < sArena->flameCount; i++) {
        Vec3f pos = sArena->flames[i];
        f32 distance = Math_Vec3f_DistXYZ(&actor->world.pos, &pos);
        if (i == 0 || distance < nearestDistance) {
            nearest = i;
            nearestDistance = distance;
        }
    }
    Vec3f flame = sArena->flames[nearest];
    flame.y += 15.0f;
    keese->maxAltitude = std::max(keese->maxAltitude, flame.y + 20.0f);
    if (Math_Vec3f_DistXYZ(&actor->world.pos, &flame) < 30.0f) {
        if (IsIceFlame(nearest)) {
            actor->params = KEESE_ICE_FLY;
            keese->collider.elements[0].info.toucher.effect = 2; // Ice
            keese->auraType = 2;                                 // KEESE_AURA_ICE
            actor->naviEnemyId = 0x56;                           // Ice Keese
        } else {
            actor->params = KEESE_FIRE_FLY;
            keese->collider.elements[0].info.toucher.effect = 1; // Fire
            keese->auraType = 1;                                 // KEESE_AURA_FIRE
            keese->onFire = true;
            actor->naviEnemyId = 0x11; // Fire Keese
        }
        sTorchKeese.erase(entry);
        return;
    }
    Math_ScaledStepToS(&actor->shape.rot.y, Math_Vec3f_Yaw(&actor->world.pos, &flame), 0x300);
    Math_ScaledStepToS(&actor->shape.rot.x, Math_Vec3f_Pitch(&actor->world.pos, &flame) + 0x1554, 0x100);
}

static void OnActorUpdate(void* refActor) {
    Actor* actor = static_cast<Actor*>(refActor);
    ArenaShop::OnActorUpdate(actor);
    if (actor->id == ACTOR_EN_FIREFLY && InArenaScene(gPlayState)) {
        UpdateTorchKeese(actor);
    }
    auto entry = sWaveEnemies.find(actor);
    if (entry == sWaveEnemies.end() || !entry->second.hyper) {
        return;
    }
    // The same second update as Hyper Enemies (HyperEnemies.cpp), only for the Hyper enemies of the wave.
    if (!Player_InBlockingCsMode(gPlayState, GET_PLAYER(gPlayState))) {
        GameInteractor::RawAction::UpdateActor(actor);
    }
}

// Actor_Kill clears update, and the deletion comes in the next frame. When the scene unloads, the game deletes the
// actors without Actor_Kill: those enemies give no rupees.
static void OnActorDestroy(Actor* actor) {
    ArenaShop::OnActorDestroy(actor);
    sTorchKeese.erase(actor);
    auto entry = sWaveEnemies.find(actor);
    if (entry == sWaveEnemies.end()) {
        return;
    }
    if (actor->update == NULL && !sDead) {
        Rupees_ChangeBy(ArenaRules::KillReward(entry->second.level, entry->second.hyper));
    }
    sWaveEnemies.erase(entry);
}

// Draws the fire ring of Ganon (BossGanon2 draw of the ring, z_boss_ganon2.c), so the player sees the boundary.
// The change from one sky phase to the next takes about 4 seconds.
static constexpr f32 kTintStep = 255.0f / (4.0f * 20.0f);

static void UpdateSkyTint(PlayState* play) {
    const SkyTint& target = sSkyTints[ArenaRules::SkyPhaseOfWave(sDirector.Wave())];
    const u8 world[3] = { target.world.r, target.world.g, target.world.b };
    const u8 sky[3] = { target.sky.r, target.sky.g, target.sky.b };
    if (sEliteFlashFrames > 0) {
        // The red flash of an elite wave: the sky goes red at once, and then back to its phase.
        if (sEliteFlashFrames == kEliteFlashFrames) {
            sSkyTint[0] = 255.0f;
            sSkyTint[1] = sSkyTint[2] = 40.0f;
        }
        sEliteFlashFrames--;
    }
    for (int i = 0; i < 3; i++) {
        Math_StepToF(&sWorldTint[i], world[i], kTintStep);
        Math_StepToF(&sSkyTint[i], sky[i], sEliteFlashFrames > 0 ? 0.0f : kTintStep * 3.0f);
        // Link and the enemies get the light of the actors, not the vertex colors of the scene. Make it darker too.
        play->envCtx.adjAmbientColor[i] = static_cast<s16>((sWorldTint[i] - 255.0f) * 0.35f);
        play->envCtx.adjLight1Color[i] = static_cast<s16>((sWorldTint[i] - 255.0f) * 0.5f);
        // The fog takes the tint of the sky, so the far stands go into the color of the sky.
        f32 fog = play->envCtx.lightSettings.fogColor[i];
        play->envCtx.adjFogColor[i] = static_cast<s16>(fog * (sSkyTint[i] / 255.0f) - fog);
    }
    Math_StepToS(&play->envCtx.adjFogNear, target.fogNear, 1);
}

static Gfx* TintDisplayList(PlayState* play, const f32 tint[3]) {
    Gfx* dl = static_cast<Gfx*>(Graph_Alloc(play->state.gfxCtx, 2 * sizeof(Gfx)));
    gDPSetPrimColor(&dl[0], 0, 0, static_cast<u8>(tint[0]), static_cast<u8>(tint[1]), static_cast<u8>(tint[2]), 255);
    gSPEndDisplayList(&dl[1]);
    return dl;
}

// The display lists of the scene call segments 8 and 9 before each material. Set them before the room draws.
static void SetSkyTintSegments() {
    PlayState* play = gPlayState;
    if (!InArenaScene(play) || !sArena->skyPhases) {
        return;
    }
    OPEN_DISPS(play->state.gfxCtx);
    gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)TintDisplayList(play, sWorldTint));
    gSPSegment(POLY_OPA_DISP++, 0x09, (uintptr_t)TintDisplayList(play, sSkyTint));
    gSPSegment(POLY_XLU_DISP++, 0x08, (uintptr_t)TintDisplayList(play, sWorldTint));
    gSPSegment(POLY_XLU_DISP++, 0x09, (uintptr_t)TintDisplayList(play, sSkyTint));
    CLOSE_DISPS(play->state.gfxCtx);
}

// From wave 30 the enemies hurt more (ArenaRules::DamageScale). Health_ChangeBy already took the damage of the game,
// so this takes only the rest. Health_ChangeBy checks the death after this hook.
static void ScaleDamage(int16_t amount) {
    if (amount >= 0 || !InArenaScene(gPlayState) || sDead) {
        return;
    }
    float scale = ArenaRules::DamageScale(sDirector.Wave());
    if (scale <= 1.0f) {
        return;
    }
    s16 extra = static_cast<s16>(amount * (scale - 1.0f) - 0.5f);
    gSaveContext.health = std::max(0, gSaveContext.health + extra);
}

static void UpdateGates() {
    if (sArena->gates == nullptr) {
        return;
    }
    for (int i = 0; i < sArena->gateCount && i < static_cast<int>(ARRAY_COUNT(sGateOpen)); i++) {
        if (sGateOpenFrames[i] > 0) {
            sGateOpenFrames[i]--;
        }
        Math_StepToF(&sGateOpen[i], sGateOpenFrames[i] > 0 ? 1.0f : 0.0f, kGateStep);
    }
}

// Embers go up from the braziers. Each frame, at most one ember: the effects of the game are small sprites.
static void SpawnEmbers(PlayState* play) {
    if (sArena->flameCount == 0 || (play->gameplayFrames % 3) != 0) {
        return;
    }
    const Vec3f& flame = sArena->flames[static_cast<int>(Rand_ZeroOne() * sArena->flameCount) % sArena->flameCount];
    Vec3f pos = { flame.x + Rand_CenteredFloat(12.0f), flame.y + 10.0f, flame.z + Rand_CenteredFloat(12.0f) };
    Vec3f velocity = { Rand_CenteredFloat(0.6f), 1.2f + Rand_ZeroOne(), Rand_CenteredFloat(0.6f) };
    Vec3f accel = { 0.0f, 0.02f, 0.0f };
    Color_RGBA8 prim = { 255, 220, 120, 255 };
    Color_RGBA8 env = { 255, 90, 0, 0 };
    EffectSsKiraKira_SpawnSmall(play, &pos, &velocity, &accel, &prim, &env);
}

static void DrawGateBars() {
    PlayState* play = gPlayState;
    if (!InArenaScene(play) || sArena->gates == nullptr) {
        return;
    }
    Gfx_SetupDL_25Opa(play->state.gfxCtx);
    OPEN_DISPS(play->state.gfxCtx);
    // The bars call the tint segments 8 and 9, like the room. The actors draw before the bars and use segment 8 for
    // their own textures (the eyes of Link, for example), so set the segments again.
    gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)TintDisplayList(play, sWorldTint));
    gSPSegment(POLY_OPA_DISP++, 0x09, (uintptr_t)TintDisplayList(play, sSkyTint));
    for (int i = 0; i < sArena->gateCount && i < static_cast<int>(ARRAY_COUNT(sGateOpen)); i++) {
        const ArenaGate& gate = sArena->gates[i];
        Matrix_Translate(gate.bars.x, sArena->center.y - sGateOpen[i] * kGateBarsDrop, gate.bars.z, MTXMODE_NEW);
        Matrix_RotateY(gate.yaw * (static_cast<f32>(M_PI) / 32768.0f), MTXMODE_APPLY);
        gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gSPDisplayList(POLY_OPA_DISP++, (Gfx*)sArena->gateBarsDL);
    }
    CLOSE_DISPS(play->state.gfxCtx);
}

static void DrawGanonFireRing() {
    PlayState* play = gPlayState;
    if (!InArenaScene(play) || sArena->sceneNum != SCENE_GANON_BOSS) {
        return;
    }

    Gfx_SetupDL_25Xlu(play->state.gfxCtx);
    OPEN_DISPS(play->state.gfxCtx);
    Matrix_Push();
    gDPPipeSync(POLY_XLU_DISP++);
    gSPSegment(POLY_XLU_DISP++, 0x08,
               (uintptr_t)Gfx_TwoTexScrollEx(play->state.gfxCtx, 0, (s32)play->gameplayFrames, 0, 32, 64, 1,
                                             -play->gameplayFrames * 2, -play->gameplayFrames * 8, 32, 32, 1, 0, -2,
                                             -8));
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, 255, 200, 0, 255);
    gDPSetEnvColor(POLY_XLU_DISP++, 255, 0, 0, 128);
    Matrix_Translate(sArena->center.x, sArena->center.y, sArena->center.z, MTXMODE_NEW);
    Matrix_Scale(0.098000005f, 0.1f, 0.098000005f, MTXMODE_APPLY);
    gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)gGanonFireRingDL);
    Matrix_Pop();
    CLOSE_DISPS(play->state.gfxCtx);
}

static void OnVanillaBehavior(GIVanillaBehavior id, bool* should, va_list originalArgs) {
    va_list args;
    va_copy(args, originalArgs);

    switch (id) {
        // Remove the boss, its blue warp, and the pots, grass, and chests of the scene.
        case VB_SPAWN_ACTOR_ENTRY: {
            va_arg(args, ActorContext*);
            ActorEntry* actorEntry = va_arg(args, ActorEntry*);
            va_arg(args, PlayState*);
            Actor** actor = va_arg(args, Actor**);
            if (IsRubbleInTheArena(actorEntry->id, actorEntry->params)) {
                *actor = NULL;
                *should = false;
                break;
            }
            switch (actorEntry->id) {
                case ACTOR_BOSS_GANONDROF:
                case ACTOR_BOSS_GANON2:
                case ACTOR_EN_ZL3:
                case ACTOR_DOOR_WARP1:
                case ACTOR_ITEM_B_HEART:
                case ACTOR_EN_KUSA:
                case ACTOR_OBJ_TSUBO:
                case ACTOR_EN_BOX:
                    SPDLOG_INFO("[ARENA] Remove scene actor {:#x}", actorEntry->id);
                    *actor = NULL;
                    *should = false;
                    break;
                default:
                    break;
            }
            break;
        }
        // Skip the "Save?" window when the player presses B in the pause menu.
        case VB_CLOSE_PAUSE_MENU: {
            if (CHECK_BTN_ALL(gPlayState->state.input[0].press.button, BTN_B)) {
                *should = true;
            }
            break;
        }
        // When Link dies, keep the result, and go to the "Continue?" screen immediately.
        case VB_TRANSITION_TO_SAVE_SCREEN_ON_DEATH: {
            PauseContext* pauseCtx = va_arg(args, PauseContext*);
            pauseCtx->state = 0xF;
            *should = false;
            if (!sDead) {
                sDead = true;
                sDeathWave = sDirector.Wave();
                char* time = GameplayStats_GetCurrentTime();
                snprintf(sDeathTime, sizeof(sDeathTime), "%s", time);
                free(time);
                // Stops the timer.
                gSaveContext.ship.stats.gameComplete = true;
            }
            break;
        }
        // Show "No" two times, because the player cannot continue.
        case VB_RENDER_YES_ON_CONTINUE_PROMPT: {
            Gfx** disp = va_arg(args, Gfx**);
            *disp = KaleidoScope_QuadTextureIA8(*disp, sContinuePromptNoTexs[TextLanguage()], 48, 16, 12);
            *should = false;
            break;
        }
        // After the death, Arena_Draw shows the time.
        case VB_SHOW_GAMEPLAY_TIMER: {
            *should = !sDead;
            break;
        }
        // The scrubs of the shop give the item without the get item animation (ArenaShop.cpp).
        case VB_GIVE_ITEM_FROM_BUSINESS_SCRUB: {
            void* scrub = va_arg(args, void*);
            ArenaShop::OnGiveItemFromScrub(scrub, should);
            break;
        }
        case VB_BE_ABLE_TO_SAVE:
        case VB_BE_ABLE_TO_OPEN_DOORS:
        case VB_SPAWN_BLUE_WARP:
        case VB_SPAWN_HEART_CONTAINER: {
            *should = false;
            break;
        }
        default:
            break;
    }

    va_end(args);
}

// The texture is the alpha of the color of the primitive, as in Interface_DrawTotalGameplayTimer.
static void SetupTextDraw(GraphicsContext* gfxCtx) {
    Gfx_SetupDL_39Overlay(gfxCtx);
    OPEN_DISPS(gfxCtx);
    gDPSetCombineLERP(OVERLAY_DISP++, 0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0, 0, 0, 0, PRIMITIVE, TEXEL0, 0,
                      PRIMITIVE, 0);
    CLOSE_DISPS(gfxCtx);
}

static f32 TextWidth(const char* text, f32 scale) {
    f32 width = 0.0f;
    for (const char* c = text; *c != '\0'; c++) {
        width += Ship_GetCharFontWidth(static_cast<u8>(*c)) * 0.8f * scale;
    }
    return width;
}

// Draws a line of the message font in OVERLAY_DISP. Interface_DrawTextLine draws in POLY_OPA_DISP, which is in the 3D
// world in VR. OVERLAY_DISP goes to the HUD, and to the flat panel when Link dies.
static void DrawTextLine(GraphicsContext* gfxCtx, const char* text, f32 x, s32 y, f32 scale, u8 r, u8 g, u8 b) {
    // R_TEXT_CHAR_SCALE of the message box is 80.
    f32 charScale = 0.8f * scale;
    s32 size = static_cast<s32>(FONT_CHAR_TEX_WIDTH * charScale);
    s32 texScale = static_cast<s32>(1024.0f / charScale);

    OPEN_DISPS(gfxCtx);
    for (const char* c = text; *c != '\0'; c++) {
        if (*c != ' ') {
            s32 left = static_cast<s32>(x);
            gDPPipeSync(OVERLAY_DISP++);
            gDPLoadTextureBlock_4b(OVERLAY_DISP++, Ship_GetCharFontTexture(static_cast<u8>(*c)), G_IM_FMT_I,
                                   FONT_CHAR_TEX_WIDTH, FONT_CHAR_TEX_HEIGHT, 0, G_TX_NOMIRROR | G_TX_CLAMP,
                                   G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
            gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 0, 0, 0, 255);
            gSPWideTextureRectangle(OVERLAY_DISP++, (left + 1) << 2, (y + 1) << 2, (left + 1 + size) << 2,
                                    (y + 1 + size) << 2, G_TX_RENDERTILE, 0, 0, texScale, texScale);
            gDPSetPrimColor(OVERLAY_DISP++, 0, 0, r, g, b, 255);
            gSPWideTextureRectangle(OVERLAY_DISP++, left << 2, y << 2, (left + size) << 2, (y + size) << 2,
                                    G_TX_RENDERTILE, 0, 0, texScale, texScale);
        }
        x += Ship_GetCharFontWidth(static_cast<u8>(*c)) * charScale;
    }
    CLOSE_DISPS(gfxCtx);
}

static void DrawCenteredLine(GraphicsContext* gfxCtx, const char* text, s32 y, f32 scale, u8 r, u8 g, u8 b) {
    DrawTextLine(gfxCtx, text, SCREEN_WIDTH / 2.0f - TextWidth(text, scale) / 2.0f, y, scale, r, g, b);
}

// The hooks stay registered from the boot, and each hook checks IS_ARENA. Do not register them in an OnLoadGame hook:
// other OnLoadGame hooks register OnLoadGame hooks while GameInteractor runs them, and then it can skip a hook.
static void RegisterArena() {
    GameInteractor* gi = GameInteractor::Instance;
    gi->RegisterGameHook<GameInteractor::OnLoadGame>([](int32_t fileNum) {
        // The fixes of EnemyRandomizer.cpp for enemies out of their scene.
        ShipInit::Init("IS_ARENA");
    });
    gi->RegisterGameHook<GameInteractor::OnVanillaBehavior>([](GIVanillaBehavior id, bool* should, va_list args) {
        if (IS_ARENA) {
            OnVanillaBehavior(id, should, args);
        }
    });
    gi->RegisterGameHook<GameInteractor::OnSceneInit>([](s16 sceneNum) {
        if (IS_ARENA) {
            RestartWave();
        }
    });
    gi->RegisterGameHook<GameInteractor::OnPlayerUpdate>([]() {
        if (IS_ARENA) {
            OnPlayerUpdate();
        }
    });
    gi->RegisterGameHook<GameInteractor::OnActorInit>([](void* actor) {
        if (IS_ARENA) {
            OnActorInit(actor);
        }
    });
    gi->RegisterGameHook<GameInteractor::OnActorUpdate>([](void* actor) {
        if (IS_ARENA) {
            OnActorUpdate(actor);
        }
    });
    gi->RegisterGameHook<GameInteractor::OnActorDestroy>([](void* refActor) {
        if (IS_ARENA) {
            OnActorDestroy(static_cast<Actor*>(refActor));
        }
    });
    gi->RegisterGameHook<GameInteractor::OnOpenText>([](uint16_t* textId, bool* loadFromMessageTable) {
        if (IS_ARENA) {
            ArenaShop::OnOpenText(textId, loadFromMessageTable);
        }
    });
    gi->RegisterGameHook<GameInteractor::OnPlayerHealthChange>([](int16_t amount) {
        if (IS_ARENA) {
            ScaleDamage(amount);
        }
    });
    gi->RegisterGameHook<GameInteractor::OnPlayDrawBegin>([]() {
        if (IS_ARENA) {
            SetSkyTintSegments();
        }
    });
    gi->RegisterGameHook<GameInteractor::OnPlayDrawEnd>([]() {
        if (IS_ARENA) {
            DrawGanonFireRing();
            DrawGateBars();
            if (InArenaScene(gPlayState)) {
                ArenaShop::Draw(gPlayState);
            }
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterArena);

// The arena that the player selected in the quest menu. It stays selected for the next run.
static int sSelectedScene = 0;

extern "C" void Arena_SelectNextScene(int step) {
    int count = ARRAY_COUNT(sArenaScenes);
    sSelectedScene = ((sSelectedScene + step) % count + count) % count;
}

extern "C" const char* Arena_GetSelectedSceneName(void) {
    return sArenaScenes[sSelectedScene].name;
}

extern "C" const char* Arena_GetScenePath(int sceneNum) {
    if (!IS_ARENA || sArena == nullptr || sArena->sceneNum != sceneNum) {
        return nullptr;
    }
    return sArena->resourcePath;
}

extern "C" void Arena_InitSave(void) {
    // Link, for the few text boxes. The player does not enter a name.
    static const u8 sPlayerName[] = { 0x15, 0x2C, 0x31, 0x2E, 0x3E, 0x3E, 0x3E, 0x3E };
    memcpy(gSaveContext.playerName, sPlayerName, sizeof(sPlayerName));

    sArena = &sArenaScenes[sSelectedScene];

    gSaveContext.ship.quest.id = QUEST_ARENA;
    gSaveContext.entranceIndex = sArena->entrance;
    gSaveContext.cutsceneIndex = 0;
    gSaveContext.linkAge = LINK_AGE_ADULT;
    // Without this flag, the first entrance to the scene of Ganon plays the collapse of the castle.
    Flags_SetEventChkInf(EVENTCHKINF_WATCHED_GANONS_CASTLE_COLLAPSE_CAUGHT_BY_GERUDO);

    // Issue #169: Link starts with little equipment, and buys the rest in the shop. 6 hearts, no magic.
    gSaveContext.healthCapacity = gSaveContext.health = 6 * 16;
    gSaveContext.isMagicAcquired = false;
    gSaveContext.isDoubleMagicAcquired = false;
    gSaveContext.isDoubleDefenseAcquired = false;
    gSaveContext.inventory.defenseHearts = 0;
    gSaveContext.magicLevel = 0;
    gSaveContext.magic = 0;

    // The bow only. No bombs, Deku Nuts, longshot, Megaton Hammer, spells, magic arrows, masks, or bottles.
    for (int i = 0; i < ARRAY_COUNT(gSaveContext.inventory.items); i++) {
        gSaveContext.inventory.items[i] = ITEM_NONE;
    }
    gSaveContext.inventory.items[SLOT_BOW] = ITEM_BOW;
    for (int i = 0; i < ARRAY_COUNT(gSaveContext.inventory.ammo); i++) {
        gSaveContext.inventory.ammo[i] = 0;
    }
    // The first quiver: 30 arrows, full.
    Inventory_ChangeUpgrade(UPG_QUIVER, 1);
    Inventory_ChangeUpgrade(UPG_BOMB_BAG, 0);
    Inventory_ChangeUpgrade(UPG_NUTS, 0);
    AMMO(ITEM_BOW) = CUR_CAPACITY(UPG_QUIVER);

    // The rupees of the enemies buy the items. The largest wallet: 999 rupees.
    Inventory_ChangeUpgrade(UPG_WALLET, 3);
    gSaveContext.rupees = 0;

    gSaveContext.inventory.equipment = 0;
    gSaveContext.inventory.equipment |= OWNED_EQUIP_FLAG(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_MASTER);
    gSaveContext.bgsFlag = false;
    gSaveContext.inventory.equipment |= OWNED_EQUIP_FLAG(EQUIP_TYPE_SHIELD, EQUIP_INV_SHIELD_HYLIAN);
    gSaveContext.inventory.equipment |= OWNED_EQUIP_FLAG(EQUIP_TYPE_TUNIC, EQUIP_INV_TUNIC_KOKIRI);
    gSaveContext.inventory.equipment |= OWNED_EQUIP_FLAG(EQUIP_TYPE_BOOTS, EQUIP_INV_BOOTS_KOKIRI);

    // B: the Master Sword. C buttons: the bow. The player puts the items of the shop on the C buttons.
    static const u8 sButtonItems[] = { ITEM_SWORD_MASTER, ITEM_BOW };
    static const u8 sCButtonSlots[] = { SLOT_BOW };
    for (int i = 0; i < ARRAY_COUNT(gSaveContext.equips.buttonItems); i++) {
        gSaveContext.equips.buttonItems[i] = i < ARRAY_COUNT(sButtonItems) ? sButtonItems[i] : ITEM_NONE;
    }
    for (int i = 0; i < ARRAY_COUNT(gSaveContext.equips.cButtonSlots); i++) {
        gSaveContext.equips.cButtonSlots[i] = i < ARRAY_COUNT(sCButtonSlots) ? sCButtonSlots[i] : SLOT_NONE;
    }
    Inventory_ChangeEquipment(EQUIP_TYPE_SWORD, EQUIP_VALUE_SWORD_MASTER);
    Inventory_ChangeEquipment(EQUIP_TYPE_SHIELD, EQUIP_VALUE_SHIELD_HYLIAN);
    Inventory_ChangeEquipment(EQUIP_TYPE_TUNIC, EQUIP_VALUE_TUNIC_KOKIRI);
    Inventory_ChangeEquipment(EQUIP_TYPE_BOOTS, EQUIP_VALUE_BOOTS_KOKIRI);

    ResetRun();
    // The OnLoadGame hook also does this, but GameInteractor can skip it (RegisterArena).
    ShipInit::Init("IS_ARENA");
}

extern "C" void Arena_Draw(PlayState* play) {
    if (!IS_ARENA || !InArenaScene(play)) {
        return;
    }

    char line[64];
    const char* waveText = sWaveText[TextLanguage()];

    if (sDead) {
        SetupTextDraw(play->state.gfxCtx);
        // One line above the GAME OVER title of the game.
        snprintf(line, sizeof(line), "%s %d   %s", waveText, sDeathWave, sDeathTime);
        DrawCenteredLine(play->state.gfxCtx, line, 40, 1.5f, 255, 200, 50);
        return;
    }

    if (play->pauseCtx.state != 0) {
        return;
    }

    SetupTextDraw(play->state.gfxCtx);

    // One line below the gameplay timer (Interface_DrawTotalGameplayTimer, y 73). The wrist HUD shows only y 0 to 100
    // of this area (kWristHudStatusTop in vr_openxr.cpp), so a second line is not visible.
    if (sDirector.InShop()) {
        snprintf(line, sizeof(line), "%s %d   %s", waveText, sDirector.Wave(), sShopText[TextLanguage()]);
    } else if (sDirector.InPause()) {
        snprintf(line, sizeof(line), "%s %d", waveText, sDirector.Wave());
    } else {
        snprintf(line, sizeof(line), "%s %d   %s: %d", waveText, sDirector.Wave(), sEnemiesLeftText[TextLanguage()],
                 sDirector.EnemiesLeft(CountAliveEnemies()));
    }
    DrawTextLine(play->state.gfxCtx, line, OTRGetRectDimensionFromLeftEdge(24), 87, 0.9f, 255, 255, 255);

    if (sDirector.InPause()) {
        if (ArenaRules::IsEliteWave(sDirector.Wave())) {
            DrawCenteredLine(play->state.gfxCtx, sEliteText[TextLanguage()], 40, 2.0f, 255, 60, 40);
        }
        snprintf(line, sizeof(line), "%s %d", waveText, sDirector.Wave());
        DrawCenteredLine(play->state.gfxCtx, line, 70, 2.5f, 255, 200, 50);
        snprintf(line, sizeof(line), "%d", sDirector.PauseSecondsLeft());
        DrawCenteredLine(play->state.gfxCtx, line, 115, 2.0f, 255, 255, 255);
    }
}
