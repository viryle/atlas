#pragma once

namespace Atlas
{
    class CustomPinStore
    {
    public:
        static CustomPinStore& GetSingleton();

        nlohmann::json LoadForCurrentCharacter();
        void SaveForCurrentCharacter(const nlohmann::json& payload);

    private:
        std::filesystem::path GetStorePath() const;
        std::string GetCharacterKey() const;
        std::mutex mutex_;
    };
}
