#include "GameLogic.h"
#include "GameLogic.h"
#include "SaveSystem.h"
#include "AudioSystem.h"
#include "Renderer3D.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <random>
#include <string>
#include <vector>

namespace Minesweeper3D
{
    namespace
    {
        enum MetaButtonSection
        {
            MetaSection_Upgrade = 0,
            MetaSection_Save = 1,
            MetaSection_Footer = 2
        };

        std::mt19937& Rng()
        {
            static std::mt19937 rng(static_cast<unsigned>(time(nullptr)));
            return rng;
        }

        int Index(GameState const& state, int x, int y)
        {
            return y * state.cols + x;
        }

        int RandomInt(int minValue, int maxValue)
        {
            std::uniform_int_distribution<int> dist(minValue, maxValue);
            return dist(Rng());
        }

        bool RollPercent(int value)
        {
            return RandomInt(1, 100) <= value;
        }

        std::wstring ToWide(int value)
        {
            return std::to_wstring(value);
        }

        void PushLog(GameState& state, std::wstring text)
        {
            state.log.push_back(text);
            while (state.log.size() > 8)
            {
                state.log.erase(state.log.begin());
            }
        }

        void StartRun(GameState& state);
        void StartLevel(GameState& state);
        void RecalculateAdjacency(GameState& state);

        const std::vector<ItemDef>& ItemPool()
        {
            static const std::vector<ItemDef> items =
            {
                { 1, ItemEffect::ScoutMap,         Rarity::Common,    false,  30, L"侦察地图",   L"揭示 4 个安全格" },
                { 2, ItemEffect::WardTotem,        Rarity::Common,    false,  35, L"守护图腾",   L"获得 1 层护盾" },
                { 3, ItemEffect::LanternOil,       Rarity::Rare,      false,  60, L"提灯油",     L"本局揭示半径 +1" },
                { 4, ItemEffect::PuritySigil,      Rarity::Rare,      false,  70, L"净化纹章",   L"移除黑暗与额外地雷" },
                { 5, ItemEffect::PhoenixFeather,   Rarity::Epic,      false, 110, L"凤凰羽",     L"生命 +1" },
                { 6, ItemEffect::AlchemyHammer,    Rarity::Epic,      false, 125, L"炼金锤",     L"随机摧毁一枚地雷" },
                { 7, ItemEffect::RichesCache,      Rarity::Common,    false,  25, L"财富匣",     L"金币 +60" },
                { 8, ItemEffect::EchoBeacon,       Rarity::Rare,      false,  75, L"回响信标",   L"本局幸运 +1" },
                { 9, ItemEffect::HeirloomHeart,    Rarity::Legendary, true,  180, L"传承心核",   L"永久生命 +1" },
                {10, ItemEffect::CartographerLens, Rarity::Legendary, true,  170, L"制图者透镜", L"永久雷感 +1" },
                {11, ItemEffect::MerchantSeal,     Rarity::Legendary, true,  160, L"商会印记",   L"永久折扣 +1" },
                {12, ItemEffect::LuckyBone,        Rarity::Epic,      true,  140, L"幸运骨",     L"永久幸运 +1" },
                {13, ItemEffect::StarterPurse,     Rarity::Rare,      true,   95, L"起始钱袋",   L"永久起始金币 +15" }
            };
            return items;
        }

        int EffectiveScanner(GameState const& state)
        {
            return state.upgrades.scanner + state.run.scannerBonus;
        }

        int EffectiveDiscount(GameState const& state)
        {
            return state.upgrades.merchantDiscount + state.run.discountBonus;
        }

        int EffectiveLuck(GameState const& state)
        {
            return state.upgrades.luck + state.run.luckBonus;
        }

        bool InBounds(GameState const& state, int x, int y)
        {
            return x >= 0 && y >= 0 && x < state.cols && y < state.rows;
        }

        void LayoutUi(GameState& state);

        int ClampInt(int value, int minValue, int maxValue)
        {
            if (value < minValue)
            {
                return minValue;
            }
            if (value > maxValue)
            {
                return maxValue;
            }
            return value;
        }

        void LayoutMetaButtons(GameState& state)
        {
            state.meta.buttons.clear();
            int horizontalMargin = state.screenWidth > 900 ? 44 : 20;
            int verticalMargin = state.screenHeight > 760 ? 42 : 18;
            int panelWidth = state.screenWidth - horizontalMargin * 2;
            int panelHeight = state.screenHeight - verticalMargin * 2;
            panelWidth = ClampInt(panelWidth, 420, 1120);
            panelHeight = ClampInt(panelHeight, 360, 760);
            if (panelWidth > state.screenWidth - 12)
            {
                panelWidth = state.screenWidth - 12;
            }
            if (panelHeight > state.screenHeight - 12)
            {
                panelHeight = state.screenHeight - 12;
            }
            state.meta.panel.left = state.screenWidth / 2 - panelWidth / 2;
            state.meta.panel.top = state.screenHeight / 2 - panelHeight / 2;
            state.meta.panel.right = state.meta.panel.left + panelWidth;
            state.meta.panel.bottom = state.meta.panel.top + panelHeight;

            int panelPadding = panelWidth > 760 ? 20 : 14;
            int headerHeight = panelHeight > 540 ? 84 : 72;
            int sectionTopOffset = 16;
            int sectionGap = panelWidth > 760 ? 18 : 12;
            int leftWidth = panelWidth * 40 / 100;
            if (leftWidth < 250)
            {
                leftWidth = 250;
            }
            if (leftWidth > 430)
            {
                leftWidth = 430;
            }
            if (leftWidth > panelWidth - panelPadding * 2 - 220)
            {
                leftWidth = panelWidth - panelPadding * 2 - 220;
            }

            state.meta.upgradesPanel.left = state.meta.panel.left + panelPadding;
            state.meta.upgradesPanel.top = state.meta.panel.top + headerHeight + sectionTopOffset;
            state.meta.upgradesPanel.right = state.meta.upgradesPanel.left + leftWidth;
            state.meta.upgradesPanel.bottom = state.meta.panel.bottom - panelPadding;

            state.meta.savesPanel.left = state.meta.upgradesPanel.right + 18;
            state.meta.savesPanel.top = state.meta.upgradesPanel.top;
            state.meta.savesPanel.right = state.meta.panel.right - panelPadding;
            state.meta.savesPanel.bottom = state.meta.panel.bottom - panelPadding;

            state.meta.savesPanel.left = state.meta.upgradesPanel.right + sectionGap;

            int sectionInnerPadding = panelWidth > 760 ? 14 : 10;
            int sectionHeaderHeight = 48;
            state.meta.upgradesViewport.left = state.meta.upgradesPanel.left + sectionInnerPadding;
            state.meta.upgradesViewport.top = state.meta.upgradesPanel.top + sectionHeaderHeight;
            state.meta.upgradesViewport.right = state.meta.upgradesPanel.right - 28;
            state.meta.upgradesViewport.bottom = state.meta.upgradesPanel.bottom - sectionInnerPadding;

            state.meta.upgradeScrollTrack.left = state.meta.upgradesPanel.right - 18;
            state.meta.upgradeScrollTrack.top = state.meta.upgradesViewport.top;
            state.meta.upgradeScrollTrack.right = state.meta.upgradesPanel.right - 8;
            state.meta.upgradeScrollTrack.bottom = state.meta.upgradesViewport.bottom;

            int upgradeX = state.meta.upgradesViewport.left;
            int upgradeWidth = state.meta.upgradesViewport.right - state.meta.upgradesViewport.left;
            int upgradeButtonHeight = panelHeight > 540 ? 60 : 54;
            int upgradeSpacing = 12;
            int upgradeContentTop = 0;

            auto addButton = [&](int section, int id, int cost, wchar_t const* title, std::wstring desc, RectI rect, int contentTop, int contentHeight)
            {
                MetaButton button;
                button.id = id;
                button.cost = cost;
                button.title = title;
                button.description = desc;
                button.section = section;
                button.rect = rect;
                button.contentTop = contentTop;
                button.contentHeight = contentHeight;
                state.meta.buttons.push_back(button);
            };

            auto addUpgradeButton = [&](int id, int cost, wchar_t const* title, std::wstring desc)
            {
                RectI rect =
                {
                    upgradeX,
                    state.meta.upgradesViewport.top + upgradeContentTop - state.meta.upgradeScroll,
                    upgradeX + upgradeWidth,
                    state.meta.upgradesViewport.top + upgradeContentTop - state.meta.upgradeScroll + upgradeButtonHeight
                };
                addButton(MetaSection_Upgrade, id, cost, title, desc, rect, upgradeContentTop, upgradeButtonHeight);
                upgradeContentTop += upgradeButtonHeight + upgradeSpacing;
            };

            addUpgradeButton(Event_MetaLife, 2 + state.upgrades.extraLives * 2, L"生命精华", L"永久生命 +1");
            addUpgradeButton(Event_MetaGold, 1 + state.upgrades.startingGold / 15, L"开局钱袋", L"永久起始金币 +15");
            addUpgradeButton(Event_MetaScanner, 2 + state.upgrades.scanner * 2, L"制图训练", L"永久雷感 +1");
            addUpgradeButton(Event_MetaDiscount, 2 + state.upgrades.merchantDiscount * 2, L"商队关系", L"永久商店折扣 +1");
            addUpgradeButton(Event_MetaLuck, 3 + state.upgrades.luck * 2, L"幸运契约", L"永久幸运 +1");

            state.meta.upgradeContentHeight = upgradeContentTop > 0 ? (upgradeContentTop - upgradeSpacing) : 0;
            int viewportHeight = state.meta.upgradesViewport.bottom - state.meta.upgradesViewport.top;
            state.meta.upgradeScrollMax = state.meta.upgradeContentHeight > viewportHeight ? (state.meta.upgradeContentHeight - viewportHeight) : 0;
            state.meta.upgradeScroll = ClampInt(state.meta.upgradeScroll, 0, state.meta.upgradeScrollMax);

            for (size_t i = 0; i < state.meta.buttons.size(); ++i)
            {
                if (state.meta.buttons[i].section != MetaSection_Upgrade)
                {
                    continue;
                }
                state.meta.buttons[i].rect.top = state.meta.upgradesViewport.top + state.meta.buttons[i].contentTop - state.meta.upgradeScroll;
                state.meta.buttons[i].rect.bottom = state.meta.buttons[i].rect.top + state.meta.buttons[i].contentHeight;
            }

            int trackHeight = state.meta.upgradeScrollTrack.bottom - state.meta.upgradeScrollTrack.top;
            if (state.meta.upgradeScrollMax > 0 && state.meta.upgradeContentHeight > 0)
            {
                int thumbHeight = viewportHeight * trackHeight / state.meta.upgradeContentHeight;
                if (thumbHeight < 36)
                {
                    thumbHeight = 36;
                }
                if (thumbHeight > trackHeight)
                {
                    thumbHeight = trackHeight;
                }
                int thumbTravel = trackHeight - thumbHeight;
                int thumbOffset = thumbTravel > 0 ? (state.meta.upgradeScroll * thumbTravel / state.meta.upgradeScrollMax) : 0;
                state.meta.upgradeScrollThumb.left = state.meta.upgradeScrollTrack.left;
                state.meta.upgradeScrollThumb.right = state.meta.upgradeScrollTrack.right;
                state.meta.upgradeScrollThumb.top = state.meta.upgradeScrollTrack.top + thumbOffset;
                state.meta.upgradeScrollThumb.bottom = state.meta.upgradeScrollThumb.top + thumbHeight;
            }
            else
            {
                state.meta.upgradeScrollThumb = state.meta.upgradeScrollTrack;
            }

            int saveCardLeft = state.meta.savesPanel.left + sectionInnerPadding;
            int saveCardWidth = state.meta.savesPanel.right - state.meta.savesPanel.left - sectionInnerPadding * 2;
            int footerHeight = 42;
            int footerGap = 14;
            int saveHeaderHeight = 48;
            int saveCardGap = 12;
            int cardAreaHeight = state.meta.savesPanel.bottom - state.meta.savesPanel.top - saveHeaderHeight - footerHeight - footerGap - sectionInnerPadding * 2;
            int saveCardHeight = (cardAreaHeight - saveCardGap * 2) / 3;
            if (saveCardHeight < 90)
            {
                saveCardHeight = 90;
            }
            int saveCardY = state.meta.savesPanel.top + saveHeaderHeight;
            int saveButtonPadding = 10;
            int saveButtonGap = 12;
            int saveButtonWidth = (saveCardWidth - saveButtonPadding * 2 - saveButtonGap) / 2;

            for (int slot = 0; slot < 3; ++slot)
            {
                state.meta.saveSlotCards[slot].left = saveCardLeft;
                state.meta.saveSlotCards[slot].top = saveCardY;
                state.meta.saveSlotCards[slot].right = saveCardLeft + saveCardWidth;
                state.meta.saveSlotCards[slot].bottom = saveCardY + saveCardHeight;

                std::wstring slotName = L"槽位 " + ToWide(slot + 1);
                std::wstring slotDesc = state.saveSlots.size() > static_cast<size_t>(slot) && state.saveSlots[slot].used
                    ? (L"灵质 " + ToWide(state.saveSlots[slot].essence) + L" / 历史层数 " + ToWide(state.saveSlots[slot].highLevel))
                    : L"空存档";

                RectI loadRect =
                {
                    saveCardLeft + saveButtonPadding,
                    saveCardY + saveCardHeight - 36,
                    saveCardLeft + saveButtonPadding + saveButtonWidth,
                    saveCardY + saveCardHeight - 6
                };
                RectI saveRect =
                {
                    loadRect.right + saveButtonGap,
                    loadRect.top,
                    loadRect.right + saveButtonGap + saveButtonWidth,
                    loadRect.bottom
                };
                addButton(MetaSection_Save, Event_MetaLoadSlot1 + slot, 0, (slotName + L" - 读取").c_str(), slotDesc, loadRect, 0, 0);
                addButton(MetaSection_Save, Event_MetaSaveSlot1 + slot, 0, (slotName + L" - 覆盖保存").c_str(), L"将当前局外成长写入该槽位", saveRect, 0, 0);
                saveCardY += saveCardHeight + saveCardGap;
            }

            state.meta.footerButton.left = state.meta.savesPanel.left + sectionInnerPadding;
            state.meta.footerButton.right = state.meta.savesPanel.right - sectionInnerPadding;
            state.meta.footerButton.bottom = state.meta.savesPanel.bottom - sectionInnerPadding;
            state.meta.footerButton.top = state.meta.footerButton.bottom - footerHeight;
            addButton(MetaSection_Footer, Event_MetaSave, 0, L"保存并关闭", L"保存当前槽位并关闭菜单", state.meta.footerButton, 0, 0);
        }

        void ScrollMeta(GameState& state, int delta)
        {
            if (!state.meta.open || state.meta.upgradeScrollMax <= 0)
            {
                return;
            }

            state.meta.upgradeScroll = ClampInt(state.meta.upgradeScroll + delta, 0, state.meta.upgradeScrollMax);
            LayoutUi(state);
        }

        void LayoutUi(GameState& state)
        {
            state.shopRect.left = state.screenWidth - 320;
            state.shopRect.top = 80;
            state.shopRect.right = state.screenWidth - 24;
            state.shopRect.bottom = state.shopRect.top + 420;

            state.shopRefreshRect.left = state.shopRect.left + 18;
            state.shopRefreshRect.top = state.shopRect.bottom - 50;
            state.shopRefreshRect.right = state.shopRect.right - 18;
            state.shopRefreshRect.bottom = state.shopRect.bottom - 14;

            LayoutMetaButtons(state);
        }

        void StartTransition(GameState& state, std::wstring title, std::wstring subtitle, float duration)
        {
            state.transition.active = true;
            state.transition.title = title;
            state.transition.subtitle = subtitle;
            state.transition.duration = duration;
            state.transition.timer = duration;
        }

        void SpawnExplosion(GameState& state, int tileX, int tileY, unsigned int color)
        {
            float cx = static_cast<float>(tileX) - static_cast<float>(state.cols) * 0.5f + 0.5f;
            float cz = static_cast<float>(tileY) - static_cast<float>(state.rows) * 0.5f + 0.5f;
            for (int i = 0; i < 42; ++i)
            {
                Particle particle;
                particle.x = cx;
                particle.y = 0.7f;
                particle.z = cz;
                particle.vx = (RandomInt(-100, 100) / 100.0f) * 2.4f;
                particle.vy = (RandomInt(10, 140) / 100.0f) * 2.0f;
                particle.vz = (RandomInt(-100, 100) / 100.0f) * 2.4f;
                particle.size = 0.06f + RandomInt(0, 8) / 100.0f;
                particle.life = 0.9f + RandomInt(0, 40) / 100.0f;
                particle.maxLife = particle.life;
                particle.color = color;
                state.particles.push_back(particle);
            }
        }

        void DamagePlayer(GameState& state, int amount, std::wstring const& reason)
        {
            if (state.run.shields > 0)
            {
                --state.run.shields;
                PushLog(state, reason + L"，护盾吸收了伤害。 ");
                PlayUiSound();
                return;
            }

            state.lives -= amount;
            state.hitFlash = 1.0f;
            PushLog(state, reason + L"，生命 -" + ToWide(amount) + L"。 ");
            PlayExplosionSound();

            if (state.lives <= 0)
            {
                int essenceGain = state.level / 2;
                if (essenceGain < 1)
                {
                    essenceGain = 1;
                }
                state.upgrades.essence += essenceGain;
                PushLog(state, L"冒险失败，灵质已回收。 ");
                SavePersistentData(state);
                RefreshSaveSlotMetadata(state);
                StartRun(state);
                StartLevel(state);
            }
        }

        void UpdateBossPhase(GameState& state)
        {
            if (!state.boss.active || state.boss.maxHp <= 0)
            {
                return;
            }

            int previousPhase = state.boss.phase;
            int hpPercent = state.boss.hp * 100 / state.boss.maxHp;
            if (hpPercent <= 33)
            {
                state.boss.phase = 3;
            }
            else if (hpPercent <= 66)
            {
                state.boss.phase = 2;
            }
            else
            {
                state.boss.phase = 1;
            }

            if (state.boss.phase != previousPhase)
            {
                state.boss.skillCooldown = 1.0f;
                state.run.curseMineBonus += 1;
                state.boss.damageFlash = 1.0f;
                StartTransition(state, L"Boss 进化", L"阶段 " + ToWide(state.boss.phase), 1.2f);
                PushLog(state, L"Boss 进入第 " + ToWide(state.boss.phase) + L" 阶段。 ");
                PlayBossSound();
            }
        }

        void StartBossSkill(GameState& state)
        {
            if (!state.boss.active)
            {
                return;
            }

            int maxSkill = state.boss.phase >= 3 ? 3 : (state.boss.phase >= 2 ? 2 : 1);
            state.boss.attackType = RandomInt(1, maxSkill);
            state.boss.telegraphRow = -1;
            state.boss.telegraphCol = -1;
            state.boss.castTimer = 1.2f;
            state.boss.damageFlash = 0.6f;
            if (state.boss.attackType == 1)
            {
                state.boss.telegraphRow = RandomInt(0, state.rows - 1);
                PushLog(state, L"Boss 标记了一整行雷区。 ");
            }
            else if (state.boss.attackType == 2)
            {
                state.boss.telegraphCol = RandomInt(0, state.cols - 1);
                PushLog(state, L"Boss 锁定了一整列雷区。 ");
            }
            else
            {
                PushLog(state, L"Boss 正在扭曲雷网。 ");
            }
            PlayBossSound();
        }

        void ExecuteBossSkill(GameState& state)
        {
            if (!state.boss.active)
            {
                return;
            }

            if (state.boss.attackType == 1 && state.boss.telegraphRow >= 0)
            {
                int row = state.boss.telegraphRow;
                bool hitMine = false;
                for (int x = 0; x < state.cols; ++x)
                {
                    Cell& cell = state.board[Index(state, x, row)];
                    if (!cell.revealed)
                    {
                        if (cell.mine && !cell.flagged)
                        {
                            hitMine = true;
                            SpawnExplosion(state, x, row, 0xffff8844u);
                        }
                        cell.revealed = !cell.mine;
                    }
                }
                if (hitMine)
                {
                    DamagePlayer(state, 1, L"Boss 的行爆破命中了你");
                }
            }
            else if (state.boss.attackType == 2 && state.boss.telegraphCol >= 0)
            {
                int col = state.boss.telegraphCol;
                bool hitMine = false;
                for (int y = 0; y < state.rows; ++y)
                {
                    Cell& cell = state.board[Index(state, col, y)];
                    if (!cell.revealed)
                    {
                        if (cell.mine && !cell.flagged)
                        {
                            hitMine = true;
                            SpawnExplosion(state, col, y, 0xffaa55ffu);
                        }
                        cell.flagged = false;
                    }
                }
                state.run.darkness = true;
                if (hitMine)
                {
                    DamagePlayer(state, 1, L"Boss 的列冲击贯穿了你");
                }
            }
            else if (state.boss.attackType == 3)
            {
                std::vector<int> safeCells;
                for (int i = 0; i < static_cast<int>(state.board.size()); ++i)
                {
                    if (!state.board[i].mine && !state.board[i].revealed)
                    {
                        safeCells.push_back(i);
                    }
                }
                if (!safeCells.empty())
                {
                    int choice = safeCells[RandomInt(0, static_cast<int>(safeCells.size()) - 1)];
                    state.board[choice].mine = true;
                    RecalculateAdjacency(state);
                }
                state.run.curseMineBonus += 1;
                PushLog(state, L"Boss 重构了雷网。 ");
            }

            state.boss.attackType = 0;
            state.boss.telegraphRow = -1;
            state.boss.telegraphCol = -1;
            state.boss.skillCooldown = 4.6f - static_cast<float>(state.boss.phase) * 0.8f;
            if (state.boss.skillCooldown < 1.8f)
            {
                state.boss.skillCooldown = 1.8f;
            }
        }

        void RecalculateAdjacency(GameState& state)
        {
            for (int y = 0; y < state.rows; ++y)
            {
                for (int x = 0; x < state.cols; ++x)
                {
                    Cell& cell = state.board[Index(state, x, y)];
                    if (cell.mine)
                    {
                        cell.adjacent = 0;
                        continue;
                    }

                    int count = 0;
                    for (int oy = -1; oy <= 1; ++oy)
                    {
                        for (int ox = -1; ox <= 1; ++ox)
                        {
                            if (ox == 0 && oy == 0)
                            {
                                continue;
                            }
                            int nx = x + ox;
                            int ny = y + oy;
                            if (!InBounds(state, nx, ny))
                            {
                                continue;
                            }
                            if (state.board[Index(state, nx, ny)].mine)
                            {
                                ++count;
                            }
                        }
                    }
                    cell.adjacent = count;
                }
            }
        }

        void PlaceMines(GameState& state)
        {
            state.board.assign(state.cols * state.rows, Cell());
            std::vector<int> order(state.cols * state.rows);
            for (int i = 0; i < static_cast<int>(order.size()); ++i)
            {
                order[i] = i;
            }
            std::shuffle(order.begin(), order.end(), Rng());
            for (int i = 0; i < state.mines && i < static_cast<int>(order.size()); ++i)
            {
                state.board[order[i]].mine = true;
            }
            RecalculateAdjacency(state);
        }

        void ClearRunCurses(GameState& state)
        {
            state.run.darkness = false;
            state.run.curseMineBonus = 0;
        }

        bool RemoveRandomMine(GameState& state)
        {
            std::vector<int> mines;
            for (int i = 0; i < static_cast<int>(state.board.size()); ++i)
            {
                if (state.board[i].mine && !state.board[i].revealed)
                {
                    mines.push_back(i);
                }
            }
            if (mines.empty())
            {
                return false;
            }
            int index = mines[RandomInt(0, static_cast<int>(mines.size()) - 1)];
            state.board[index].mine = false;
            state.board[index].flagged = false;
            RecalculateAdjacency(state);
            return true;
        }

        void AddInventoryItem(GameState& state, ItemDef const& def)
        {
            for (size_t i = 0; i < state.inventory.size(); ++i)
            {
                if (state.inventory[i].def.id == def.id)
                {
                    ++state.inventory[i].charges;
                    PushLog(state, std::wstring(L"获得 ") + def.name + L" x1");
                    return;
                }
            }
            InventoryItem item;
            item.def = def;
            state.inventory.push_back(item);
            PushLog(state, std::wstring(L"获得 ") + def.name + L" x1");
        }

        Rarity RollRarity(GameState const& state, bool allowLegendary)
        {
            int roll = RandomInt(1, 100) + EffectiveLuck(state) * 3;
            if (allowLegendary && roll >= 96)
            {
                return Rarity::Legendary;
            }
            if (roll >= 78)
            {
                return Rarity::Epic;
            }
            if (roll >= 45)
            {
                return Rarity::Rare;
            }
            return Rarity::Common;
        }

        ItemDef RandomItem(GameState const& state, bool shopMode, bool allowPermanent)
        {
            std::vector<ItemDef> candidates;
            Rarity wanted = RollRarity(state, shopMode);
            std::vector<Rarity> passes;
            passes.push_back(wanted);
            passes.push_back(Rarity::Rare);
            passes.push_back(Rarity::Common);
            passes.push_back(Rarity::Epic);
            passes.push_back(Rarity::Legendary);

            const std::vector<ItemDef>& pool = ItemPool();
            for (size_t p = 0; p < passes.size() && candidates.empty(); ++p)
            {
                for (size_t i = 0; i < pool.size(); ++i)
                {
                    if (pool[i].rarity != passes[p])
                    {
                        continue;
                    }
                    if (!allowPermanent && pool[i].permanent)
                    {
                        continue;
                    }
                    candidates.push_back(pool[i]);
                }
            }

            if (candidates.empty())
            {
                candidates.push_back(pool.front());
            }
            return candidates[RandomInt(0, static_cast<int>(candidates.size()) - 1)];
        }

        int ShopPrice(GameState const& state, ItemDef const& def)
        {
            int discount = EffectiveDiscount(state) * 8;
            int price = def.basePrice - (def.basePrice * discount) / 100 + RandomInt(-5, 8);
            return price < 10 ? 10 : price;
        }

        void GenerateShop(GameState& state)
        {
            state.shop.clear();
            while (state.shop.size() < 4)
            {
                ShopEntry entry;
                entry.def = RandomItem(state, true, true);
                bool duplicate = false;
                for (size_t i = 0; i < state.shop.size(); ++i)
                {
                    if (state.shop[i].def.id == entry.def.id)
                    {
                        duplicate = true;
                        break;
                    }
                }
                if (duplicate)
                {
                    continue;
                }
                entry.price = ShopPrice(state, entry.def);
                state.shop.push_back(entry);
            }
            state.shopOpen = true;
            PushLog(state, L"流浪商人抵达。 ");
        }

        void OpenEvent(GameState& state, std::wstring title, std::wstring body, std::vector<EventOption> options)
        {
            state.eventPanel.open = true;
            state.shopOpen = false;
            state.eventPanel.title = title;
            state.eventPanel.body = body;
            state.eventPanel.options = options;
        }

        void SetupBoss(GameState& state)
        {
            state.boss.active = (state.level % 5) == 0;
            if (state.boss.active)
            {
                state.boss.name = L"雷巢核心";
                state.boss.maxHp = 8 + state.level * 2;
                state.boss.hp = state.boss.maxHp;
                state.boss.phase = 1;
                state.boss.skillCooldown = 3.5f;
                state.boss.castTimer = 0.0f;
                state.boss.attackType = 0;
                state.boss.telegraphRow = -1;
                state.boss.telegraphCol = -1;
                state.run.curseMineBonus += 2;
                StartTransition(state, L"Boss 层", L"雷巢核心苏醒", 2.2f);
                PushLog(state, L"Boss 降临：雷巢核心。 ");
                PlayBossSound();
            }
            else
            {
                state.boss = BossState();
            }
        }

        void RewardVictory(GameState& state)
        {
            int reward = 35 + state.level * 12;
            state.gold += reward;
            PushLog(state, L"清空雷区，获得金币 " + ToWide(reward));
            if (RollPercent(35 + EffectiveLuck(state) * 5))
            {
                AddInventoryItem(state, RandomItem(state, false, false));
            }
            if (state.boss.active)
            {
                state.upgrades.essence += 3;
                PushLog(state, L"Boss 被击退，灵质 +3。 ");
                AddInventoryItem(state, RandomItem(state, true, false));
                state.boss = BossState();
            }
        }

        void OpenLevelEvent(GameState& state)
        {
            int roll = RandomInt(1, 100);
            if (roll <= 22)
            {
                GenerateShop(state);
                return;
            }
            if (roll <= 45)
            {
                OpenEvent(state, L"回声神龛", L"一座会低语的神龛要求代价。", {
                    { Event_ShrineOffer, L"献上金币", L"支付 30 金币，获得进一步祝福。" },
                    { Event_ShrineBlood, L"献上鲜血", L"失去 1 条命，换取更激进的回报。" }
                });
                return;
            }
            if (roll <= 66)
            {
                OpenEvent(state, L"遗失宝库", L"被锁链缠绕的宝箱静静躺在角落。", {
                    { Event_ChestRelic, L"开启宝箱", L"有概率得到道具，也可能触发陷阱。" },
                    { Event_ChestCoins, L"拿走金币", L"安全获得 60 金币。" }
                });
                return;
            }
            if (roll <= 84)
            {
                OpenEvent(state, L"赌徒前厅", L"桌上的骰子仿佛在呼唤你。", {
                    { Event_GambleRoll, L"掷骰子", L"赢了可继续选择奖励，输了会面对诅咒。" },
                    { Event_GambleLeave, L"谨慎离开", L"不冒风险，直接离开。" }
                });
                return;
            }
            OpenEvent(state, L"黑曜石碑", L"石碑散发着危险而诱人的力量。", {
                { Event_ObeliskPurify, L"净化石碑", L"支付 40 金币，移除诅咒并获得 1 护盾。" },
                { Event_ObeliskEmbrace, L"拥抱黑曜", L"获得 120 金币，但增加地雷并进入黑暗。" }
            });
        }

        void StartRun(GameState& state)
        {
            state.level = 1;
            state.lives = 1 + state.upgrades.extraLives;
            state.gold = state.upgrades.startingGold;
            state.run = RunState();
            state.hitFlash = 0.0f;
            state.vignettePulse = 0.0f;
            state.inventory.clear();
            state.shop.clear();
            state.shopOpen = false;
            state.eventPanel = ActiveEvent();
            state.boss = BossState();
            StartTransition(state, L"新的远征", L"踏入雷区深处", 1.5f);
        }

        void StartLevel(GameState& state)
        {
            state.cols = 8 + (state.level - 1) / 2;
            state.rows = 8 + (state.level - 1) / 2;
            int target = 10 + (state.level - 1) * 2 + state.run.curseMineBonus;
            int maxMines = state.cols * state.rows - 1;
            state.mines = target < maxMines ? target : maxMines;
            SetupBoss(state);
            if (state.boss.active)
            {
                state.mines += 3;
            }
            if (state.mines > maxMines)
            {
                state.mines = maxMines;
            }
            PlaceMines(state);
            state.gold += 8 + state.level * 2;
            OpenLevelEvent(state);
            PushLog(state, L"进入第 " + ToWide(state.level) + L" 层。 ");
            PlayRevealSound();
            if (!state.transition.active)
            {
                StartTransition(state, L"第 " + ToWide(state.level) + L" 层", L"继续前进", 1.1f);
            }
        }

        int RevealRandomSafeTiles(GameState& state, int count)
        {
            std::vector<int> safeTiles;
            for (int i = 0; i < static_cast<int>(state.board.size()); ++i)
            {
                if (!state.board[i].mine && !state.board[i].revealed)
                {
                    safeTiles.push_back(i);
                }
            }
            std::shuffle(safeTiles.begin(), safeTiles.end(), Rng());
            int revealed = 0;
            for (size_t i = 0; i < safeTiles.size() && revealed < count; ++i)
            {
                state.board[safeTiles[i]].revealed = true;
                ++revealed;
            }
            return revealed;
        }

        void UseImmediateItem(GameState& state, ItemDef const& def)
        {
            switch (def.effect)
            {
            case ItemEffect::ScoutMap:
                PushLog(state, L"侦察地图揭示了 " + ToWide(RevealRandomSafeTiles(state, 4 + EffectiveScanner(state))) + L" 个格子。 ");
                PlayRevealSound();
                break;
            case ItemEffect::WardTotem:
                ++state.run.shields;
                PushLog(state, L"守护图腾生效，护盾 +1。 ");
                PlayUiSound();
                break;
            case ItemEffect::LanternOil:
                ++state.run.revealRadius;
                PushLog(state, L"提灯更亮了，揭示范围扩大。 ");
                PlayUiSound();
                break;
            case ItemEffect::PuritySigil:
                ClearRunCurses(state);
                PushLog(state, L"净化纹章驱散了诅咒。 ");
                PlayUiSound();
                break;
            case ItemEffect::PhoenixFeather:
                ++state.lives;
                PushLog(state, L"凤凰羽点燃生命，生命 +1。 ");
                PlayUiSound();
                break;
            case ItemEffect::AlchemyHammer:
                PushLog(state, RemoveRandomMine(state) ? L"炼金锤改造了一枚地雷。 " : L"炼金锤未找到可改造的地雷。 ");
                break;
            case ItemEffect::RichesCache:
                state.gold += 60;
                PushLog(state, L"财富匣打开，金币 +60。 ");
                PlayUiSound();
                break;
            case ItemEffect::EchoBeacon:
                ++state.run.luckBonus;
                PushLog(state, L"回响信标激活，本局幸运 +1。 ");
                PlayUiSound();
                break;
            case ItemEffect::HeirloomHeart:
                ++state.upgrades.extraLives;
                ++state.lives;
                SavePersistentData(state);
                RefreshSaveSlotMetadata(state);
                PushLog(state, L"永久生命提升。 ");
                break;
            case ItemEffect::CartographerLens:
                ++state.upgrades.scanner;
                SavePersistentData(state);
                RefreshSaveSlotMetadata(state);
                PushLog(state, L"永久雷感提升。 ");
                break;
            case ItemEffect::MerchantSeal:
                ++state.upgrades.merchantDiscount;
                SavePersistentData(state);
                RefreshSaveSlotMetadata(state);
                PushLog(state, L"永久折扣提升。 ");
                break;
            case ItemEffect::LuckyBone:
                ++state.upgrades.luck;
                SavePersistentData(state);
                RefreshSaveSlotMetadata(state);
                PushLog(state, L"永久幸运提升。 ");
                break;
            case ItemEffect::StarterPurse:
                state.upgrades.startingGold += 15;
                SavePersistentData(state);
                RefreshSaveSlotMetadata(state);
                PushLog(state, L"永久起始金币提升。 ");
                break;
            }
        }

        void UseInventorySlot(GameState& state, size_t index)
        {
            if (index >= state.inventory.size())
            {
                return;
            }
            UseImmediateItem(state, state.inventory[index].def);
            --state.inventory[index].charges;
            if (state.inventory[index].charges <= 0)
            {
                state.inventory.erase(state.inventory.begin() + index);
            }
        }

        void TryLootDrop(GameState& state, int revealCount)
        {
            int chance = 8 + revealCount * 4 + EffectiveLuck(state) * 5;
            if (chance > 60)
            {
                chance = 60;
            }
            if (RollPercent(chance))
            {
                AddInventoryItem(state, RandomItem(state, false, false));
            }
        }

        int RevealConnectedSafe(GameState& state, int startX, int startY)
        {
            std::vector<POINT> stack;
            stack.push_back({ startX, startY });
            int revealed = 0;
            while (!stack.empty())
            {
                POINT pt = stack.back();
                stack.pop_back();
                if (!InBounds(state, pt.x, pt.y))
                {
                    continue;
                }
                Cell& cell = state.board[Index(state, pt.x, pt.y)];
                if (cell.revealed || cell.flagged || cell.mine)
                {
                    continue;
                }
                cell.revealed = true;
                ++revealed;
                if (state.boss.active)
                {
                    state.boss.hp -= 1;
                }
                if (cell.adjacent != 0)
                {
                    continue;
                }
                for (int oy = -1; oy <= 1; ++oy)
                {
                    for (int ox = -1; ox <= 1; ++ox)
                    {
                        if (ox == 0 && oy == 0)
                        {
                            continue;
                        }
                        stack.push_back({ pt.x + ox, pt.y + oy });
                    }
                }
            }
            return revealed;
        }

        int RevealWithRadius(GameState& state, int centerX, int centerY)
        {
            int total = 0;
            int radius = state.run.revealRadius;
            for (int y = centerY - radius; y <= centerY + radius; ++y)
            {
                for (int x = centerX - radius; x <= centerX + radius; ++x)
                {
                    if (!InBounds(state, x, y))
                    {
                        continue;
                    }
                    Cell& cell = state.board[Index(state, x, y)];
                    if (cell.revealed || cell.flagged || cell.mine)
                    {
                        continue;
                    }
                    if (cell.adjacent == 0)
                    {
                        total += RevealConnectedSafe(state, x, y);
                    }
                    else
                    {
                        cell.revealed = true;
                        ++total;
                        if (state.boss.active)
                        {
                            state.boss.hp -= 1;
                        }
                    }
                }
            }
            return total;
        }

        void CheckBossDefeat(GameState& state)
        {
            if (state.boss.active && state.boss.hp <= 0)
            {
                state.boss.hp = 0;
                SpawnExplosion(state, state.cols / 2, state.rows / 2, 0xffff9933u);
                state.upgrades.essence += 2;
                PushLog(state, L"Boss 受创，灵质 +2。 ");
                state.boss.active = false;
                state.boss.damageFlash = 1.0f;
                StartTransition(state, L"Boss Break", L"雷巢核心崩解", 1.6f);
                PlayBossSound();
            }
        }

        void CheckWin(GameState& state)
        {
            int revealed = 0;
            for (size_t i = 0; i < state.board.size(); ++i)
            {
                if (state.board[i].revealed)
                {
                    ++revealed;
                }
            }
            if (revealed + state.mines == state.cols * state.rows)
            {
                RewardVictory(state);
                ++state.level;
                if (state.level > state.upgrades.highLevel)
                {
                    state.upgrades.highLevel = state.level;
                }
                StartLevel(state);
            }
        }

        void ApplyMetaUpgrade(GameState& state, int id)
        {
            int cost = 0;
            switch (id)
            {
            case Event_MetaLife:
                cost = 2 + state.upgrades.extraLives * 2;
                if (state.upgrades.essence >= cost)
                {
                    state.upgrades.essence -= cost;
                    ++state.upgrades.extraLives;
                    PushLog(state, L"永久生命提升。 ");
                }
                break;
            case Event_MetaGold:
                cost = 1 + state.upgrades.startingGold / 15;
                if (state.upgrades.essence >= cost)
                {
                    state.upgrades.essence -= cost;
                    state.upgrades.startingGold += 15;
                    PushLog(state, L"永久起始金币提升。 ");
                }
                break;
            case Event_MetaScanner:
                cost = 2 + state.upgrades.scanner * 2;
                if (state.upgrades.essence >= cost)
                {
                    state.upgrades.essence -= cost;
                    ++state.upgrades.scanner;
                    PushLog(state, L"永久雷感提升。 ");
                }
                break;
            case Event_MetaDiscount:
                cost = 2 + state.upgrades.merchantDiscount * 2;
                if (state.upgrades.essence >= cost)
                {
                    state.upgrades.essence -= cost;
                    ++state.upgrades.merchantDiscount;
                    PushLog(state, L"永久折扣提升。 ");
                }
                break;
            case Event_MetaLuck:
                cost = 3 + state.upgrades.luck * 2;
                if (state.upgrades.essence >= cost)
                {
                    state.upgrades.essence -= cost;
                    ++state.upgrades.luck;
                    PushLog(state, L"永久幸运提升。 ");
                }
                break;
            case Event_MetaSave:
                SavePersistentData(state);
                RefreshSaveSlotMetadata(state);
                state.meta.open = false;
                PushLog(state, L"已保存局外成长。 ");
                PlayUiSound();
                break;
            case Event_MetaLoadSlot1:
            case Event_MetaLoadSlot2:
            case Event_MetaLoadSlot3:
            {
                int slot = id - Event_MetaLoadSlot1;
                LoadPersistentData(state, slot);
                RefreshSaveSlotMetadata(state);
                state.meta.open = false;
                PushLog(state, L"已读取槽位 " + ToWide(slot + 1) + L"。 ");
                StartRun(state);
                StartLevel(state);
                PlayUiSound();
                break;
            }
            case Event_MetaSaveSlot1:
            case Event_MetaSaveSlot2:
            case Event_MetaSaveSlot3:
            {
                int slot = id - Event_MetaSaveSlot1;
                SavePersistentData(state, slot);
                state.currentSaveSlot = slot;
                RefreshSaveSlotMetadata(state);
                PushLog(state, L"已保存到槽位 " + ToWide(slot + 1) + L"。 ");
                PlayUiSound();
                break;
            }
            }
            LayoutUi(state);
        }

        void HandleEventChoice(GameState& state, int id)
        {
            switch (id)
            {
            case Event_ShrineOffer:
                if (state.gold < 30)
                {
                    PushLog(state, L"金币不足，神龛沉默了。 ");
                    state.eventPanel.open = false;
                    break;
                }
                state.gold -= 30;
                OpenEvent(state, L"神龛回应", L"低语化作两种祝福。", {
                    { Event_ShrineVision, L"洞察", L"揭示 6 个安全格，并获得雷感 +1。" },
                    { Event_ShrineWard,   L"庇护", L"获得 2 护盾。" }
                });
                break;
            case Event_ShrineBlood:
                if (state.lives > 1)
                {
                    --state.lives;
                }
                OpenEvent(state, L"血之回响", L"鲜血唤醒了更危险的报偿。", {
                    { Event_BloodRelic, L"夺取遗物", L"获得一个高稀有道具。" },
                    { Event_BloodGreed, L"贪婪汲取", L"获得 90 金币，但额外地雷 +2。" }
                });
                break;
            case Event_ShrineVision:
                ++state.run.scannerBonus;
                RevealRandomSafeTiles(state, 6);
                state.eventPanel.open = false;
                PushLog(state, L"你看见了雷网的轮廓。 ");
                break;
            case Event_ShrineWard:
                state.run.shields += 2;
                state.eventPanel.open = false;
                PushLog(state, L"庇护落下，护盾 +2。 ");
                break;
            case Event_BloodRelic:
                AddInventoryItem(state, RandomItem(state, true, false));
                if (RollPercent(35))
                {
                    AddInventoryItem(state, RandomItem(state, false, false));
                }
                state.eventPanel.open = false;
                break;
            case Event_BloodGreed:
                state.gold += 90;
                state.run.curseMineBonus += 2;
                state.eventPanel.open = false;
                PushLog(state, L"黑金涌入，未来层数更危险。 ");
                break;
            case Event_ChestRelic:
                if (RollPercent(65 + EffectiveLuck(state) * 5))
                {
                    AddInventoryItem(state, RandomItem(state, false, false));
                }
                else
                {
                    state.gold += 20;
                    state.run.darkness = true;
                    PushLog(state, L"陷阱触发，进入黑暗。 ");
                }
                state.eventPanel.open = false;
                break;
            case Event_ChestCoins:
                state.gold += 60;
                state.eventPanel.open = false;
                break;
            case Event_GambleRoll:
                if (RollPercent(50 + EffectiveLuck(state) * 4))
                {
                    OpenEvent(state, L"幸运之夜", L"骰子停在高点。", {
                        { Event_GambleClaimRelic, L"领取遗物", L"获得 1 个道具。" },
                        { Event_ChestCoins, L"领取金币", L"获得 60 金币。" }
                    });
                }
                else
                {
                    OpenEvent(state, L"厄运降临", L"你需要立刻做出补救。", {
                        { Event_GambleCleanse, L"支付 20 金币", L"缴纳赌债并移除风险。" },
                        { Event_ObeliskEmbrace, L"接受厄运", L"获得 120 金币，但承受诅咒。" }
                    });
                }
                break;
            case Event_GambleLeave:
                state.eventPanel.open = false;
                break;
            case Event_GambleClaimRelic:
                AddInventoryItem(state, RandomItem(state, false, false));
                state.eventPanel.open = false;
                break;
            case Event_GambleCleanse:
                if (state.gold >= 20)
                {
                    state.gold -= 20;
                }
                else
                {
                    state.run.darkness = true;
                }
                state.eventPanel.open = false;
                break;
            case Event_ObeliskPurify:
                if (state.gold >= 40)
                {
                    state.gold -= 40;
                    ClearRunCurses(state);
                    ++state.run.shields;
                }
                state.eventPanel.open = false;
                break;
            case Event_ObeliskEmbrace:
                state.gold += 120;
                state.run.darkness = true;
                state.run.curseMineBonus += 3;
                state.eventPanel.open = false;
                break;
            }
        }

        bool TryMetaClick(GameState& state, POINT pt)
        {
            if (!state.meta.open || !state.meta.panel.Contains(pt))
            {
                return false;
            }

            if (state.meta.upgradeScrollTrack.Contains(pt))
            {
                if (pt.y < state.meta.upgradeScrollThumb.top)
                {
                    ScrollMeta(state, -120);
                }
                else if (pt.y >= state.meta.upgradeScrollThumb.bottom)
                {
                    ScrollMeta(state, 120);
                }
                return true;
            }

            for (size_t i = 0; i < state.meta.buttons.size(); ++i)
            {
                if (state.meta.buttons[i].rect.Contains(pt))
                {
                    ApplyMetaUpgrade(state, state.meta.buttons[i].id);
                    return true;
                }
            }
            return true;
        }

        bool TryEventClick(GameState& state, POINT pt)
        {
            if (!state.eventPanel.open || !state.eventPanel.panel.Contains(pt))
            {
                return false;
            }
            for (size_t i = 0; i < state.eventPanel.options.size(); ++i)
            {
                if (state.eventPanel.options[i].rect.Contains(pt))
                {
                    HandleEventChoice(state, state.eventPanel.options[i].id);
                    PlayUiSound();
                    return true;
                }
            }
            return true;
        }

        bool TryShopClick(GameState& state, POINT pt)
        {
            if (!state.shopOpen || !state.shopRect.Contains(pt))
            {
                return false;
            }
            if (state.shopRefreshRect.Contains(pt))
            {
                int refreshCost = 20 + state.level * 3;
                if (state.gold >= refreshCost)
                {
                    state.gold -= refreshCost;
                    GenerateShop(state);
                    PushLog(state, L"商店刷新。 ");
                }
                return true;
            }
            for (size_t i = 0; i < state.shop.size(); ++i)
            {
                if (!state.shop[i].rect.Contains(pt))
                {
                    continue;
                }
                if (state.gold < state.shop[i].price)
                {
                    PushLog(state, L"金币不足。 ");
                    PlayUiSound();
                    return true;
                }
                state.gold -= state.shop[i].price;
                if (state.shop[i].def.permanent)
                {
                    UseImmediateItem(state, state.shop[i].def);
                }
                else
                {
                    AddInventoryItem(state, state.shop[i].def);
                }
                state.shop.erase(state.shop.begin() + i);
                if (state.shop.empty())
                {
                    state.shopOpen = false;
                }
                PlayUiSound();
                return true;
            }
            return true;
        }

        bool TryInventoryClick(GameState& state, POINT pt)
        {
            for (size_t i = 0; i < state.inventory.size(); ++i)
            {
                if (state.inventory[i].rect.Contains(pt))
                {
                    UseInventorySlot(state, i);
                    PlayUiSound();
                    return true;
                }
            }
            return false;
        }
    }

    void InitializeGameState(GameState& state, HWND hwnd, int width, int height)
    {
        state = GameState();
        state.hwnd = hwnd;
        state.screenWidth = width;
        state.screenHeight = height;
        LoadPersistentData(state);
        RefreshSaveSlotMetadata(state);
        LayoutUi(state);
        StartRun(state);
        StartLevel(state);
    }

    void ShutdownGameState(GameState& state)
    {
        if (state.level > state.upgrades.highLevel)
        {
            state.upgrades.highLevel = state.level;
        }
        SavePersistentData(state);
        RefreshSaveSlotMetadata(state);
    }

    void ResizeGameState(GameState& state, int width, int height)
    {
        state.screenWidth = width;
        state.screenHeight = height;
        LayoutUi(state);
    }

    void UpdateGame(GameState& state, float dt)
    {
        state.time += dt;
        state.boss.pulse += dt;
        state.vignettePulse += dt;
        if (state.boss.damageFlash > 0.0f)
        {
            state.boss.damageFlash -= dt * 1.7f;
            if (state.boss.damageFlash < 0.0f)
            {
                state.boss.damageFlash = 0.0f;
            }
        }
        if (state.hitFlash > 0.0f)
        {
            state.hitFlash -= dt * 2.2f;
            if (state.hitFlash < 0.0f)
            {
                state.hitFlash = 0.0f;
            }
        }

        if (state.transition.active)
        {
            state.transition.timer -= dt;
            if (state.transition.timer <= 0.0f)
            {
                state.transition.active = false;
            }
        }

        for (size_t i = 0; i < state.particles.size(); )
        {
            Particle& particle = state.particles[i];
            particle.life -= dt;
            particle.vy -= dt * 4.5f;
            particle.x += particle.vx * dt;
            particle.y += particle.vy * dt;
            particle.z += particle.vz * dt;
            if (particle.life <= 0.0f || particle.y < -2.0f)
            {
                state.particles.erase(state.particles.begin() + i);
            }
            else
            {
                ++i;
            }
        }

        if (state.boss.active)
        {
            UpdateBossPhase(state);
            if (state.boss.castTimer > 0.0f)
            {
                state.boss.castTimer -= dt;
                if (state.boss.castTimer <= 0.0f)
                {
                    ExecuteBossSkill(state);
                }
            }
            else
            {
                state.boss.skillCooldown -= dt;
                if (state.boss.skillCooldown <= 0.0f)
                {
                    StartBossSkill(state);
                }
            }
            state.postFxStrength = 0.28f + static_cast<float>(state.boss.phase) * 0.05f;
        }
        else
        {
            state.postFxStrength = state.run.darkness ? 0.34f : 0.18f;
        }
    }

    void BeginPanDrag(GameState& state, POINT pt)
    {
        state.camera.panning = true;
        state.camera.panMoved = false;
        state.camera.panLastMouse = pt;
        state.camera.panDownMouse = pt;
    }

    void UpdatePanDrag(GameState& state, POINT pt)
    {
        if (!state.camera.panning)
        {
            return;
        }

        int dx = pt.x - state.camera.panLastMouse.x;
        int dy = pt.y - state.camera.panLastMouse.y;
        int totalDx = pt.x - state.camera.panDownMouse.x;
        int totalDy = pt.y - state.camera.panDownMouse.y;
        if ((totalDx * totalDx + totalDy * totalDy) > 9)
        {
            state.camera.panMoved = true;
        }
        if (dx == 0 && dy == 0)
        {
            return;
        }

        float previousX = 0.0f;
        float previousZ = 0.0f;
        float currentX = 0.0f;
        float currentZ = 0.0f;
        if (ScreenToGroundPoint(state, state.camera.panLastMouse, previousX, previousZ)
            && ScreenToGroundPoint(state, pt, currentX, currentZ))
        {
            state.camera.targetX += previousX - currentX;
            state.camera.targetZ += previousZ - currentZ;
        }
        state.camera.panLastMouse = pt;
    }

    void EndPanDrag(GameState& state, POINT pt)
    {
        state.camera.panLastMouse = pt;
        state.camera.panning = false;
    }

    void HandleLeftClick(GameState& state, POINT pt, bool boardHit, int tileX, int tileY)
    {
        if (TryMetaClick(state, pt))
        {
            return;
        }
        if (TryEventClick(state, pt))
        {
            return;
        }
        if (TryShopClick(state, pt))
        {
            return;
        }
        if (TryInventoryClick(state, pt))
        {
            return;
        }
        if (!boardHit)
        {
            return;
        }

        Cell& cell = state.board[Index(state, tileX, tileY)];
        if (cell.revealed || cell.flagged)
        {
            return;
        }
        if (cell.mine)
        {
            SpawnExplosion(state, tileX, tileY, 0xffff5533u);
            if (state.run.shields > 0)
            {
                --state.run.shields;
                cell.flagged = true;
                PushLog(state, L"护盾抵消了一次爆炸。 ");
                PlayUiSound();
            }
            else
            {
                DamagePlayer(state, 1, L"踩中地雷");
                if (state.lives > 0)
                {
                    StartLevel(state);
                }
            }
            return;
        }

        int revealCount = 0;
        if (cell.adjacent == 0)
        {
            revealCount += RevealConnectedSafe(state, tileX, tileY);
        }
        else
        {
            cell.revealed = true;
            ++revealCount;
            if (state.boss.active)
            {
                state.boss.hp -= 1;
            }
        }
        if (state.run.revealRadius > 0)
        {
            revealCount += RevealWithRadius(state, tileX, tileY);
        }
        state.gold += revealCount;
        PlayRevealSound();
        TryLootDrop(state, revealCount);
        CheckBossDefeat(state);
        CheckWin(state);
    }

    void HandleRightClick(GameState& state, bool boardHit, int tileX, int tileY)
    {
        UNREFERENCED_PARAMETER(state);
        UNREFERENCED_PARAMETER(boardHit);
        UNREFERENCED_PARAMETER(tileX);
        UNREFERENCED_PARAMETER(tileY);
    }

    void HandleRightClickRelease(GameState& state, bool boardHit, int tileX, int tileY)
    {
        if (state.meta.open || state.eventPanel.open || state.shopOpen || !boardHit)
        {
            return;
        }
        Cell& cell = state.board[Index(state, tileX, tileY)];
        if (cell.revealed)
        {
            return;
        }
        cell.flagged = !cell.flagged;
        PlayUiSound();
    }

    void HandleKeyDown(GameState& state, WPARAM key)
    {
        if (key >= '1' && key <= '9')
        {
            UseInventorySlot(state, static_cast<size_t>(key - '1'));
            return;
        }

        switch (key)
        {
        case 'R':
            StartRun(state);
            StartLevel(state);
            PushLog(state, L"手动重开远征。 ");
            break;
        case 'M':
            state.meta.open = !state.meta.open;
            LayoutUi(state);
            break;
        case 'Q':
        case VK_LEFT:
            SetCameraRotation(state, -0.12f, 0.0f);
            break;
        case 'E':
        case VK_RIGHT:
            SetCameraRotation(state, 0.12f, 0.0f);
            break;
        case 'W':
        case VK_UP:
            SetCameraRotation(state, 0.0f, 0.08f);
            break;
        case 'S':
        case VK_DOWN:
            SetCameraRotation(state, 0.0f, -0.08f);
            break;
        case VK_OEM_PLUS:
        case VK_ADD:
            SetCameraZoom(state, -1.0f);
            break;
        case VK_OEM_MINUS:
        case VK_SUBTRACT:
            SetCameraZoom(state, 1.0f);
            break;
        }
    }

    void HandleMouseWheel(GameState& state, short delta)
    {
        if (state.meta.open)
        {
            ScrollMeta(state, delta > 0 ? -48 : 48);
            return;
        }
        SetCameraZoom(state, delta > 0 ? -1.0f : 1.0f);
    }

    void BeginCameraDrag(GameState& state, POINT pt)
    {
        state.camera.dragging = true;
        state.camera.dragMoved = false;
        state.camera.lastMouse = pt;
        state.camera.downMouse = pt;
    }

    void UpdateCameraDrag(GameState& state, POINT pt)
    {
        if (!state.camera.dragging)
        {
            return;
        }

        int dx = pt.x - state.camera.lastMouse.x;
        int dy = pt.y - state.camera.lastMouse.y;
        int totalDx = pt.x - state.camera.downMouse.x;
        int totalDy = pt.y - state.camera.downMouse.y;
        if ((totalDx * totalDx + totalDy * totalDy) > 9)
        {
            state.camera.dragMoved = true;
        }
        if (dx != 0 || dy != 0)
        {
            SetCameraRotation(state, dx * 0.012f, -dy * 0.01f);
            state.camera.lastMouse = pt;
        }
    }

    void EndCameraDrag(GameState& state, POINT pt)
    {
        state.camera.lastMouse = pt;
        state.camera.dragging = false;
    }

    void SetCameraRotation(GameState& state, float yawDelta, float pitchDelta)
    {
        state.camera.yaw += yawDelta;
        state.camera.pitch += pitchDelta;
        if (state.camera.pitch < 0.25f)
        {
            state.camera.pitch = 0.25f;
        }
        if (state.camera.pitch > 1.35f)
        {
            state.camera.pitch = 1.35f;
        }
    }

    void SetCameraZoom(GameState& state, float zoomDelta)
    {
        state.camera.distance += zoomDelta;
        if (state.camera.distance < 7.0f)
        {
            state.camera.distance = 7.0f;
        }
        if (state.camera.distance > 28.0f)
        {
            state.camera.distance = 28.0f;
        }
    }
}
