#pragma once
#include "Sprite.h"
#include <vector>
#include <string_view>

// Retained glyph sprites: Reset -> DrawText (queue) -> Draw, once per frame.
// size is the horizontal advance in pixels; glyph height is size * 64 / 48.
class UIFont {
public:
    void Initialize(yanEngine::SpriteCommon* common, yanEngine::DirectXCommon* dx, size_t capacity = 160);
    void Reset() { used_ = 0; }
    void DrawText(const std::string_view& text, float x, float y, float size, const yanEngine::Vector4& color, float spacing=1.0f);
    void Draw(const yanEngine::Matrix4x4& view, const yanEngine::Matrix4x4& projection);
private:
    // Each visible character needs its own GPU buffers until the frame completes.
    std::vector<yanEngine::Sprite> glyphs_;
    size_t used_ = 0;
    yanEngine::Vector2 atlasSize_{};
};
