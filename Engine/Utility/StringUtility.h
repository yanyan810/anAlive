#pragma once

#include <string>
#include "WinApp.h"
#include <format>

namespace yanEngine {

namespace stringUtility {

	std::wstring ConvertString(const std::string& str);


	std::string ConvertString(const std::wstring& str);
	


}

} // namespace yanEngine
