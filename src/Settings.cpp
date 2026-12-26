#include "Settings.h"

namespace Atlas
{
    Settings& Settings::GetSingleton()
    {
        static Settings instance;
        return instance;
    }

    void Settings::Load()
    {
        constexpr auto iniPath = "Data/SKSE/Plugins/Atlas.ini";
        CSimpleIniA ini;
        ini.SetUnicode();

        if (ini.LoadFile(iniPath) < 0) {
            logger::info("Atlas.ini not found at '{}', using defaults.", iniPath);
            return;
        }

        toggleKey = static_cast<std::uint32_t>(ini.GetLongValue("Controls", "iToggleKey", static_cast<long>(toggleKey)));
        interceptVanillaMap = ini.GetBoolValue("General", "bInterceptVanillaMap", interceptVanillaMap);
        showHiddenMarkers = ini.GetBoolValue("General", "bShowHiddenMarkers", showHiddenMarkers);
        pauseGame = ini.GetBoolValue("General", "bPauseGame", pauseGame);

        logger::info("Loaded Atlas.ini (toggleKey={}, interceptVanillaMap={}, showHiddenMarkers={}, pauseGame={})",
            toggleKey, interceptVanillaMap, showHiddenMarkers, pauseGame);
    }
}
