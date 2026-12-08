#pragma once
#include "Matrix4x4.h"

namespace YanEngine {

struct AABB {
	Vector3 min; // 最小座標
	Vector3 max; // 最大座標
};

} // namespace YanEngine
