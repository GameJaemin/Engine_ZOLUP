#ifndef SCREEN_HLSLI
#define SCREEN_HLSLI

cbuffer ScreenCB : OBJECT_CB(0)
{
    float4 obj_Rect;
    float4 obj_UVRect;
    float2 obj_Pivot;
    float  obj_Rotation;
    float  obj_Pad;
    float4 obj_BlendColor;
    float4 obj_ClipRect;
};

struct ScreenInstance
{
    float4 Rect;
    float4 UVRect;
    float4 BlendColor;
};

#endif
