#pragma once
#include <stdexcept>
#include <string>
namespace A5Ext {
	class NotImplementedException : public std::logic_error {
	public:
		NotImplementedException() : std::logic_error("Function not yet implemented.") {}
		NotImplementedException(const std::string& message) : std::logic_error(message) {}
	};
}