#pragma once

// Pure rules of ARENA (Arena.cpp): the curve of the waves, the wave director, the spawn points, the rupees, and the
// catalog of the shop (ArenaShop.cpp). No game types, so
// the host tests in port/soh/tests/arena/ArenaRulesTests.cpp can build it alone.

#include <cmath>
#include <vector>

namespace ArenaRules {

constexpr int kLevels = 4;
constexpr int kMaxAlive = 10;
// The game logic runs 20 times each second (R_UPDATE_RATE 3).
constexpr int kFramesPerSecond = 20;
// At the start, and when the scene loads again, the player needs time to get ready. Between waves the player is ready.
constexpr int kStartPauseFrames = 10 * kFramesPerSecond;
constexpr int kWavePauseFrames = 5 * kFramesPerSecond;

// The enemies of a wave: the number of each level, and how many of them are Hyper. Index 0 is level 1.
struct WaveSpec {
    int count[kLevels];
    int hyper[kLevels];

    int Total() const {
        return count[0] + count[1] + count[2] + count[3];
    }
};

// The curve of issue #115, one row for each wave. From wave 22, all waves are the last row.
constexpr WaveSpec kCurve[] = {
    { { 4, 0, 0, 0 }, { 0, 0, 0, 0 } },   // 1
    { { 5, 0, 0, 0 }, { 0, 0, 0, 0 } },   // 2
    { { 6, 0, 0, 0 }, { 0, 0, 0, 0 } },   // 3
    { { 4, 3, 0, 0 }, { 0, 0, 0, 0 } },   // 4
    { { 4, 4, 0, 0 }, { 0, 0, 0, 0 } },   // 5
    { { 3, 6, 0, 0 }, { 0, 0, 0, 0 } },   // 6
    { { 3, 4, 3, 0 }, { 1, 1, 0, 0 } },   // 7
    { { 3, 4, 4, 0 }, { 2, 1, 0, 0 } },   // 8
    { { 3, 4, 5, 0 }, { 2, 1, 1, 0 } },   // 9
    { { 3, 4, 5, 1 }, { 3, 2, 1, 0 } },   // 10
    { { 3, 5, 5, 1 }, { 3, 3, 2, 0 } },   // 11
    { { 3, 5, 6, 1 }, { 3, 3, 2, 0 } },   // 12
    { { 3, 5, 7, 1 }, { 3, 4, 3, 0 } },   // 13
    { { 3, 6, 7, 1 }, { 3, 5, 4, 1 } },   // 14
    { { 3, 6, 8, 1 }, { 3, 5, 6, 1 } },   // 15
    { { 3, 6, 8, 2 }, { 3, 6, 6, 1 } },   // 16
    { { 3, 6, 9, 2 }, { 3, 6, 8, 1 } },   // 17
    { { 3, 7, 9, 2 }, { 3, 7, 9, 1 } },   // 18
    { { 3, 7, 10, 2 }, { 3, 7, 10, 2 } }, // 19
    { { 3, 7, 11, 2 }, { 3, 7, 11, 2 } }, // 20
    { { 3, 8, 11, 2 }, { 3, 8, 11, 2 } }, // 21
    { { 3, 8, 12, 2 }, { 3, 8, 12, 2 } }, // 22 and more
};
constexpr int kCurveWaves = sizeof(kCurve) / sizeof(kCurve[0]);

inline WaveSpec GetWave(int wave) {
    if (wave < 1) {
        wave = 1;
    }
    return kCurve[(wave > kCurveWaves ? kCurveWaves : wave) - 1];
}

// An elite wave comes each 5 waves. All its enemies come at the same time from all the gates (an ambush), and its
// enemies are Hyper. From wave 10, it has named enemies of level 4.
constexpr int kEliteEveryWaves = 5;

inline bool IsEliteWave(int wave) {
    return wave > 0 && wave % kEliteEveryWaves == 0;
}

// The enemies of level 4, in the order of the level 4 table of the game (sLevel4 in Arena.cpp).
enum LevelFourEnemy { kIronKnuckleBlack, kIronKnuckleWhite, kDarkLink, kLevelFourEnemies };

// The enemies of an elite wave. The named enemies of level 4 replace count[3].
struct EliteSpec {
    WaveSpec wave;
    int darkLinks;
    int ironKnuckles;
};

inline EliteSpec GetEliteWave(int wave) {
    EliteSpec elite = {};
    if (wave <= 5) {
        elite.wave = { { 0, 7, 0, 0 }, { 0, 7, 0, 0 } };
    } else if (wave <= 10) {
        elite.wave = { { 0, 0, 4, 1 }, { 0, 0, 4, 0 } };
        elite.darkLinks = 1;
    } else if (wave <= 15) {
        elite.wave = { { 0, 0, 4, 2 }, { 0, 0, 4, 0 } };
        elite.ironKnuckles = 2;
    } else if (wave <= 20) {
        elite.wave = { { 0, 0, 5, 2 }, { 0, 0, 5, 0 } };
        elite.darkLinks = 1;
        elite.ironKnuckles = 1;
    } else {
        // One more enemy of level 4 in each elite wave: 3 in wave 25, 4 in wave 30. Two Dark Links from wave 45. More
        // Dark Links at the same time is chaos, not a fight.
        int levelFour = 2 + (wave - 20) / kEliteEveryWaves;
        elite.darkLinks = wave >= 45 ? 2 : 1;
        elite.ironKnuckles = levelFour - elite.darkLinks;
        elite.wave = { { 0, 0, 4, levelFour }, { 0, 0, 4, 0 } };
    }
    return elite;
}

// The enemies of the waves after wave 35 also come from all the gates at the same time.
constexpr int kAmbushFromWave = 35;

inline bool IsAmbushWave(int wave) {
    return IsEliteWave(wave) || wave >= kAmbushFromWave;
}

// The damage to Link, as a multiple of the damage of the game: 1.5 from wave 30, 2 from wave 40, and 0.25 more in
// each elite wave from wave 50.
inline float DamageScale(int wave) {
    if (wave >= 50) {
        return 2.0f + 0.25f * ((wave - 45) / kEliteEveryWaves);
    }
    if (wave >= 40) {
        return 2.0f;
    }
    if (wave >= 30) {
        return 1.5f;
    }
    return 1.0f;
}

// The rupees for a dead wave enemy, for levels 1 to 4. A Hyper enemy gives 2 times the value.
constexpr int kKillRupees[kLevels] = { 5, 10, 20, 50 };

inline int KillReward(int level, bool hyper) {
    return kKillRupees[level] * (hyper ? 2 : 1);
}

// Shop N opens after wave N.
constexpr int kShopEveryWaves = 1;

inline bool IsShopAfterWave(int wave) {
    return wave > 0 && wave % kShopEveryWaves == 0;
}

// Shop items (#169).
enum class ShopItem {
    RedPotion,
    GreenPotion,
    RecoveryHearts,
    Arrows,
    Bombs,
    HylianShield,
    HeartContainer,
    BombBag,
    MirrorShield,
    DekuNuts,
    MagicDinsFire,
    Longshot,
    MegatonHammer,
    HoverBoots,
    BiggoronSword,
    FireArrows,
    IceArrows,
    LightArrows,
    NayrusLove,
    DoubleDefense,
    DoubleMagic,
    Count,
};
constexpr int kShopItemCount = static_cast<int>(ShopItem::Count);
constexpr int kMaxHearts = 20;

// Healing and ammo sell again and again. Gear sells one time in each shop.
enum class ShopStall {
    Healing,
    Ammo,
    Gear,
};
constexpr int kStallCount = 3;

// What an item needs before the shop sells it.
enum class ShopNeed {
    Nothing,
    Magic,
    BombBag,
    NoShield,
};

struct ShopItemSpec {
    ShopItem item;
    ShopStall stall;
    // Gear only. Tier N starts in kTierFirstShop[N - 1].
    int tier;
    // Base price.
    int price;
    ShopNeed need;
};

constexpr ShopItemSpec kShopItems[kShopItemCount] = {
    { ShopItem::RedPotion, ShopStall::Healing, 0, 40, ShopNeed::Nothing },
    { ShopItem::GreenPotion, ShopStall::Healing, 0, 30, ShopNeed::Magic },
    { ShopItem::RecoveryHearts, ShopStall::Healing, 0, 15, ShopNeed::Nothing },
    { ShopItem::Arrows, ShopStall::Ammo, 0, 20, ShopNeed::Nothing },
    { ShopItem::Bombs, ShopStall::Ammo, 0, 30, ShopNeed::BombBag },
    { ShopItem::HylianShield, ShopStall::Gear, 1, 30, ShopNeed::NoShield },
    { ShopItem::HeartContainer, ShopStall::Gear, 1, 100, ShopNeed::Nothing },
    { ShopItem::BombBag, ShopStall::Gear, 1, 60, ShopNeed::Nothing },
    { ShopItem::MirrorShield, ShopStall::Gear, 2, 120, ShopNeed::Nothing },
    { ShopItem::DekuNuts, ShopStall::Ammo, 0, 40, ShopNeed::Nothing },
    { ShopItem::MagicDinsFire, ShopStall::Gear, 2, 200, ShopNeed::Nothing },
    { ShopItem::Longshot, ShopStall::Gear, 2, 150, ShopNeed::Nothing },
    { ShopItem::MegatonHammer, ShopStall::Gear, 2, 200, ShopNeed::Nothing },
    { ShopItem::HoverBoots, ShopStall::Gear, 1, 80, ShopNeed::Nothing },
    { ShopItem::BiggoronSword, ShopStall::Gear, 3, 500, ShopNeed::Nothing },
    { ShopItem::FireArrows, ShopStall::Gear, 3, 150, ShopNeed::Magic },
    { ShopItem::IceArrows, ShopStall::Gear, 3, 150, ShopNeed::Magic },
    { ShopItem::LightArrows, ShopStall::Gear, 3, 150, ShopNeed::Magic },
    { ShopItem::NayrusLove, ShopStall::Gear, 3, 200, ShopNeed::Magic },
    { ShopItem::DoubleDefense, ShopStall::Gear, 3, 300, ShopNeed::Nothing },
    { ShopItem::DoubleMagic, ShopStall::Gear, 3, 150, ShopNeed::Magic },
};

// First shop of each gear tier.
constexpr int kTierFirstShop[] = { 1, 4, 7 };
constexpr int kTierCount = sizeof(kTierFirstShop) / sizeof(kTierFirstShop[0]);

// owns[MagicDinsFire]: Link has magic.
struct LinkState {
    bool owns[kShopItemCount] = {};
    bool hasShield = true;
    int hearts = 0;
};

inline const ShopItemSpec& GetShopItem(ShopItem item) {
    return kShopItems[static_cast<int>(item)];
}

inline bool IsGear(ShopItem item) {
    return GetShopItem(item).stall == ShopStall::Gear;
}

// Highest gear tier on sale.
inline int UnlockedTier(int shop) {
    int tier = 0;
    for (int i = 0; i < kTierCount; i++) {
        if (shop >= kTierFirstShop[i]) {
            tier = i + 1;
        }
    }
    return tier;
}

// 1 in shops 1-3, 2 in shops 4-6, 3 after.
inline int GearOfferCount(int shop) {
    return UnlockedTier(shop);
}

// Gear: +10 % in each shop. Healing and ammo: +25 % for each purchase in the same shop. Multiples of 5.
constexpr int kGearIncreasePerShop = 10;
constexpr int kSupplyIncreasePerBuy = 25;

inline int Price(ShopItem item, int shop, int boughtInShop) {
    const ShopItemSpec& spec = GetShopItem(item);
    int percent = 100;
    if (spec.stall == ShopStall::Gear) {
        percent += kGearIncreasePerShop * (shop > 1 ? shop - 1 : 0);
    } else {
        percent += kSupplyIncreasePerBuy * boughtInShop;
    }
    return (spec.price * percent + 250) / 500 * 5;
}

// Link has the need of the item, and does not have the gear.
inline bool IsOffered(ShopItem item, const LinkState& link) {
    const ShopItemSpec& spec = GetShopItem(item);
    if (item == ShopItem::HeartContainer && link.hearts >= kMaxHearts) {
        return false;
    }
    if (spec.stall == ShopStall::Gear && link.owns[static_cast<int>(item)]) {
        return false;
    }
    switch (spec.need) {
        case ShopNeed::Magic:
            return link.owns[static_cast<int>(ShopItem::MagicDinsFire)];
        case ShopNeed::BombBag:
            return link.owns[static_cast<int>(ShopItem::BombBag)];
        case ShopNeed::NoShield:
            return !link.hasShield;
        case ShopNeed::Nothing:
            break;
    }
    return true;
}

struct ShopPlan {
    std::vector<ShopItem> stalls[kStallCount];

    const std::vector<ShopItem>& Stall(ShopStall stall) const {
        return stalls[static_cast<int>(stall)];
    }
};

// Healing and ammo: all the items. An item with a need gets a scrub too: Link can buy the need in the same shop.
// Gear: GearOfferCount(shop) items at random from the unlocked tiers. Items of lastGear come only when there are
// not sufficient other items. Without a shield, the Hylian Shield comes too. random returns values in [0, 1).
template <typename Random>
ShopPlan PlanShop(int shop, const LinkState& link, const std::vector<ShopItem>& lastGear, Random& random) {
    ShopPlan plan;
    std::vector<ShopItem> fresh;
    std::vector<ShopItem> again;
    for (const ShopItemSpec& spec : kShopItems) {
        if (spec.stall != ShopStall::Gear) {
            plan.stalls[static_cast<int>(spec.stall)].push_back(spec.item);
            continue;
        }
        if (!IsOffered(spec.item, link)) {
            continue;
        }
        if (spec.item == ShopItem::HylianShield) {
            plan.stalls[static_cast<int>(ShopStall::Gear)].push_back(spec.item);
            continue;
        }
        if (spec.tier > UnlockedTier(shop)) {
            continue;
        }
        bool wasInLastShop = false;
        for (ShopItem last : lastGear) {
            wasInLastShop = wasInLastShop || last == spec.item;
        }
        (wasInLastShop ? again : fresh).push_back(spec.item);
    }

    std::vector<ShopItem>& gear = plan.stalls[static_cast<int>(ShopStall::Gear)];
    for (int i = 0; i < GearOfferCount(shop); i++) {
        std::vector<ShopItem>& pool = fresh.empty() ? again : fresh;
        if (pool.empty()) {
            break;
        }
        int index = static_cast<int>(random() * pool.size());
        index = index < static_cast<int>(pool.size()) ? index : static_cast<int>(pool.size()) - 1;
        gear.push_back(pool[index]);
        pool.erase(pool.begin() + index);
    }
    return plan;
}

// The rupees when all the enemies of a wave are dead.
// An elite wave gives 3 times the bonus.
inline int WaveBonus(int wave) {
    return 10 * wave * (IsEliteWave(wave) ? 3 : 1);
}

struct SpawnRequest {
    int level; // 0 to 3
    bool hyper;
    // For level 4: a LevelFourEnemy, or -1 for a random enemy of the level.
    int enemy = -1;
};

// Starts the waves, and tells the game when to spawn an enemy. The game calls Tick one time each game frame.
class Director {
  public:
    void Start() {
        StartAt(1);
    }

    // Starts at a later wave. For the tests.
    void StartAt(int wave) {
        mWave = wave;
        mInShop = false;
        BeginPause(kStartPauseFrames);
    }

    // The scene loaded again, and the enemies of the wave are gone. The wave starts again after a pause. In the shop,
    // the shop continues.
    void RestartWave() {
        if (!mInShop) {
            BeginPause(kStartPauseFrames);
        }
    }

    // The shop has no time limit. The player starts the next wave.
    bool InShop() const {
        return mInShop;
    }

    int ShopNumber() const {
        return (mWave - 1) / kShopEveryWaves;
    }

    void LeaveShop() {
        if (mInShop) {
            mInShop = false;
            BeginPause(kWavePauseFrames);
        }
    }

    int Wave() const {
        return mWave;
    }

    bool InPause() const {
        return mPauseFramesLeft > 0;
    }

    // Rounds up, so the countdown shows 10, 9, ..., 1.
    int PauseSecondsLeft() const {
        return (mPauseFramesLeft + kFramesPerSecond - 1) / kFramesPerSecond;
    }

    // The enemies of the wave that the player must kill: the enemies that are alive and the enemies to spawn.
    int EnemiesLeft(int alive) const {
        return Remaining() + alive;
    }

    // alive: the number of wave enemies that are alive now. Returns true and sets request when the game must spawn
    // an enemy in this frame. The game spawns a maximum of one enemy in each frame.
    bool Tick(int alive, SpawnRequest* request) {
        if (mInShop) {
            return false;
        }
        if (mPauseFramesLeft > 0) {
            mPauseFramesLeft--;
            if (mPauseFramesLeft == 0) {
                BeginWave();
            }
            return false;
        }

        if (Remaining() == 0) {
            if (alive == 0) {
                mInShop = IsShopAfterWave(mWave);
                mWave++;
                if (!mInShop) {
                    BeginPause(kWavePauseFrames);
                }
            }
            return false;
        }

        if (alive >= kMaxAlive) {
            return false;
        }

        *request = Next();
        return true;
    }

    // The game could not spawn the enemy of the request. The director asks for it again in a later frame.
    void Requeue(const SpawnRequest& request) {
        mPending[request.level]++;
        if (request.hyper) {
            mPendingHyper[request.level]++;
        }
        if (request.enemy >= 0) {
            mNamed.insert(mNamed.begin(), request.enemy);
        }
    }

  private:
    void BeginPause(int frames) {
        mPauseFramesLeft = frames;
        for (int level = 0; level < kLevels; level++) {
            mPending[level] = 0;
            mPendingHyper[level] = 0;
        }
        mNamed.clear();
    }

    void BeginWave() {
        WaveSpec spec = GetWave(mWave);
        mNamed.clear();
        if (IsEliteWave(mWave)) {
            EliteSpec elite = GetEliteWave(mWave);
            spec = elite.wave;
            // The Dark Links come first, then the Iron Knuckles, black and white in turn.
            for (int i = 0; i < elite.darkLinks; i++) {
                mNamed.push_back(kDarkLink);
            }
            for (int i = 0; i < elite.ironKnuckles; i++) {
                mNamed.push_back(i % 2 == 0 ? kIronKnuckleBlack : kIronKnuckleWhite);
            }
        }
        for (int level = 0; level < kLevels; level++) {
            mPending[level] = spec.count[level];
            mPendingHyper[level] = spec.hyper[level];
        }
        mNextLevel = 0;
    }

    int Remaining() const {
        return mPending[0] + mPending[1] + mPending[2] + mPending[3];
    }

    // Takes the levels in turn, so the enemies of each level come during all the wave. In a level, the normal enemies
    // come first and the Hyper enemies last.
    SpawnRequest Next() {
        while (mPending[mNextLevel] == 0) {
            mNextLevel = (mNextLevel + 1) % kLevels;
        }
        SpawnRequest request;
        request.level = mNextLevel;
        request.hyper = mPendingHyper[mNextLevel] == mPending[mNextLevel];
        request.enemy = -1;
        if (mNextLevel == kLevels - 1 && !mNamed.empty()) {
            request.enemy = mNamed.front();
            mNamed.erase(mNamed.begin());
        }
        mPending[mNextLevel]--;
        if (request.hyper) {
            mPendingHyper[mNextLevel]--;
        }
        mNextLevel = (mNextLevel + 1) % kLevels;
        return request;
    }

    int mWave = 0;
    bool mInShop = false;
    int mPauseFramesLeft = 0;
    int mPending[kLevels] = {};
    int mPendingHyper[kLevels] = {};
    int mNextLevel = 0;
    // The named enemies of level 4 that the elite wave must still spawn, in order.
    std::vector<int> mNamed;
};

// A point on the floor plane: x and z of the game.
struct Point {
    float x;
    float z;
};

inline float DistanceBetween(Point a, Point b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

// Selects a random point in the circle of the arena, minDistance to maxDistance from Link. First it tries points in
// the ring around Link. If no point of the ring is in the arena, it uses the point of the arena that is nearest to the
// ring. random returns values in [0, 1).
template <typename Random>
Point PickSpawnPoint(Point center, float radius, Point link, float minDistance, float maxDistance, Random& random) {
    constexpr int kTries = 16;
    constexpr float kTwoPi = 6.2831853f;

    for (int i = 0; i < kTries; i++) {
        float r = minDistance + (maxDistance - minDistance) * random();
        float angle = kTwoPi * random();
        Point point{ link.x + r * std::cos(angle), link.z + r * std::sin(angle) };
        if (DistanceBetween(point, center) <= radius) {
            return point;
        }
    }

    Point best = center;
    float bestError = -1.0f;
    for (int i = 0; i < kTries; i++) {
        // The square root gives the same density in all the circle.
        float r = radius * std::sqrt(random());
        float angle = kTwoPi * random();
        Point point{ center.x + r * std::cos(angle), center.z + r * std::sin(angle) };
        float distance = DistanceBetween(point, link);
        float error =
            distance < minDistance ? minDistance - distance : (distance > maxDistance ? distance - maxDistance : 0.0f);
        if (bestError < 0.0f || error < bestError) {
            best = point;
            bestError = error;
        }
    }
    return best;
}

// Selects the gate where the next enemy comes out. All the gates can come, so the player cannot know the gate. The
// gate that is nearest to Link and the gates nearer than minDistance do not come, so an enemy does not come out next
// to Link. random returns values in [0, 1).
template <typename Random>
int PickGate(const Point* gates, int count, Point link, float minDistance, Random& random) {
    int nearest = 0;
    for (int i = 1; i < count; i++) {
        if (DistanceBetween(gates[i], link) < DistanceBetween(gates[nearest], link)) {
            nearest = i;
        }
    }
    int candidates[16];
    int n = 0;
    for (int i = 0; i < count && n < 16; i++) {
        if (i != nearest && DistanceBetween(gates[i], link) >= minDistance) {
            candidates[n++] = i;
        }
    }
    if (n == 0) {
        for (int i = 0; i < count && n < 16; i++) {
            if (i != nearest || count == 1) {
                candidates[n++] = i;
            }
        }
    }
    int pick = static_cast<int>(random() * n);
    return candidates[pick < n ? pick : n - 1];
}

// Moves a point that is outside the circle back to the edge of the circle.
inline Point KeepInside(Point center, float radius, Point point) {
    float distance = DistanceBetween(point, center);
    if (distance <= radius) {
        return point;
    }
    float scale = radius / distance;
    return Point{ center.x + (point.x - center.x) * scale, center.z + (point.z - center.z) * scale };
}

// The wave scrub stands in front of Link, in talk range. The stalls stand on a ring: healing left, gear behind, ammo
// right. A scrub talks from 130 units (EnDns_Idle), so Link walks to a stall.
constexpr float kShopRingRadius = 200.0f;
constexpr float kStartScrubDistance = 110.0f;
constexpr float kScrubSpacing = 62.0f;

struct ShopLayout {
    Point start;
    std::vector<Point> stalls[kStallCount];
};

// The stalls on a ring around anchor. facing: the front of the ring, as a yaw in radians. Yaw 0 looks to +z.
inline ShopLayout ShopPositionsAround(Point anchor, float ring, float facing, const int counts[kStallCount]) {
    constexpr float kPi = 3.14159265f;
    // Angle of each stall from the front, in the order of ShopStall.
    constexpr float kStallAngles[kStallCount] = { kPi / 2.0f, -kPi / 2.0f, kPi };

    auto at = [&anchor, facing](float angle, float distance) {
        return Point{ anchor.x + distance * std::sin(facing + angle), anchor.z + distance * std::cos(facing + angle) };
    };

    ShopLayout layout;
    layout.start = at(0.0f, kStartScrubDistance < ring ? kStartScrubDistance : ring);
    float step = kScrubSpacing / ring;
    for (int stall = 0; stall < kStallCount; stall++) {
        int count = counts[stall];
        for (int i = 0; i < count; i++) {
            float offset = (i - (count - 1) / 2.0f) * step;
            layout.stalls[stall].push_back(at(kStallAngles[stall] + offset, ring));
        }
    }
    return layout;
}

// The shop around Link. facing: yaw of Link in radians. Yaw 0 looks to +z. Left of Link is +x.
inline ShopLayout ShopPositions(Point center, float radius, Point link, float facing, const int counts[kStallCount]) {
    float ring = kShopRingRadius < radius ? kShopRingRadius : radius;
    return ShopPositionsAround(KeepInside(center, radius - ring, link), ring, facing, counts);
}

// The shop in the center of the arena. The front of the ring looks to Link, so the start scrub stands between the
// center and Link, and the gear stall is on the far side.
inline ShopLayout ShopPositionsAtCenter(Point center, Point link, const int counts[kStallCount]) {
    float dx = link.x - center.x;
    float dz = link.z - center.z;
    float facing = (dx == 0.0f && dz == 0.0f) ? 0.0f : std::atan2(dx, dz);
    return ShopPositionsAround(center, kShopRingRadius, facing, counts);
}

// The sky of the Coliseum changes with the hardest enemies of the wave: sunset (level 1), dusk (level 2), night
// (level 3), and the blood moon (level 4).
enum SkyPhase { kSkySunset, kSkyDusk, kSkyNight, kSkyBloodMoon, kSkyPhases };

inline int SkyPhaseOfWave(int wave) {
    WaveSpec spec = GetWave(wave);
    for (int level = kLevels - 1; level > 0; level--) {
        if (spec.count[level] > 0) {
            return level;
        }
    }
    return kSkySunset;
}

} // namespace ArenaRules
