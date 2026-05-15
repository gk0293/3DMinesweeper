#include "SaveSystem.h"
#include <fstream>
#include <string>

namespace Minesweeper3D
{
    namespace
    {
        std::string SaveFilePath(int slot)
        {
            return std::string("upgrades_slot") + std::to_string(slot + 1) + ".txt";
        }

        void LoadSlotInfo(SaveSlotInfo& info, int slot)
        {
            info = SaveSlotInfo();
            std::ifstream file(SaveFilePath(slot));
            if (!file)
            {
                return;
            }

            file >> info.extraLives
                 >> info.startingGold
                 >> info.scanner
                 >> info.merchantDiscount
                 >> info.luck
                 >> info.essence
                 >> info.highLevel;
            info.used = true;
        }
    }

    void LoadPersistentData(GameState& state)
    {
        LoadPersistentData(state, state.currentSaveSlot);
    }

    void SavePersistentData(GameState const& state)
    {
        SavePersistentData(state, state.currentSaveSlot);
    }

    void LoadPersistentData(GameState& state, int slot)
    {
        state.upgrades = UpgradeState();
        state.currentSaveSlot = slot;
        std::ifstream file(SaveFilePath(slot));
        if (!file)
        {
            RefreshSaveSlotMetadata(state);
            return;
        }

        file >> state.upgrades.extraLives
             >> state.upgrades.startingGold
             >> state.upgrades.scanner
             >> state.upgrades.merchantDiscount
             >> state.upgrades.luck
             >> state.upgrades.essence
             >> state.upgrades.highLevel;
        RefreshSaveSlotMetadata(state);
    }

    void SavePersistentData(GameState const& state, int slot)
    {
        std::ofstream file(SaveFilePath(slot), std::ios::trunc);
        if (!file)
        {
            return;
        }

        file << state.upgrades.extraLives << ' '
             << state.upgrades.startingGold << ' '
             << state.upgrades.scanner << ' '
             << state.upgrades.merchantDiscount << ' '
             << state.upgrades.luck << ' '
             << state.upgrades.essence << ' '
             << state.upgrades.highLevel;
    }

    void RefreshSaveSlotMetadata(GameState& state)
    {
        state.saveSlots.assign(3, SaveSlotInfo());
        for (int i = 0; i < 3; ++i)
        {
            LoadSlotInfo(state.saveSlots[i], i);
        }
    }
}
