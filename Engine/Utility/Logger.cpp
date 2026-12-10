#include "Logger.h"

namespace yanEngine {

namespace logger {

	void Log(const std::string& message) {
		OutputDebugStringA(message.c_str());
	}

}

} // namespace yanEngine
