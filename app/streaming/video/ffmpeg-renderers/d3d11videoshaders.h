#pragma once

#include <array>
#include <cstddef>

// Shared with the packaged-bytecode tests. The HLSL shaders receive one
// column-major constant buffer at b0, including the chroma sampling bounds.
namespace D3D11Video {
enum Shader { Yuv420, Ayuv, Y410, ShaderCount };
inline constexpr std::array<const char*, ShaderCount> shaderNames = {
    "d3d11_yuv420_pixel.fxc", "d3d11_ayuv_pixel.fxc", "d3d11_y410_pixel.fxc"
};
inline constexpr unsigned bufferSlot = 0;

struct alignas(16) Constants {
    float matrix[3][4];
    float offsets[3];
    float padding;
    float chromaOffset[2];
    float chromaTexMax[2];
};
static_assert(sizeof(Constants) == 80 && offsetof(Constants, offsets) == 48 &&
              offsetof(Constants, chromaOffset) == 64 && offsetof(Constants, chromaTexMax) == 72);

enum class ColorSpace { Bt601, Bt709, Bt2020, IdentityGbr };

inline Constants conversion(ColorSpace space, bool fullRange, bool tenBit, Shader shader)
{
    Constants c{};
    if (space == ColorSpace::IdentityGbr) {
        // Both packed shaders swizzle to Y,U,V first. For GBR that is G,B,R.
        c.matrix[0][2] = c.matrix[1][0] = c.matrix[2][1] = 1.0f;
        return c;
    }

    // P010 stores each 10-bit code in the high bits of an R16_UNORM sample.
    // Y410 instead exposes 10-bit UNORM channels directly.
    const float maxCode = tenBit ? 1023.0f : 255.0f;
    const float divisor = tenBit && shader == Yuv420 ? 65535.0f / 64.0f : maxCode;
    const float scale = tenBit ? 4.0f : 1.0f;
    const float y = divisor / (fullRange ? maxCode : 219.0f * scale);
    const float uv = divisor / (fullRange ? maxCode : 224.0f * scale);
    c.offsets[0] = fullRange ? 0.0f : 16.0f * scale / divisor;
    c.offsets[1] = c.offsets[2] = 128.0f * scale / divisor;

    const float kr = space == ColorSpace::Bt601 ? 0.299f : space == ColorSpace::Bt709 ? 0.2126f : 0.2627f;
    const float kb = space == ColorSpace::Bt601 ? 0.114f : space == ColorSpace::Bt709 ? 0.0722f : 0.0593f;
    const float kg = 1.0f - kr - kb;
    c.matrix[0][0] = c.matrix[1][0] = c.matrix[2][0] = y;
    c.matrix[0][2] = 2.0f * (1.0f - kr) * uv;
    c.matrix[2][1] = 2.0f * (1.0f - kb) * uv;
    c.matrix[1][1] = -kb / kg * c.matrix[2][1];
    c.matrix[1][2] = -kr / kg * c.matrix[0][2];
    return c;
}

inline void setChromaBounds(Constants& c, int width, int height, int textureWidth, int textureHeight,
                            float offsetX, float offsetY)
{
    c.chromaOffset[0] = offsetX / textureWidth;
    c.chromaOffset[1] = offsetY / textureHeight;
    c.chromaTexMax[0] = width == textureWidth ? 1.0f : float(width - 1) / textureWidth;
    c.chromaTexMax[1] = height == textureHeight ? 1.0f : float(height - 1) / textureHeight;
}
}
