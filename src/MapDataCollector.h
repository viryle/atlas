#pragma once

namespace Atlas
{
    class MapDataCollector
    {
    public:
        static nlohmann::json CollectSnapshot();

    private:
        static std::string MapMarkerTypeToCategory(RE::MARKER_TYPE type);
        static std::string FormatTamrielDate();
        static std::string FormatFormID(RE::FormID id);
        static nlohmann::json CollectLocalCellInfo(RE::PlayerCharacter* player);
    };
}
