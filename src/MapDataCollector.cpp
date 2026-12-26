#include "MapDataCollector.h"
#include "CustomPinStore.h"
#include "Settings.h"

#include <unordered_map>
#include <unordered_set>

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

        std::pair<std::string, std::string> ClassifyQuestType(RE::QUEST_DATA::Type type)
        {
            using QT = RE::QUEST_DATA::Type;
            switch (type) {
            case QT::kMainQuest:
            case QT::kDLC01_Vampire:
            case QT::kDLC02_Dragonborn:
                return { "main", "Main Quest" };
            case QT::kMagesGuild:
                return { "guild", "College of Winterhold" };
            case QT::kThievesGuild:
                return { "guild", "Thieves Guild" };
            case QT::kDarkBrotherhood:
                return { "guild", "Dark Brotherhood" };
            case QT::kCompanionsQuest:
                return { "guild", "The Companions" };
            case QT::kDaedric:
                return { "daedric", "Daedric" };
            case QT::kCivilWar:
                return { "side", "Civil War" };
            case QT::kMiscellaneous:
                return { "side", "Miscellaneous" };
            default:
                return { "side", "Side Quest" };
            }
        }

        std::string ClassifyFloorTier(float z, float minZ, float maxZ, bool isMultiFloor)
        {
            if (!isMultiFloor || (maxZ - minZ) < 1.0f) {
                return "main";
            }
            const float norm = (z - minZ) / (maxZ - minZ);
            if (norm >= 0.66f) {
                return "upper";
            }
            if (norm <= 0.33f) {
                return "lower";
            }
            return "main";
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

        const auto ppos = player->GetPosition();
        const float pHeading = player->GetAngleZ() * kRadToDeg;

        struct RawBlock {
            float x, y, z, w, h, rotDeg;
            std::string kind;
        };
        struct RawDoor {
            std::string name;
            float x, y, z;
        };

        std::vector<RawBlock> rawBlocks;
        std::vector<RawDoor> rawDoors;
        rawBlocks.reserve(256);

        float minX = ppos.x - 900.0f;
        float maxX = ppos.x + 900.0f;
        float minY = ppos.y - 900.0f;
        float maxY = ppos.y + 900.0f;
        float minZ = ppos.z;
        float maxZ = ppos.z;

        if (cell) {
            constexpr float kMaxExteriorDist = 5200.0f;
            cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                if (!ref || ref->IsDisabled() || ref->IsDeleted()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto pos = ref->GetPosition();
                if (!isInterior) {
                    const float dx = pos.x - ppos.x;
                    const float dy = pos.y - ppos.y;
                    if ((dx * dx + dy * dy) > (kMaxExteriorDist * kMaxExteriorDist)) {
                        return RE::BSContainer::ForEachResult::kContinue;
                    }
                }

                // Teleport doors / exits
                if (ref->extraList.HasType<RE::ExtraTeleport>()) {
                    minX = std::min(minX, pos.x);
                    maxX = std::max(maxX, pos.x);
                    minY = std::min(minY, pos.y);
                    maxY = std::max(maxY, pos.y);
                    minZ = std::min(minZ, pos.z);
                    maxZ = std::max(maxZ, pos.z);
                    const char* dname = ref->GetName();
                    rawDoors.push_back({ (dname && dname[0] != '\0') ? dname : "Door", pos.x, pos.y, pos.z });
                    return RE::BSContainer::ForEachResult::kContinue;
                }

                // Architectural statics / rooms / buildings for local parchment blueprint
                if (rawBlocks.size() >= 360) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                auto* base = ref->GetBaseObject();
                if (!base) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto ftype = base->GetFormType();
                if (ftype != RE::FormType::Static && ftype != RE::FormType::MovableStatic && ftype != RE::FormType::Door) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                auto* bound = base->As<RE::TESBoundObject>();
                if (!bound) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }

                const float scale = ref->GetScale();
                const float bw = std::abs(static_cast<float>(bound->boundData.boundMax.x - bound->boundData.boundMin.x)) * scale;
                const float bh = std::abs(static_cast<float>(bound->boundData.boundMax.y - bound->boundData.boundMin.y)) * scale;
                // Keep meaningful rooms, halls, walls, and buildings (skip tiny clutter & huge terrain planes)
                if (bw < 130.0f && bh < 130.0f) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                if (bw > 4800.0f || bh > 4800.0f) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }

                minX = std::min(minX, pos.x - bw * 0.5f);
                maxX = std::max(maxX, pos.x + bw * 0.5f);
                minY = std::min(minY, pos.y - bh * 0.5f);
                maxY = std::max(maxY, pos.y + bh * 0.5f);
                minZ = std::min(minZ, pos.z);
                maxZ = std::max(maxZ, pos.z);

                rawBlocks.push_back({
                    pos.x,
                    pos.y,
                    pos.z,
                    std::clamp(bw, 80.0f, 2600.0f),
                    std::clamp(bh, 80.0f, 2600.0f),
                    ref->GetAngleZ() * kRadToDeg,
                    (bw > 520.0f || bh > 520.0f) ? "room" : "wall"
                });

                return RE::BSContainer::ForEachResult::kContinue;
            });
        }

        const float zSpan = maxZ - minZ;
        const bool isMultiFloor = isInterior && (zSpan >= 420.0f);

        // Uniform aspect-preserving projection into 1200x960 local blueprint canvas (with margin)
        const float spanX = std::max(1200.0f, maxX - minX);
        const float spanY = std::max(1000.0f, maxY - minY);
        const float padX = 140.0f;
        const float padY = 120.0f;
        const float availW = kCanvasW - padX * 2.0f;
        const float availH = kCanvasH - padY * 2.0f;
        const float pxScale = std::min(availW / spanX, availH / spanY);
        const float midX = (minX + maxX) * 0.5f;
        const float midY = (minY + maxY) * 0.5f;

        auto toLocalX = [&](float wx) { return kCanvasW * 0.5f + (wx - midX) * pxScale; };
        auto toLocalY = [&](float wy) { return kCanvasH * 0.5f - (wy - midY) * pxScale; };

        nlohmann::json blocksJson = nlohmann::json::array();
        for (const auto& b : rawBlocks) {
            blocksJson.push_back({
                { "x", toLocalX(b.x) },
                { "y", toLocalY(b.y) },
                { "w", std::max(6.0f, b.w * pxScale) },
                { "h", std::max(6.0f, b.h * pxScale) },
                { "rot", b.rotDeg },
                { "floor", ClassifyFloorTier(b.z, minZ, maxZ, isMultiFloor) },
                { "kind", b.kind }
            });
        }

        nlohmann::json doorsJson = nlohmann::json::array();
        for (const auto& d : rawDoors) {
            doorsJson.push_back({
                { "name", d.name },
                { "x", toLocalX(d.x) },
                { "y", toLocalY(d.y) },
                { "z", d.z },
                { "floor", ClassifyFloorTier(d.z, minZ, maxZ, isMultiFloor) }
            });
        }

        local["cellName"] = cellName;
        local["isInterior"] = isInterior;
        local["isMultiFloor"] = isMultiFloor;
        local["playerX"] = toLocalX(ppos.x);
        local["playerY"] = toLocalY(ppos.y);
        local["playerZ"] = ppos.z;
        local["playerHeading"] = pHeading;
        local["playerFloor"] = ClassifyFloorTier(ppos.z, minZ, maxZ, isMultiFloor);
        local["minZ"] = minZ;
        local["maxZ"] = maxZ;
        local["blocks"] = std::move(blocksJson);
        local["doors"] = std::move(doorsJson);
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
        const float headingDeg = (pos.z == pos.z) ? (player->GetAngleZ() * kRadToDeg) : 0.0f;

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

        // Collect ALL Tamriel map markers from Tamriel's persistent cell (FormID 0x0000003C)
        // plus player->currentMapMarkers as fallback, deduplicated by FormID.
        nlohmann::json locations = nlohmann::json::array();
        std::unordered_set<RE::FormID> seenMarkers;
        // Map BGSLocation* -> {mx, my, formIdStr} so interior quest targets resolve to exterior entrances!
        struct MarkerAnchor {
            float x;
            float y;
            std::string formId;
        };
        std::unordered_map<const RE::BGSLocation*, MarkerAnchor> locationAnchors;

        auto processMarkerRef = [&](RE::TESObjectREFR* ref) {
            if (!ref || ref->IsDisabled() || ref->IsDeleted()) {
                return;
            }
            const auto fid = ref->GetFormID();
            if (!seenMarkers.insert(fid).second) {
                return;
            }
            auto* extra = ref->extraList.GetByType<RE::ExtraMapMarker>();
            if (!extra || !extra->mapData) {
                return;
            }

            const auto mpos = ref->GetPosition();
            const auto [mx, my] = WorldToCanvas(mpos.x, mpos.y);
            const auto formIdStr = FormatFormID(fid);

            // Always record location anchor (even if undiscovered) so active quest arrows still point accurately
            if (auto* loc = ref->GetCurrentLocation()) {
                locationAnchors.try_emplace(loc, MarkerAnchor{ mx, my, formIdStr });
            }

            const auto flags = extra->mapData->flags;
            const bool isVisible = flags.any(RE::MapMarkerData::Flag::kVisible);
            const bool canTravel = flags.any(RE::MapMarkerData::Flag::kCanTravelTo);

            // Strict lore-friendly rule: exclude completely unrevealed markers unless bShowHiddenMarkers=true
            if (!isVisible && !canTravel && !settings.showHiddenMarkers) {
                return;
            }

            const char* locName = extra->mapData->locationName.GetFullName();
            if (!locName || locName[0] == '\0') {
                return;
            }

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
        };

        // 1. Primary source: Tamriel persistent cell (holds all ~350+ Skyrim map markers)
        auto* tamriel = RE::TESForm::LookupByID<RE::TESWorldSpace>(0x0000003C);
        if (!tamriel) {
            tamriel = player->GetWorldspace();
        }
        if (tamriel && tamriel->persistentCell) {
            tamriel->persistentCell->ForEachReference([&](RE::TESObjectREFR* ref) {
                processMarkerRef(ref);
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }

        // 2. Secondary fallback: player->currentMapMarkers
        const auto& markers = player->GetPlayerRuntimeData().currentMapMarkers;
        for (const auto& handle : markers) {
            if (auto ref = handle.get()) {
                processMarkerRef(ref.get());
            }
        }

        logger::info("Atlas snapshot: collected {} visible map markers.", locations.size());
        snap["locations"] = std::move(locations);

        // Collect active & running player quests WITH resolved map target coordinates!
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
                bool hasTarget = false;
                float targetX = 0.0f;
                float targetY = 0.0f;
                std::string targetId;

                for (auto* obj : quest->objectives) {
                    if (!obj || obj->state != RE::QUEST_OBJECTIVE_STATE::kDisplayed) {
                        continue;
                    }
                    if (objectiveText.empty() && obj->displayText.c_str() && obj->displayText.c_str()[0] != '\0') {
                        objectiveText = obj->displayText.c_str();
                    }

                    // Resolve quest target alias -> world canvas coordinates
                    if (!hasTarget && obj->targets && obj->numTargets > 0) {
                        for (std::uint32_t i = 0; i < obj->numTargets; ++i) {
                            auto* t = obj->targets[i];
                            if (!t) {
                                continue;
                            }
                            auto handle = quest->GetAliasedRef(t->alias);
                            auto tref = handle.get();
                            if (!tref) {
                                continue;
                            }

                            auto* tcell = tref->GetParentCell();
                            if (tcell && !tcell->IsInteriorCell()) {
                                const auto tp = tref->GetPosition();
                                const auto [tx, ty] = WorldToCanvas(tp.x, tp.y);
                                if (tx >= 0.0f && tx <= kCanvasW && ty >= 0.0f && ty <= kCanvasH) {
                                    targetX = tx;
                                    targetY = ty;
                                    hasTarget = true;
                                    break;
                                }
                            } else {
                                // Target is inside an interior cell: resolve via its BGSLocation anchor
                                for (auto* loc = tref->GetCurrentLocation(); loc; loc = loc->parentLoc) {
                                    if (auto it = locationAnchors.find(loc); it != locationAnchors.end()) {
                                        targetX = it->second.x;
                                        targetY = it->second.y;
                                        targetId = it->second.formId;
                                        hasTarget = true;
                                        break;
                                    }
                                }
                                if (hasTarget) {
                                    break;
                                }
                            }
                        }
                    }
                }

                if (objectiveText.empty()) {
                    continue;
                }

                const auto [cat, catLabel] = ClassifyQuestType(quest->GetType());
                const auto qid = FormatFormID(quest->GetFormID());
                nlohmann::json qj = {
                    { "id", qid },
                    { "formId", qid },
                    { "title", qname },
                    { "category", cat },
                    { "categoryLabel", catLabel },
                    { "tracked", quest->IsActive() },
                    { "objective", objectiveText },
                    { "summary", objectiveText }
                };
                if (hasTarget) {
                    qj["targetX"] = targetX;
                    qj["targetY"] = targetY;
                    if (!targetId.empty()) {
                        qj["targetId"] = targetId;
                    }
                }
                quests.push_back(std::move(qj));
            }
        }
        snap["quests"] = std::move(quests);
        snap["local"] = CollectLocalCellInfo(player);
        snap["customPins"] = CustomPinStore::GetSingleton().LoadForCurrentCharacter();

        return snap;
    }
}
