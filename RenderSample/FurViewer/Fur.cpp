#include "Fur.h"

#include "DataHub_DataBoxCustomizer.h"

#include <cstring>


namespace Hakko
{

using namespace DataHub;


static ShaderID furSimCSId = 0;


DtB_Fur MakeDefaultFur()
{
    DtB_Fur fur = DtB_Fur();

    fur.length = 0.14f;
    fur.shellCount = 27;
    fur.densityU = 82.0f;
    fur.densityV = 38.0f;

    fur.thickness = 1.562f;
    fur.minLength = 0.7f;
    fur.rootDarkness = 0.45f;
    fur.bendCurve = 2.0f;

    fur.rootColor = DirectX::XMFLOAT3{0.525f, 0.306f, 0.18f};
    fur.body = 6.265f;

    fur.tipColor = DirectX::XMFLOAT3{0.949f, 0.78f, 0.549f};
    fur.tipSharp = 4.324f;

    fur.scatter = 1.0f;
    fur.colorJitter = 0.4f;
    fur.fineDensity = 5.0f;
    fur.fineVariation = 0.245f;

    fur.flags = FurFlag_TexBlend;
    fur.wrap = 0.5f;
    fur.pad0 = 0.0f;
    fur.pad1 = 0.0f;

    fur.shadeColor = DirectX::XMFLOAT3{0.42f, 0.3f, 0.36f};
    fur.shadeStrength = 0.85f;

    fur.shadeThreshold = 0.0f;
    fur.shadeSoftness = 0.12f;
    fur.shadeJitter = 0.3f;
    fur.envAmount = 0.5f;

    fur.rimStrength = 0.35f;
    fur.rimPower = 3.0f;
    fur.backStrength = 0.6f;
    fur.backPower = 4.0f;

    fur.specStrength = 0.5f;
    fur.pad2 = 0.0f;
    fur.pad3 = 0.0f;
    fur.pad4 = 0.0f;

    return fur;
}

DtB_FurSim MakeDefaultFurSim()
{
    DtB_FurSim sim = DtB_FurSim();

    sim.length = 0.14f;
    sim.stiffness = 60.0f;
    sim.damping = 5.0f;
    sim.dt = 0.0f;

    sim.gravity = DirectX::XMFLOAT3{0.0f, -3.0f, 0.0f};
    sim.vertexCount = 0;

    sim.comb = DirectX::XMFLOAT3{0.0f, -0.8f, 0.0f};
    sim.reset = 1;

    return sim;
}


bool InitFur(uint8_t layer)
{
    if (layer >= LayerList.size())
        return false;

    DataBoxCustomizer::RegisterCustomDataBox<DtB_Fur>();
    DataBoxCustomizer::RegisterCustomDataBox<DtB_FurSim>();

    furSimCSId = RegisterShader(FUR_SHADER_DIR L"furSim_CS.hlsl", ShaderType_CS);
    const ShaderID shellVSId = RegisterShader(FUR_SHADER_DIR L"furShell_VS.hlsl", ShaderType_VS);
    const ShaderID shadowVSId = RegisterShader(FUR_SHADER_DIR L"furShellShadow_VS.hlsl", ShaderType_VS);
    const ShaderID shellPSId = RegisterShader(FUR_SHADER_DIR L"furShell_PS.hlsl", ShaderType_PS);
    const ShaderID toonPSId = RegisterShader(FUR_SHADER_DIR L"furShellToon_PS.hlsl", ShaderType_PS);

    const ShaderID plainToonPSId = RegisterShader(FUR_SHADER_DIR L"plainToon_PS.hlsl", ShaderType_PS);

    if (furSimCSId == 0 || shellVSId == 0 || shadowVSId == 0 || shellPSId == 0 || toonPSId == 0 || plainToonPSId == 0)
        return false;

    DrawProp shell = {};
    shell.depthUsage = DrawProp_DepthUsage_Opaque;
    shell.cullType = DrawProp_CullType_Back;
    shell.blendType = DrawProp_BlendType_AlphaClip;
    shell.vertexType = VertexType_Static;
    shell.VSId = shellVSId;
    shell.PSId = shellPSId;

    DrawProp toon = shell;
    toon.PSId = toonPSId;

    DrawProp shadow = shell;
    shadow.VSId = shadowVSId;
    shadow.depthBias = DrawProp_DepthBias_ShadowCaster;

    if (CreateDrawProp(FUR_DRAWPROP_SHELL, shell) == 0)
        return false;
    if (CreateDrawProp(FUR_DRAWPROP_SHELL_TOON, toon) == 0)
        return false;
    if (CreateDrawProp(FUR_DRAWPROP_SHELL_SHADOW, shadow) == 0)
        return false;

    DrawProp plainToon = {};
    plainToon.depthUsage = DrawProp_DepthUsage_Opaque;
    plainToon.cullType = DrawProp_CullType_Back;
    plainToon.blendType = DrawProp_BlendType_None;
    plainToon.vertexType = VertexType_Static;
    plainToon.VSId = RESERVED_SHADER_WORLD_VS_ID;
    plainToon.PSId = plainToonPSId;

    if (CreateDrawProp(FUR_DRAWPROP_PLAIN_TOON, plainToon) == 0)
        return false;

    const DataBoxTID furTid = DataBoxCustomizer::GetTypeId<DtB_Fur>();
    RTB_Layer& target = LayerList[layer];

    SetActionDataType(target.actionOPQ, FUR_PARAMS_SLOT, furTid);
    SetActionDataType(target.actionEarlyZ, FUR_PARAMS_SLOT, furTid);
    SetActionDataType(target.actionGBuffer, FUR_PARAMS_SLOT, furTid);

    for (size_t i = 0; i < target.actionGlobalSDWs.size(); i++)
        SetActionDataType(target.actionGlobalSDWs[i], FUR_PARAMS_SLOT, furTid);

    for (size_t i = 0; i < target.actionLocalSDWs.size(); i++)
        SetActionDataType(target.actionLocalSDWs[i], FUR_PARAMS_SLOT, furTid);

    return true;
}


bool CreateFurMesh(FurMesh& out, const wchar_t* name, Mesh&& mesh)
{
    if (name == nullptr || mesh.indices.empty())
        return false;

    std::vector<VertexSkinned> vertices;

    if (mesh.vertexType == VertexType_Skinned)
    {
        vertices = std::move(mesh.verticesSkinned);
    }
    else if (mesh.vertexType == VertexType_Static)
    {
        vertices.resize(mesh.verticesStatic.size());

        for (size_t i = 0; i < vertices.size(); i++)
        {
            VertexSkinned v = {};
            (VertexStatic&)v = mesh.verticesStatic[i];

            vertices[i] = v;
        }
    }

    if (vertices.empty())
        return false;

    const uint32_t vertexCount = (uint32_t)vertices.size();
    const uint32_t count = (vertexCount + FUR_GROUP - 1) / FUR_GROUP * FUR_GROUP;

    ComputeBuffer source;
    source.stride = sizeof(VertexSkinned);
    source.count = count;
    source.data.resize((size_t)source.stride * count);

    ComputeBuffer result;
    result.stride = sizeof(VertexStatic);
    result.count = count;

    memcpy(source.data.data(), vertices.data(), sizeof(VertexSkinned) * vertexCount);

    const std::wstring baseName = name;
    const std::wstring sourceName = baseName + FUR_SOURCE_SUFFIX;
    const std::wstring shellName = baseName + FUR_SHELL_SUFFIX;

    std::vector<VIndex> plainIndices = mesh.indices;
    std::vector<SubMesh> plainSubMeshes = mesh.subMeshes;

    if (CreateComputeBuffer(sourceName.c_str(), source) == 0)
        return false;
    if (CreateComputeBuffer(name, result) == 0)
        return false;
    if (CreateComputeBuffer(shellName.c_str(), result) == 0)
        return false;
    if (LinkComputeBufferAsMesh(name, name, std::move(plainIndices), std::move(plainSubMeshes)) == 0)
        return false;
    if (LinkComputeBufferAsMesh(shellName.c_str(), shellName.c_str(), std::move(mesh.indices), std::move(mesh.subMeshes)) == 0)
        return false;

    out.name = baseName;
    out.vertexCount = vertexCount;
    out.count = count;

    return true;
}


void SetFurCompute(const FurMesh& fur, uint8_t computeSlot, DataBoxID generalId, DataBoxID simId, DataBoxID boneId, uint8_t layer)
{
    if (layer >= LayerList.size() || computeSlot >= RENDER_BUILTIN_PRECOMPUTE_MAX)
        return;

    RTB_ActionCompute& action = LayerList[layer].actionPreComputes[computeSlot];

    const CSBufferID sourceId = GetComputeBufferId(fur.name + FUR_SOURCE_SUFFIX);
    const CSBufferID shellId = GetComputeBufferId(fur.name + FUR_SHELL_SUFFIX);
    const CSBufferID plainId = GetComputeBufferId(fur.name);

    if (sourceId == 0 || shellId == 0 || plainId == 0 || fur.count == 0)
    {
        action.csId = 0;
        return;
    }

    action.csId = furSimCSId;
    action.dispatchX = fur.count / FUR_GROUP;
    action.dispatchY = 1;
    action.dispatchZ = 1;

    action.writes.fill({});
    action.reads.fill({});
    action.reads[0] = ActionCompute_Binding{ActionCompute_Binding_Type_Buffer, sourceId};
    action.writes[0] = ActionCompute_Binding{ActionCompute_Binding_Type_Buffer, shellId};
    action.writes[1] = ActionCompute_Binding{ActionCompute_Binding_Type_Buffer, plainId};

    SetActionDataType(action, FUR_COMPUTE_GENERAL_SLOT, DataBoxType_DataBox_Render3DGeneral);
    SetActionDataType(action, FUR_COMPUTE_SIM_SLOT, DataBoxCustomizer::GetTypeId<DtB_FurSim>());
    SetActionDataType(action, FUR_COMPUTE_BONE_SLOT, DataBoxType_DataBox_Render3DOptional);
    action.extDataBoxIds[FUR_COMPUTE_GENERAL_SLOT] = generalId;
    action.extDataBoxIds[FUR_COMPUTE_SIM_SLOT] = simId;
    action.extDataBoxIds[FUR_COMPUTE_BONE_SLOT] = boneId;
}


static RTB_DrawOPQ MakeFurOpaque(const FurMesh& fur, const FurDraw& draw)
{
    RTB_DrawOPQ opq = {};
    opq.alphaClip = true;
    opq.drawProp = GetDrawPropId(draw.style == FurStyleType_Toon ? FUR_DRAWPROP_SHELL_TOON : FUR_DRAWPROP_SHELL);
    opq.texProp = draw.texProp;
    opq.meshId = GetMeshId(fur.name + FUR_SHELL_SUFFIX);
    opq.subMeshId = draw.subMeshId;
    opq.generalId = draw.generalId;
    opq.instanceCount = draw.shellCount + 1;

    return opq;
}

static void SendOpaqueRequest(RTB_DrawRequest& req, uint8_t layer)
{
    RTB_Layer& target = LayerList[layer];

    if (target.pipelineType == Layer_PipelineType_Deferred)
    {
        SendRTB(req, target.actionGBuffer);
        return;
    }

    if (target.actionEarlyZ.output.useDS)
        SendRTB(req, target.actionEarlyZ);

    SendRTB(req, target.actionOPQ);
}

void SendFurDraw(const FurMesh& fur, const FurDraw& draw, uint8_t layer)
{
    if (layer >= LayerList.size())
        return;

    RTB_DrawRequest req = MakeDrawRequest(MakeFurOpaque(fur, draw));
    req.dataBoxIds[FUR_PARAMS_SLOT] = draw.furId;

    SendOpaqueRequest(req, layer);
}

void SendFurShadow(const FurMesh& fur, const FurDraw& draw, RTB_ActionDraw& shadowAction)
{
    RTB_DrawSDW sdw = MakeShadowRequest(MakeFurOpaque(fur, draw), GetDrawPropId(FUR_DRAWPROP_SHELL_SHADOW));

    RTB_DrawRequest req = MakeDrawRequest(sdw);
    req.dataBoxIds[FUR_PARAMS_SLOT] = draw.furId;

    SendRTB(req, shadowAction);
}

void SendPlainToonDraw(RTB_DrawOPQ opq, DataBoxID furId, uint8_t layer)
{
    if (layer >= LayerList.size())
        return;

    opq.drawProp = GetDrawPropId(FUR_DRAWPROP_PLAIN_TOON);

    RTB_DrawRequest req = MakeDrawRequest(opq);
    req.dataBoxIds[FUR_PARAMS_SLOT] = furId;

    SendOpaqueRequest(req, layer);
}

}
