#include "common/registers_compute.hlsli"
#include "common/volumefog.hlsli"

Texture3D<float4> g_InScatter : CS_READ_TEX(0);
RWTexture3D<float4> g_OutVolume : CS_WRITE_TEX(0);


[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    uint3 gridSize;
    g_OutVolume.GetDimensions(gridSize.x, gridSize.y, gridSize.z);

    if (any(id.xy >= gridSize.xy))
        return;

    const float2 uv = ((float2)id.xy + 0.5f) / (float2)gridSize.xy;
    const float rayPerZ = length(VolumeViewPosition(uv, 1.0f));

    float3 accum = 0.0f.xxx;
    float transmittance = 1.0f;
    float prevZ = VolumeSliceToViewZ(0.0f);

    for (uint z = 0; z < gridSize.z; z++)
    {
        const float4 cell = g_InScatter[uint3(id.xy, z)];

        const float nextZ = VolumeSliceToViewZ((float)(z + 1) / (float)gridSize.z);
        const float stepLen = (nextZ - prevZ) * rayPerZ;
        prevZ = nextZ;

        const float cellTrans = exp(-cell.a * stepLen);
        const float3 cellLight = cell.a > 1e-6f ? cell.rgb * ((1.0f - cellTrans) / cell.a) : cell.rgb * stepLen;

        accum += cellLight * transmittance;
        transmittance *= cellTrans;

        g_OutVolume[uint3(id.xy, z)] = float4(accum, transmittance);
    }
}
