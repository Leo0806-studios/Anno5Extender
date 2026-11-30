#pragma once
#include <string>
#include <Log.h>
namespace Anno5ImGuiInterface
{
	class ImGuiInterface {
		std::string name;
	public:
		ImGuiInterface(const std::string& name) : name(name) {}
		ImGuiInterface(const ImGuiInterface&) = delete;
		ImGuiInterface(ImGuiInterface&&) noexcept = default;
		ImGuiInterface& operator=(const ImGuiInterface&) = delete;
		ImGuiInterface& operator=(ImGuiInterface&&) noexcept = default;
		virtual ~ImGuiInterface() = default;



		virtual void Draw() = 0;

	};
}