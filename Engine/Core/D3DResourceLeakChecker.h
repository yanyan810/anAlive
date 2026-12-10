#pragma once
#include "WinApp.h"
#include <dxgi1_3.h>

namespace yanEngine {

struct D3DResourceLeakChecker {
    ~D3DResourceLeakChecker();
};

} // namespace yanEngine
