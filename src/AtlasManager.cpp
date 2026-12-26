#include "AtlasManager.h"
#include "CustomPinStore.h"
#include "MapDataCollector.h"
#include "Settings.h"

namespace Atlas
{
    namespace
    {
        RE::UI::Create_t* g_originalMapMenuCreator = nullptr;

        // Lightweight valid RE::IMenu returned instead of vanilla MapMenu so SkyrimSE.exe
        // never dereferences nullptr AND PlayerCamera / ImprovedCameraSE is never touched.
        class AtlasStubMenu final : public RE::IMenu
        {
        public:
            AtlasStubMenu()
            {
                depthPriority = 0;
                menuFlags.reset();
                inputContext = Context::kNone;
            }

            RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& a_message) override
            {
                if (a_message.type == RE::UI_MESSAGE_TYPE::kShow) {
                    if (auto* queue = RE::UIMessageQueue::GetSingleton()) {
                        queue->AddMessage(RE::MapMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
                    }
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([]() {
                            auto& mgr = AtlasManager::GetSingleton();
                            if (!mgr.IsOpen()) {
                                mgr.Open();
                            }
                        });
                    }
                    return RE::UI_MESSAGE_RESULTS::kHandled;
                }
                return RE::IMenu::ProcessMessage(a_message);
            }

            void AdvanceMovie(float, std::uint32_t) override {}
        };

        RE::IMenu* InterceptMapMenuCreate()
        {
            return new AtlasStubMenu();
        }
    }

    AtlasManager& AtlasManager::GetSingleton()
    {
        static AtlasManager instance;
        return instance;
    }

    void AtlasManager::Initialize()
    {
        prisma_ = PRISMA_UI_API::RequestPluginAPI<PRISMA_UI_API::IVPrismaUI1>();
        if (!prisma_) {
            logger::error("PrismaUI.dll not found! Please install Prisma UI to use Atlas.");
            return;
        }

        view_ = prisma_->CreateView("Atlas/index.html", &AtlasManager::OnDomReady);
        if (!prisma_->IsValid(view_)) {
            logger::error("Failed to create PrismaUI view for Atlas/index.html");
            return;
        }

        prisma_->Hide(view_);

        // Cleanly intercept vanilla MapMenu before it is ever constructed
        if (Settings::GetSingleton().interceptVanillaMap) {
            if (auto* ui = RE::UI::GetSingleton()) {
                if (auto it = ui->menuMap.find(RE::MapMenu::MENU_NAME); it != ui->menuMap.end()) {
                    g_originalMapMenuCreator = it->second.create;
                    it->second.create = &InterceptMapMenuCreate;
                    logger::info("Intercepted vanilla MapMenu creator cleanly (camera-safe).");
                }
            }
        }

        if (auto* inputMgr = RE::BSInputDeviceManager::GetSingleton()) {
            inputMgr->AddEventSink(this);
        }

        logger::info("Atlas initialized successfully with PrismaUI view {}", view_);
    }

    void AtlasManager::OnDomReady(PrismaView view)
    {
        auto& self = GetSingleton();
        self.domReady_ = true;
        if (!self.prisma_) {
            return;
        }

        self.prisma_->RegisterJSListener(view, "atlas_close", &AtlasManager::OnJsClose);
        self.prisma_->RegisterJSListener(view, "atlas_fastTravel", &AtlasManager::OnJsFastTravel);
        self.prisma_->RegisterJSListener(view, "atlas_toggleQuest", &AtlasManager::OnJsToggleQuest);
        self.prisma_->RegisterJSListener(view, "atlas_savePins", &AtlasManager::OnJsSavePins);
        self.prisma_->RegisterJSListener(view, "atlas_setCompass", &AtlasManager::OnJsSetCompass);
        self.prisma_->RegisterJSListener(view, "atlas_clearCompass", &AtlasManager::OnJsClearCompass);

        logger::info("Atlas DOM ready and JS listeners registered.");
    }

    void AtlasManager::Toggle()
    {
        if (isOpen_) {
            Close();
        } else {
            Open();
        }
    }

    void AtlasManager::Open()
    {
        if (!prisma_ || !domReady_ || !prisma_->IsValid(view_) || isOpen_) {
            return;
        }

        // If opened from the Tab TweenMenu, close TweenMenu cleanly first
        if (auto* ui = RE::UI::GetSingleton(); ui && ui->IsMenuOpen(RE::TweenMenu::MENU_NAME)) {
            if (auto* queue = RE::UIMessageQueue::GetSingleton()) {
                queue->AddMessage(RE::TweenMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
            }
        }

        isOpen_ = true;
        PushLiveSnapshot();
        prisma_->Show(view_);
        prisma_->Focus(view_, Settings::GetSingleton().pauseGame);
    }

    void AtlasManager::Close()
    {
        if (!prisma_ || !prisma_->IsValid(view_) || !isOpen_) {
            return;
        }

        isOpen_ = false;
        prisma_->Unfocus(view_);
        prisma_->Hide(view_);
    }

    void AtlasManager::PushLiveSnapshot()
    {
        if (!prisma_ || !domReady_) {
            return;
        }
        try {
            const auto snapshot = MapDataCollector::CollectSnapshot();
            prisma_->InteropCall(view_, "AtlasReceiveState", snapshot.dump().c_str());
        } catch (const std::exception& e) {
            logger::error("Failed to push Atlas live snapshot: {}", e.what());
        }
    }

    RE::BSEventNotifyControl AtlasManager::ProcessEvent(const RE::MenuOpenCloseEvent*,
        RE::BSTEventSource<RE::MenuOpenCloseEvent>*)
    {
        return RE::BSEventNotifyControl::kContinue;
    }

    RE::BSEventNotifyControl AtlasManager::ProcessEvent(RE::InputEvent* const* a_event,
        RE::BSTEventSource<RE::InputEvent*>*)
    {
        if (!a_event) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const auto& cfg = Settings::GetSingleton();
        const auto toggleKey = cfg.toggleKey;

        for (auto* ev = *a_event; ev; ev = ev->next) {
            if (ev->eventType != RE::INPUT_EVENT_TYPE::kButton) {
                continue;
            }
            auto* btn = ev->AsButtonEvent();
            if (!btn || !btn->IsDown() || btn->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
                continue;
            }

            const auto scanCode = btn->GetIDCode();
            if (scanCode == toggleKey) {
                if (isOpen_) {
                    Close();
                } else if (!cfg.interceptVanillaMap || toggleKey != 50 /* M handled by MapMenu intercept */) {
                    if (auto* ui = RE::UI::GetSingleton(); ui && !ui->GameIsPaused() && !ui->IsMenuOpen(RE::Console::MENU_NAME)) {
                        Open();
                    }
                }
            } else if (isOpen_ && (scanCode == 1 /* Esc */ || scanCode == 15 /* Tab */)) {
                Close();
            }
        }

        return RE::BSEventNotifyControl::kContinue;
    }

    void AtlasManager::OnJsClose(const char*)
    {
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([]() { AtlasManager::GetSingleton().Close(); });
        }
    }

    void AtlasManager::OnJsFastTravel(const char* data)
    {
        if (!data) {
            return;
        }
        try {
            const auto j = nlohmann::json::parse(data);
            const auto formIdStr = j.value("formId", std::string{});
            const auto formId = static_cast<RE::FormID>(std::stoul(formIdStr, nullptr, 16));

            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([formId]() {
                    AtlasManager::GetSingleton().Close();
                    auto* marker = RE::TESForm::LookupByID<RE::TESObjectREFR>(formId);
                    if (!marker) {
                        logger::warn("FastTravel: marker 0x{:08X} not found.", formId);
                        return;
                    }
                    auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                    if (!vm) {
                        return;
                    }
                    auto args = RE::MakeFunctionArguments(std::move(marker));
                    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
                    vm->DispatchStaticCall("Game", "FastTravel", args, callback);
                });
            }
        } catch (const std::exception& e) {
            logger::error("OnJsFastTravel error: {}", e.what());
        }
    }

    void AtlasManager::OnJsToggleQuest(const char* data)
    {
        if (!data) {
            return;
        }
        try {
            const auto j = nlohmann::json::parse(data);
            const auto formIdStr = j.value("formId", std::string{});
            const bool active = j.value("active", true);
            const auto formId = static_cast<RE::FormID>(std::stoul(formIdStr, nullptr, 16));

            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([formId, active]() {
                    if (auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(formId)) {
                        if (active) {
                            quest->data.flags.set(RE::QuestFlag::kActive);
                        } else {
                            quest->data.flags.reset(RE::QuestFlag::kActive);
                        }
                    }
                });
            }
        } catch (const std::exception& e) {
            logger::error("OnJsToggleQuest error: {}", e.what());
        }
    }

    void AtlasManager::OnJsSavePins(const char* data)
    {
        if (!data) {
            return;
        }
        try {
            const auto j = nlohmann::json::parse(data);
            CustomPinStore::GetSingleton().SaveForCurrentCharacter(j);
        } catch (const std::exception& e) {
            logger::error("OnJsSavePins error: {}", e.what());
        }
    }

    void AtlasManager::OnJsSetCompass(const char* data)
    {
        if (!data) {
            return;
        }
        logger::info("Atlas compass waypoint set: {}", data);
    }

    void AtlasManager::OnJsClearCompass(const char*)
    {
        logger::info("Atlas compass waypoint cleared.");
    }
}
