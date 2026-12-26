#pragma once

#include "PrismaUI_API.h"

namespace Atlas
{
    class AtlasManager :
        public RE::BSTEventSink<RE::InputEvent*>,
        public RE::BSTEventSink<RE::MenuOpenCloseEvent>
    {
    public:
        static AtlasManager& GetSingleton();

        void Initialize();
        void Toggle();
        void Open();
        void Close();
        bool IsOpen() const { return isOpen_; }

        // Event sinks
        RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event,
            RE::BSTEventSource<RE::InputEvent*>* a_eventSource) override;
        RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
            RE::BSTEventSource<RE::MenuOpenCloseEvent>* a_eventSource) override;

    private:
        static void OnDomReady(PrismaView view);
        static void OnJsClose(const char* data);
        static void OnJsFastTravel(const char* data);
        static void OnJsToggleQuest(const char* data);
        static void OnJsSavePins(const char* data);
        static void OnJsSetCompass(const char* data);
        static void OnJsClearCompass(const char* data);

        void PushLiveSnapshot();

        PRISMA_UI_API::IVPrismaUI1* prisma_ = nullptr;
        PrismaView view_ = 0;
        bool domReady_ = false;
        bool isOpen_ = false;
    };
}
