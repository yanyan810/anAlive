#pragma once
#include "DirectXCommon.h"

namespace YanEngine {

class ModelCommon
{
public:
	
	void Initialize(DirectXCommon* dxCommon);

	DirectXCommon* GetDxCommon() const { return dxCommon_;}

private:

	DirectXCommon* dxCommon_;

};

} // namespace YanEngine
