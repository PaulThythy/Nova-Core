#ifndef APPLICATIONEVENTS_H
#define APPLICATIONEVENTS_H
//from : https://github.com/TheCherno/Hazel/blob/master/Hazel/src/Hazel/Events/ApplicationEvent.h

#include <cstdint>
#include <format>

#include "Api.h"
#include "Events/Event.h"

namespace Nova::Core::Events {

    class NOVA_API WindowClosedEvent : public Event
    {
    public:
        WindowClosedEvent() = default;

        EVENT_CLASS_TYPE(WindowClose)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)
    };

    class NOVA_API WindowResizeEvent : public Event {
    public:
        WindowResizeEvent(uint32_t width, uint32_t height) : m_Width(width), m_Height(height) {}

        inline uint32_t GetWidth() const { return m_Width; }
        inline uint32_t GetHeight() const { return m_Height; }

        std::string ToString() const override {
            return std::format("WindowResizeEvent: {}, {}", m_Width, m_Height);
        }

        EVENT_CLASS_TYPE(WindowResize)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)
    private:
        uint32_t m_Width, m_Height;
    };

    class NOVA_API AppTickEvent : public Event {
    public:
        AppTickEvent() = default;

        EVENT_CLASS_TYPE(AppTick)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)
    };

    class NOVA_API AppUpdateEvent : public Event {
    public:
        AppUpdateEvent() = default;

        EVENT_CLASS_TYPE(AppUpdate)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)
    };

    class NOVA_API AppRenderEvent : public Event {
    public:
        AppRenderEvent() = default;

        EVENT_CLASS_TYPE(AppRender)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)
    };

    class NOVA_API ImGuiPanelResizeEvent : public Event {
    public:
        ImGuiPanelResizeEvent(const std::string& panelName, float width, float height): m_PanelName(panelName), m_Width(width), m_Height(height) {}

        const std::string& GetPanelName() const { return m_PanelName; }
        float GetWidth()  const { return m_Width; }
        float GetHeight() const { return m_Height; }

        std::string ToString() const override {
            return std::format("ImGuiPanelResizeEvent: panel name : {}, panel WidthxHeight {}x{}", m_PanelName, m_Width, m_Height);
        }

        EVENT_CLASS_TYPE(ImGuiPanelResize)
        EVENT_CLASS_CATEGORY(EventCategoryApplication)

    private:
        std::string m_PanelName;
        float m_Width;
        float m_Height;
    };

} // namespace Nova::Core::Events

#endif // APPLICATIONEVENTS_H