#include "Logger.h"

namespace YanEngine {

namespace logger {

	void Log(const std::string& message) {
		OutputDebugStringA(message.c_str());
	}

}

} // namespace YanEngine
