#include "Logger.h"

namespace YanEngine {

namespace Logger {

	void Log(const std::string& message) {
		OutputDebugStringA(message.c_str());
	}

}

} // namespace YanEngine
