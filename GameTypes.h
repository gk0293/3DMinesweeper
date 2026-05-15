#pragma once
#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace Minesweeper3D
{
    enum class Rarity
    {
        Common,
        Rare,
        Epic,
        Legendary
    };

    enum class ItemEffect
    {
        ScoutMap,
        WardTotem,
        LanternOil,
        PuritySigil,
        PhoenixFeather,
        AlchemyHammer,
        RichesCache,
        EchoBeacon,
        HeirloomHeart,
        CartographerLens,
        MerchantSeal,
        LuckyBone,
        StarterPurse
    };

    enum EventAction
    {
        Event_None = 0,
        Event_ShrineOffer = 1,
        Event_ShrineBlood = 2,
        Event_ShrineVision = 3,
        Event_ShrineWard = 4,
        Event_ChestRelic = 5,
        Event_ChestCoins = 6,
        Event_GambleRoll = 7,
        Event_GambleLeave = 8,
        Event_GambleClaimRelic = 9,
        Event_GambleCleanse = 10,
        Event_ObeliskPurify = 11,
        Event_ObeliskEmbrace = 12,
        Event_BloodRelic = 13,
        Event_BloodGreed = 14,
        Event_MetaLife = 100,
        Event_MetaGold = 101,
        Event_MetaScanner = 102,
        Event_MetaDiscount = 103,
        Event_MetaLuck = 104,
        Event_MetaSave = 105,
        Event_ShopRefresh = 106,
        Event_MetaLoadSlot1 = 120,
        Event_MetaLoadSlot2 = 121,
        Event_MetaLoadSlot3 = 122,
        Event_MetaSaveSlot1 = 123,
        Event_MetaSaveSlot2 = 124,
        Event_MetaSaveSlot3 = 125
    };

    struct RectI
    {
        int left = 0;
        int top = 0;
        int right = 0;
        int bottom = 0;

        bool Contains(POINT pt) const
        {
            return pt.x >= left && pt.x < right && pt.y >= top && pt.y < bottom;
        }
    };

    struct Cell
    {
        bool mine = false;
        bool revealed = false;
        bool flagged = false;
        int adjacent = 0;
    };

    struct ItemDef
    {
        int id = 0;
        ItemEffect effect = ItemEffect::ScoutMap;
        Rarity rarity = Rarity::Common;
        bool permanent = false;
        int basePrice = 0;
        const wchar_t* name = L"";
        const wchar_t* description = L"";
    };

    struct InventoryItem
    {
        ItemDef def;
        int charges = 1;
        RectI rect;
    };

    struct UpgradeState
    {
        int extraLives = 0;
        int startingGold = 0;
        int scanner = 0;
        int merchantDiscount = 0;
        int luck = 0;
        int essence = 0;
        int highLevel = 0;
    };

    struct RunState
    {
        int shields = 0;
        int revealRadius = 0;
        int scannerBonus = 0;
        int discountBonus = 0;
        int luckBonus = 0;
        int curseMineBonus = 0;
        bool darkness = false;
    };

    struct EventOption
    {
        int id = 0;
        std::wstring title;
        std::wstring description;
        RectI rect;
    };

    struct ActiveEvent
    {
        bool open = false;
        std::wstring title;
        std::wstring body;
        RectI panel;
        std::vector<EventOption> options;
    };

    struct ShopEntry
    {
        ItemDef def;
        int price = 0;
        RectI rect;
    };

    struct Particle
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float vz = 0.0f;
        float size = 0.1f;
        float life = 0.0f;
        float maxLife = 1.0f;
        unsigned int color = 0xffffffffu;
    };

    struct BossState
    {
        bool active = false;
        int hp = 0;
        int maxHp = 0;
        int phase = 1;
        int attackType = 0;
        int telegraphRow = -1;
        int telegraphCol = -1;
        float skillCooldown = 0.0f;
        float castTimer = 0.0f;
        float damageFlash = 0.0f;
        std::wstring name;
        float pulse = 0.0f;
    };

    struct TransitionState
    {
        bool active = false;
        float timer = 0.0f;
        float duration = 0.0f;
        std::wstring title;
        std::wstring subtitle;
    };

    struct CameraState
    {
        float targetX = 0.0f;
        float targetZ = 0.0f;
        float yaw = 0.85f;
        float pitch = 0.95f;
        float distance = 16.0f;
        bool panning = false;
        POINT panLastMouse = { 0, 0 };
        POINT panDownMouse = { 0, 0 };
        bool panMoved = false;
        bool dragging = false;
        POINT lastMouse = { 0, 0 };
        POINT downMouse = { 0, 0 };
        bool dragMoved = false;
    };

    struct MetaButton
    {
        int id = 0;
        int cost = 0;
        std::wstring title;
        std::wstring description;
        RectI rect;
        int section = 0;
        int contentTop = 0;
        int contentHeight = 0;
    };

    struct MetaScreenState
    {
        bool open = false;
        RectI panel;
        RectI upgradesPanel;
        RectI upgradesViewport;
        RectI savesPanel;
        RectI footerButton;
        RectI upgradeScrollTrack;
        RectI upgradeScrollThumb;
        RectI saveSlotCards[3];
        int upgradeScroll = 0;
        int upgradeScrollMax = 0;
        int upgradeContentHeight = 0;
        std::vector<MetaButton> buttons;
    };

    struct SaveSlotInfo
    {
        bool used = false;
        int extraLives = 0;
        int startingGold = 0;
        int scanner = 0;
        int merchantDiscount = 0;
        int luck = 0;
        int essence = 0;
        int highLevel = 0;
    };

    struct GameState
    {
        HWND hwnd = nullptr;
        int screenWidth = 1280;
        int screenHeight = 720;
        int cols = 8;
        int rows = 8;
        int level = 1;
        int mines = 10;
        int lives = 1;
        int gold = 0;
        float time = 0.0f;
        float hitFlash = 0.0f;
        float vignettePulse = 0.0f;
        float postFxStrength = 0.2f;
        int currentSaveSlot = 0;

        std::vector<Cell> board;
        std::vector<InventoryItem> inventory;
        std::vector<ShopEntry> shop;
        std::vector<std::wstring> log;
        std::vector<Particle> particles;
        std::vector<SaveSlotInfo> saveSlots;

        UpgradeState upgrades;
        RunState run;
        ActiveEvent eventPanel;
        BossState boss;
        TransitionState transition;
        CameraState camera;
        MetaScreenState meta;

        bool shopOpen = false;
        RectI shopRect;
        RectI shopRefreshRect;
    };
}
