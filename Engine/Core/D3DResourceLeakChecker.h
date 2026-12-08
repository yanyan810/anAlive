#pragma once
#include "WinApp.h"
#include <dxgi1_3.h>

namespace YanEngine {

struct D3DResourceLeakChecker {
    ~D3DResourceLeakChecker();
};

} // namespace YanEngine
