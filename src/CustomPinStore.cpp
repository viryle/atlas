#include "CustomPinStore.h"

namespace Atlas
{
    CustomPinStore& CustomPinStore::GetSingleton()
    {
        static CustomPinStore instance;
        return instance;
    }

    std::filesystem::path CustomPinStore::GetStorePath() const
    {
        return std::filesystem::path("Data/SKSE/Plugins/Atlas_Pins.json");
    }

    std::string CustomPinStore::GetCharacterKey() const
    {
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            if (const char* name = player->GetName(); name && name[0] != '\0') {
                return std::string(name);
            }
        }
        return "Default";
    }

    nlohmann::json CustomPinStore::LoadForCurrentCharacter()
    {
        std::scoped_lock lock(mutex_);
        const auto path = GetStorePath();
        if (!std::filesystem::exists(path)) {
            return nlohmann::json{ { "pins", nlohmann::json::array() }, { "activeCompassId", nullptr } };
        }

        try {
            std::ifstream in(path);
            nlohmann::json root;
            in >> root;
            const auto key = GetCharacterKey();
            if (root.is_object() && root.contains(key) && root[key].is_object()) {
                return root[key];
            }
        } catch (const std::exception& e) {
            logger::warn("Failed to read Atlas_Pins.json: {}", e.what());
        }

        return nlohmann::json{ { "pins", nlohmann::json::array() }, { "activeCompassId", nullptr } };
    }

    void CustomPinStore::SaveForCurrentCharacter(const nlohmann::json& payload)
    {
        std::scoped_lock lock(mutex_);
        const auto path = GetStorePath();
        nlohmann::json root = nlohmann::json::object();

        if (std::filesystem::exists(path)) {
            try {
                std::ifstream in(path);
                in >> root;
                if (!root.is_object()) {
                    root = nlohmann::json::object();
                }
            } catch (...) {
                root = nlohmann::json::object();
            }
        }

        root[GetCharacterKey()] = payload;

        try {
            std::filesystem::create_directories(path.parent_path());
            std::ofstream out(path);
            out << root.dump(2);
        } catch (const std::exception& e) {
            logger::error("Failed to save Atlas_Pins.json: {}", e.what());
        }
    }
}
