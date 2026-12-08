#ifndef INPUTEVENTS_H
#define INPUTEVENTS_H

//from : https://github.com/TheCherno/Hazel/blob/master/Hazel/src/Hazel/Events/KeyEvent.h
// and https://github.com/TheCherno/Hazel/blob/master/Hazel/src/Hazel/Events/MouseEvent.h

#include <format>

#include "Api.h"
#include "Events/Event.h"

namespace Nova::Core::Events {

    //
	// Key Events
	//

	class NOVA_API KeyEvent : public Event {
	public:
		inline int GetKeyCode() const { return m_KeyCode; }

		EVENT_CLASS_CATEGORY(EventCategoryInput | EventCategoryKeyboard)
	protected:
		KeyEvent(int keycode) : m_KeyCode(keycode) {}

		int m_KeyCode;
	};

	class NOVA_API KeyPressedEvent : public KeyEvent {
	public:
		KeyPressedEvent(const int keycode, bool isRepeat = false) : KeyEvent(keycode), m_IsRepeat(isRepeat) {}

		inline bool IsRepeat() const { return m_IsRepeat; }

		std::string ToString() const override {
			return std::format("KeyPressedEvent: {} (repeat={})", m_KeyCode, m_IsRepeat);
		}

		EVENT_CLASS_TYPE(KeyPressed)
	private:
		bool m_IsRepeat;
	};

	class NOVA_API KeyReleasedEvent : public KeyEvent {
	public:
		KeyReleasedEvent(const int keycode) : KeyEvent(keycode) {}

		std::string ToString() const override {
			return std::format("KeyReleasedEvent: {}", m_KeyCode);
		}

		EVENT_CLASS_TYPE(KeyReleased)
	};

	class NOVA_API KeyTypedEvent : public KeyEvent {
	public:
		KeyTypedEvent(const int keycode) : KeyEvent(keycode) {}

		std::string ToString() const override {
			return std::format("KeyTypedEvent: {}", m_KeyCode);
		}

		EVENT_CLASS_TYPE(KeyTyped)
	};

	//
	// Mouse Events
	//

	class NOVA_API MouseMovedEvent : public Event {
	public:
		MouseMovedEvent(double x, double y) : m_MouseX(x), m_MouseY(y) {}

		inline double GetX() const { return m_MouseX; }
		inline double GetY() const { return m_MouseY; }

		std::string ToString() const override {
			return std::format("MouseMovedEvent: {}, {}", m_MouseX, m_MouseY);
		}

		EVENT_CLASS_TYPE(MouseMoved)
		EVENT_CLASS_CATEGORY(EventCategoryInput | EventCategoryMouse)
	private:
		double m_MouseX, m_MouseY;
	};

	class NOVA_API MouseScrolledEvent : public Event {
	public:
		MouseScrolledEvent(const double xOffset, const double yOffset) : m_XOffset(xOffset), m_YOffset(yOffset) {}

		inline double GetXOffset() const { return m_XOffset; }
		inline double GetYOffset() const { return m_YOffset; }

		std::string ToString() const override {
			return std::format("MouseScrolledEvent: {}, {}", m_XOffset, m_YOffset);
		}

		EVENT_CLASS_TYPE(MouseScrolled)
		EVENT_CLASS_CATEGORY(EventCategoryInput | EventCategoryMouse)
	private:
		double m_XOffset, m_YOffset;
	};

	class NOVA_API MouseButtonEvent : public Event {
	public:
		inline int GetMouseButton() const { return m_Button; }

		EVENT_CLASS_CATEGORY(EventCategoryInput | EventCategoryMouse | EventCategoryMouseButton)
	protected:
		MouseButtonEvent(int button) : m_Button(button) {}

		int m_Button;
	};

	class NOVA_API MouseButtonPressedEvent : public MouseButtonEvent
	{
	public:
		MouseButtonPressedEvent(int button) : MouseButtonEvent(button) {}

		std::string ToString() const override {
			return std::format("MouseButtonPressedEvent: {}", m_Button);
		}

		EVENT_CLASS_TYPE(MouseButtonPressed)
	};

	class NOVA_API MouseButtonReleasedEvent : public MouseButtonEvent {
	public:
		MouseButtonReleasedEvent(int button) : MouseButtonEvent(button) {}

		std::string ToString() const override {
			return std::format("MouseButtonReleasedEvent: {}", m_Button);
		}

		EVENT_CLASS_TYPE(MouseButtonReleased)
	};

} // namespace Nova::Core::Events

#endif // INPUTEVENTS_H