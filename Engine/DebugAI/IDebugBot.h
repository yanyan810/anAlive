#pragma once

#include "DebugTypes.h"

namespace yanEngine {

class IDebugBot {
public:
    virtual ~IDebugBot() = default;

    virtual bool ChooseAction(const DebugGameState& state, DebugAction& outAction) = 0;
    virtual const char* Name() const { return "IDebugBot"; }
};

} // namespace yanEngine
