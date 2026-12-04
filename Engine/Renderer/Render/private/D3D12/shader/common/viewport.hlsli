#ifndef VIEWPORT_HLSLI
#define VIEWPORT_HLSLI

#include "registers_graphics.hlsli"

float2 ViewportUV(float2 pixel)
{
    return (pixel - g_LayerViewport.xy) / g_LayerViewport.zw;
}

float2 ViewportToTexUV(float2 viewportUV, float2 texSize)
{
    return (g_LayerViewport.xy + viewportUV * g_LayerViewport.zw) / texSize;
}

float2 ClampToViewport(float2 uv, float2 texSize, float inset)
{
    const float2 lo = (g_LayerViewport.xy + inset) / texSize;
    const float2 hi = (g_LayerViewport.xy + g_LayerViewport.zw - inset) / texSize;

    return clamp(uv, lo, hi);
}

#endif
