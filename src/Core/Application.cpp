#include "Core/Application.h"
#include "Core/Log.h"
#include "Core/Profiler.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <ranges>

namespace Nova::Core {

    using namespace Events;

    Application* Application::s_Instance = nullptr;

    Application::Application(const Window::WindowDesc& windowDesc) : m_IsRunning(false) {
        if (s_Instance) {
            NOVA_LOG_WARN("Application instance already exists");
        }
        s_Instance = this;

        NOVA_PROFILE_SET_THREAD_NAME("Main");

        InitEngine(&windowDesc);
    }

    Application::~Application() {
        DestroyEngine();
    }

    void Application::InitEngine(const Window::WindowDesc* windowDesc) {
        Window::WindowDesc desc = windowDesc ? *windowDesc : Window::WindowDesc{};

        desc.m_EventCallback = [this](Nova::Core::Events::Event& e) {
            OnEvent(e);
        };

        InitWindow(desc);
        m_ImGuiLayer = &m_LayerStack.PushOverlay<ImGuiLayer>(*m_Window);
    }

    void Application::DestroyEngine() {
        // Tear down layers (Vulkan/ImGui backends, swapchain, …) while the
        // SDL window and surface are still alive. Destroying the window first
        // leaves dangling platform handles and segfaults on shutdown.
        m_LayerStack.Clear();
        m_ImGuiLayer = nullptr;
        DestroyWindow();
        SDL_Quit();
        s_Instance = nullptr;
    }

    void Application::Run() {
        m_IsRunning = true;

        uint64_t prev = SDL_GetPerformanceCounter();
        const double freq = (double)SDL_GetPerformanceFrequency();

        while(m_IsRunning) {
            NOVA_PROFILE_SCOPE_N("Frame");

            SDL_WindowID mainWindowID = SDL_GetWindowID(m_Window->GetSDLWindow());
            // Win32 (and similar) enter a modal loop while the user drags/resizes the
            // window; the main loop stalls and wall-clock time piles up. Drop that gap
            // by resetting the frame clock instead of clamping dt.
            bool discardPendingDelta = false;

            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (m_ImGuiLayer)
                    m_ImGuiLayer->ProcessSDLEvent(event);

                switch (event.type) {
                    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: {
                        if (event.window.windowID == mainWindowID) {
                            WindowClosedEvent e;
                            m_Window->RaiseEvent(e);
                        }
                        break;
                    }
                    case SDL_EVENT_WINDOW_RESIZED:
                    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
                        if (event.window.windowID == mainWindowID) {
                            discardPendingDelta = true;
                            int w = event.window.data1;
                            int h = event.window.data2;
                            WindowResizeEvent e((uint32_t)w, (uint32_t)h);
                            m_Window->RaiseEvent(e);
                        }
                        break;
                    }
                    case SDL_EVENT_WINDOW_MOVED: {
                        if (event.window.windowID == mainWindowID)
                            discardPendingDelta = true;
                        break;
                    }
                    case SDL_EVENT_QUIT: {
                        // Quit has no window payload (Ctrl+C / SIGTERM / last window).
                        WindowClosedEvent e;
                        m_Window->RaiseEvent(e);
                        break;
                    }
                    case SDL_EVENT_MOUSE_MOTION: {
                        if (event.window.windowID == mainWindowID) {
                            MouseMovedEvent e((double)event.motion.x, (double)event.motion.y);
                            m_Window->RaiseEvent(e);
                        }
                        break;
                    }
                    case SDL_EVENT_MOUSE_WHEEL: {
                        if(event.window.windowID == mainWindowID) {
                            MouseScrolledEvent e((double)event.wheel.x, (double)event.wheel.y);
                            m_Window->RaiseEvent(e);
                        }
                        break;
                    }
                    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                        if(event.window.windowID == mainWindowID) {
                            MouseButtonPressedEvent e((int)event.button.button);
                            m_Window->RaiseEvent(e);
                        }
                        break;
                    }
                    case SDL_EVENT_MOUSE_BUTTON_UP: {
                        if(event.window.windowID == mainWindowID) {
                            MouseButtonReleasedEvent e((int)event.button.button);
                            m_Window->RaiseEvent(e);
                        }
                        break;
                    }
                    case SDL_EVENT_KEY_DOWN: {
                        if(event.window.windowID == mainWindowID) {
                            bool repeat = event.key.repeat != 0;
                            KeyPressedEvent e((int)event.key.key, repeat);
                            m_Window->RaiseEvent(e);
                        }
                        break;
                    }
                    case SDL_EVENT_KEY_UP: {
                        if(event.window.windowID == mainWindowID) {
                            KeyReleasedEvent e((int)event.key.key);
                            m_Window->RaiseEvent(e);
                        }
                        break;
                    }
                    default:
                        break;
                }
            }

            if (SDL_GetWindowFlags(m_Window->GetSDLWindow()) & SDL_WINDOW_MINIMIZED) {
                // Keep the clock current so the first dt after restore is not a spike.
                prev = SDL_GetPerformanceCounter();
                SDL_Delay(10);
                NOVA_PROFILE_FRAME_MARK;
                continue;
            }

            uint64_t now = SDL_GetPerformanceCounter();
            if (discardPendingDelta)
                prev = now;
            float dt = (float)((now - prev) / freq);
            prev = now;

            if (m_Window->GetSDLRenderer()) {
                SDL_Renderer* r = m_Window->GetSDLRenderer();
                SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
                SDL_RenderClear(r);
            }

            //TODO only update layers when the window is not minimized

            {
                NOVA_PROFILE_SCOPE_N("OnUpdate");
                for (Layer* layer : m_LayerStack)
                    layer->OnUpdate(dt);
            }

            {
                NOVA_PROFILE_SCOPE_N("OnBegin");
                for (Layer* layer : m_LayerStack)
                    layer->OnBegin();
            }

            {
                NOVA_PROFILE_SCOPE_N("OnRender");
                for (Layer* layer : m_LayerStack)
                    layer->OnRender();
            }

            if (m_ImGuiLayer) {
                NOVA_PROFILE_SCOPE_N("OnImGuiRender");
                m_ImGuiLayer->Begin();

                for (Layer* layer : m_LayerStack)
                    layer->OnImGuiRender();

                m_ImGuiLayer->End();
            }

            {
                NOVA_PROFILE_SCOPE_N("OnEnd");
                for (Layer* layer : m_LayerStack)
                    layer->OnEnd();
            }

            m_LayerStack.ProcessPendingTransitions();

            if (m_Window->GetSDLRenderer()) {
                m_Window->PresentRenderer();
            }

            NOVA_PROFILE_FRAME_MARK;
        }
    }

    void Application::InitWindow(const Window::WindowDesc& windowDesc) {
        m_Window = new Window;
        if (!m_Window->Create(windowDesc)) {
            NOVA_LOG_FATAL("Failed to create window");
            exit(EXIT_FAILURE);
        }
    }

    void Application::DestroyWindow() {
        // Window::~Window calls Destroy(); do not call it explicitly here.
        delete m_Window;
        m_Window = nullptr;
    }

    void Application::OnEvent(Event& e) {
        EventDispatcher dispatcher(e);
        dispatcher.Dispatch<WindowClosedEvent>(
            [this](WindowClosedEvent& ev) { return OnWindowClose(ev); });
        dispatcher.Dispatch<WindowResizeEvent>(
            [this](WindowResizeEvent& ev) { return OnWindowResize(ev); });

        // From top to bottom
        for (auto it = m_LayerStack.rbegin(); it != m_LayerStack.rend(); ++it) {
            if (e.m_Handle)
                break;
            (*it)->OnEvent(e);
        }
    }

    bool Application::OnWindowClose(WindowClosedEvent&) {
        m_IsRunning = false;
        return true;
    }

    bool Application::OnWindowResize(WindowResizeEvent& e) {
        //TODO do something
        (void)e;
        return false;
    }

} // namespace Nova::Core