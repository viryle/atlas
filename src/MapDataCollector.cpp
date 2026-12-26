#include "MapDataCollector.h"
#include "CustomPinStore.h"
#include "Settings.h"

namespace Atlas
{
    namespace
    {
        constexpr float kRadToDeg = 57.2957795f;
        // Exact Tamriel worldspace bounds matching assets/skyrim_map.webp (cells X:[-58,62], Y:[-44,52])
        constexpr float kMinWorldX = -237568.0f;
        constexpr float kMaxWorldX =  253952.0f;
        constexpr float kMinWorldY = -180224.0f;
        constexpr float kMaxWorldY =  212992.0f;
        constexpr float kCanvasW = 1200.0f;
        constexpr float kCanvasH = 960.0f;

        std::pair<float, float> WorldToCanvas(float wx, float wy)
        {
            const float nx = (wx - kMinWorldX) / (kMaxWorldX - kMinWorldX);
            const float ny = (kMaxWorldY - wy) / (kMaxWorldY - kMinWorldY);
            return { nx * kCanvasW, ny * kCanvasH };
        }
    }

    std::string MapDataCollector::FormatFormID(RE::FormID id)
    {
        char buf[16]{};
        std::snprintf(buf, sizeof(buf), "0x%08X", id);
        return std::string(buf);
    }

    std::string MapDataCollector::FormatTamrielDate()
    {
        auto* cal = RE::Calendar::GetSingleton();
        if (!cal) {
            return "4E 201";
        }
        const auto day = static_cast<int>(cal->GetDay());
        const auto year = static_cast<int>(cal->GetYear());
        std::string month = cal->GetMonthName();
        if (month.empty()) {
            month = "Last Seed";
        }

        const char* suffix = "th";
        if (day % 100 < 11 || day % 100 > 13) {
            if (day % 10 == 1) suffix = "st";
            else if (day % 10 == 2) suffix = "nd";
            else if (day % 10 == 3) suffix = "rd";
        }

        char buf[96]{};
        std::snprintf(buf, sizeof(buf), "%d%s of %s, 4E %d", day, suffix, month.c_str(), year);
        return std::string(buf);
    }

    std::string MapDataCollector::MapMarkerTypeToCategory(RE::MARKER_TYPE type)
    {
        using MT = RE::MARKER_TYPE;
        switch (type) {
        case MT::kCity:
        case MT::kWhiterunCapitol:
        case MT::kSolitudeCapitol:
        case MT::kWindhelmCapitol:
        case MT::kRiftenCapitol:
        case MT::kMarkarthCapitol:
        case MT::kFalkreathCapitol:
        case MT::kMorthalCapitol:
        case MT::kDawnstarCapitol:
        case MT::kWinterholdCapitol:
            return "city";
        case MT::kTown:
        case MT::kSettlement:
        case MT::kOrcStronghold:
        case MT::kShack:
        case MT::kNordicDwelling:
        case MT::kDLC02RavenRock:
            return "town";
        case MT::kNordicRuin:
            return "nordic_ruin";
        case MT::kDwemerRuin:
            return "dwemer_ruin";
        case MT::kFort:
        case MT::kImperialTower:
        case MT::kNordicTower:
        case MT::kLighthouse:
        case MT::kDLC02TelvanniTower:
            return "fort";
        case MT::kCave:
        case MT::kPass:
        case MT::kClearing:
            return "cave";
        case MT::kMine:
        case MT::kSmelter:
            return "mine";
        case MT::kCamp:
        case MT::kImperialCamp:
        case MT::kStormcloakCamp:
            return "camp";
        case MT::kGiantCamp:
            return "giant_camp";
        case MT::kDragonLair:
            return "dragon_lair";
        case MT::kDoomstone:
        case MT::kDLC02StandingStone:
            return "standing_stone";
        case MT::kShrine:
        case MT::kAltar:
        case MT::kDLC02MiraakTemple:
            return "shrine";
        case MT::kFarm:
        case MT::kWoodMill:
        case MT::kWheatMill:
            return "farm_mill";
        case MT::kStable:
        case MT::kDocks:
        case MT::kShipwreck:
            return "stable_dock";
        case MT::kGrove:
        case MT::kLandmark:
        case MT::kRock:
        case MT::kRiftenCastle:
        case MT::kWindhelmCastle:
        case MT::kWhiterunCastle:
        case MT::kSolitudeCastle:
        case MT::kMarkarthCastle:
        case MT::kWinterholdCastle:
        case MT::kMorthalCastle:
        case MT::kFalkreathCastle:
        case MT::kDawnstarCastle:
        case MT::kDLC02CastleKarstaag:
        default:
            return "castle";
        }
    }

    nlohmann::json MapDataCollector::CollectLocalCellInfo(RE::PlayerCharacter* player)
    {
        nlohmann::json local = nlohmann::json::object();
        auto* cell = player->GetParentCell();
        const bool isInterior = cell && cell->IsInteriorCell();
        const char* cellName = (cell && cell->GetFullName() && cell->GetFullName()[0] != '\0')
            ? cell->GetFullName()
            : "Skyrim";

        local["cellName"] = cellName;
        local["isInterior"] = isInterior;
        local["playerZ"] = player->GetPosition().z;

        // Auto-detect whether this interior cell has stacked multi-floor geometry
        // (exterior/city cells like Whiterun never trigger multi-floor layers).
        float minZ = player->GetPosition().z;
        float maxZ = player->GetPosition().z;
        nlohmann::json doors = nlohmann::json::array();

        if (isInterior && cell) {
            cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                if (!ref) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto pos = ref->GetPosition();
                if (ref->extraList.HasType<RE::ExtraTeleport>()) {
                    minZ = std::min(minZ, pos.z);
                    maxZ = std::max(maxZ, pos.z);
                    const char* dname = ref->GetName();
                    doors.push_back({
                        { "name", (dname && dname[0] != '\0') ? dname : "Door" },
                        { "x", pos.x },
                        { "y", pos.y },
                        { "z", pos.z }
                    });
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }

        const float zSpan = maxZ - minZ;
        local["isMultiFloor"] = isInterior && (zSpan >= 450.0f);
        local["minZ"] = minZ;
        local["maxZ"] = maxZ;
        local["doors"] = std::move(doors);
        return local;
    }

    nlohmann::json MapDataCollector::CollectSnapshot()
    {
        nlohmann::json snap = nlohmann::json::object();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return snap;
        }

        const auto& settings = Settings::GetSingleton();
        const auto pos = player->GetPosition();
        const auto [px, py] = WorldToCanvas(pos.x, pos.y);
        const float headingDeg = pos.z == pos.z ? (player->GetAngleZ() * kRadToDeg) : 0.0f;

        std::string holdName = "Skyrim";
        if (auto* loc = player->GetCurrentLocation(); loc && loc->GetName() && loc->GetName()[0] != '\0') {
            holdName = loc->GetName();
        }

        snap["date"] = FormatTamrielDate();
        snap["player"] = {
            { "x", px },
            { "y", py },
            { "worldX", pos.x },
            { "worldY", pos.y },
            { "worldZ", pos.z },
            { "heading", headingDeg },
            { "hold", holdName }
        };

        // Collect map markers strictly respecting lore-friendly visibility rules:
        // Only include discovered (kCanTravelTo) or rumored/book-revealed (kVisible) markers.
        // Completely hidden markers (flags == 0) are excluded unless bShowHiddenMarkers=true.
        nlohmann::json locations = nlohmann::json::array();
        const auto& markers = player->GetPlayerRuntimeData().currentMapMarkers;
        for (const auto& handle : markers) {
            auto ref = handle.get();
            if (!ref) {
                continue;
            }
            auto* extra = ref->extraList.GetByType<RE::ExtraMapMarker>();
            if (!extra || !extra->mapData) {
                continue;
            }
            const auto flags = extra->mapData->flags;
            const bool isVisible = flags.any(RE::MapMarkerData::Flag::kVisible);
            const bool canTravel = flags.any(RE::MapMarkerData::Flag::kCanTravelTo);

            if (!isVisible && !canTravel && !settings.showHiddenMarkers) {
                continue;
            }

            const char* locName = extra->mapData->locationName.GetFullName();
            if (!locName || locName[0] == '\0') {
                continue;
            }

            const auto mpos = ref->GetPosition();
            const auto [mx, my] = WorldToCanvas(mpos.x, mpos.y);

            bool cleared = false;
            std::string markerHold = "Skyrim";
            if (auto* loc = ref->GetCurrentLocation()) {
                cleared = loc->cleared;
                if (loc->parentLoc && loc->parentLoc->GetName() && loc->parentLoc->GetName()[0] != '\0') {
                    markerHold = loc->parentLoc->GetName();
                } else if (loc->GetName() && loc->GetName()[0] != '\0') {
                    markerHold = loc->GetName();
                }
            }

            const auto formIdStr = FormatFormID(ref->GetFormID());
            locations.push_back({
                { "id", formIdStr },
                { "formId", formIdStr },
                { "name", locName },
                { "hold", markerHold },
                { "type", MapMarkerTypeToCategory(extra->mapData->type.get()) },
                { "x", mx },
                { "y", my },
                { "discovered", canTravel },
                { "cleared", cleared },
                { "desc", canTravel ? "Discovered location available for fast travel." : "Marked on your map from rumors or texts." }
            });
        }
        snap["locations"] = std::move(locations);

        // Collect active & running player quests
        nlohmann::json quests = nlohmann::json::array();
        if (auto* handler = RE::TESDataHandler::GetSingleton()) {
            for (auto* quest : handler->GetFormArray<RE::TESQuest>()) {
                if (!quest || !quest->IsRunning() || quest->IsCompleted()) {
                    continue;
                }
                const char* qname = quest->GetFullName();
                if (!qname || qname[0] == '\0') {
                    continue;
                }

                std::string objectiveText;
                for (auto* obj : quest->objectives) {
                    if (obj && obj->state == RE::QUEST_OBJECTIVE_STATE::kDisplayed) {
                        if (obj->displayText.c_str() && obj->displayText.c_str()[0] != '\0') {
                            objectiveText = obj->displayText.c_str();
                            break;
                        }
                    }
                }
                if (objectiveText.empty()) {
                    continue;
                }

                const auto qid = FormatFormID(quest->GetFormID());
                quests.push_back({
                    { "id", qid },
                    { "formId", qid },
                    { "title", qname },
                    { "category", "side" },
                    { "categoryLabel", "Active Quest" },
                    { "tracked", quest->IsActive() },
                    { "objective", objectiveText },
                    { "summary", objectiveText }
                });
            }
        }
        snap["quests"] = std::move(quests);
        snap["local"] = CollectLocalCellInfo(player);
        snap["customPins"] = CustomPinStore::GetSingleton().LoadForCurrentCharacter();

        return snap;
    }
}
