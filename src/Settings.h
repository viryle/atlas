#pragma once

namespace Atlas
{
    struct Settings
    {
        // DirectInput scan code (50 = M)
        std::uint32_t toggleKey = 50;
        // Intercept Skyrim's vanilla MapMenu when opened
        bool interceptVanillaMap = true;
        // Lore-friendly default: never reveal completely hidden (flags == 0) markers
        bool showHiddenMarkers = false;
        // Pause game while Atlas is open
        bool pauseGame = true;

        static Settings& GetSingleton();
        void Load();
    };
}
