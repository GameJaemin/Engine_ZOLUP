#include "GameService.h"

#include "DataHub_Interface.h"
#include "DataHub_FileLoader.h"

#include "Fur.h"

#include <commdlg.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#if RENDER_IMGUI_MODE == RENDER_IMGUI_ENABLE
#include "imgui.h"
#endif


namespace Hakko
{

using namespace DataHub;


const uint8_t PP_SLOT_TONEMAP = 6;
const uint8_t PP_SLOT_FXAA = 7;

// 처음 뜰 때 읽는 것. 텍스처 둘은 있으면 읽음 (없으면 흰 베이스 / 털 맵 끔): 베이스 컬러 = sRGB, 털 맵 = 리니어 (R / G / B = 영역 1 / 2 / 3)
const wchar_t FUR_MODEL_FILE[] = L"res/Sphere.obj";
const wchar_t FUR_BASE_FILE[] = L"res/FurBase.dds";
const wchar_t FUR_MAP_FILE[] = L"res/FurMap.dds";

const char MATERIAL_TEXPROP[] = "ViewerMat_";
const wchar_t FUR_MODEL_NAME[] = L"FurModel_";

const wchar_t MODEL_FILTER[] = L"Model (fbx, obj, gltf, glb, dae)\0*.fbx;*.obj;*.gltf;*.glb;*.dae\0All files\0*.*\0";
const wchar_t TEXTURE_FILTER[] = L"Texture (png, tga, jpg, bmp, dds)\0*.png;*.tga;*.jpg;*.jpeg;*.bmp;*.dds\0All files\0*.*\0";
const wchar_t SETTINGS_FILTER[] = L"Fur settings (txt)\0*.txt\0All files\0*.*\0";
const wchar_t ENV_FILTER[] = L"Environment (hdr panorama, dds cube)\0*.hdr;*.dds\0All files\0*.*\0";

const wchar_t ENV_BAKE_EXE[] = L"HakkoIBLBake.exe";
const wchar_t ENV_OUT_DIR[] = L"env";
const wchar_t ENV_SPECULAR_SIZE[] = L"512";
const wchar_t ENV_DIFFUSE_SIZE[] = L"32";

// 모델은 제일 긴 변이 이 길이가 되게 맞추고 (x 스케일 슬라이더), 바닥에서 이만큼 띄워 세움
const float MODEL_FIT_SIZE = 1.0f;
const float MODEL_FLOOR_GAP = 0.02f;
const float CAM_FOV = DirectX::XMConvertToRadians(50.0f);
const float CAM_YAW_DEFAULT = 0.6f;
const float CAM_PITCH_DEFAULT = 0.3f;
const float CAM_DISTANCE_DEFAULT = 2.0f;

enum ViewerMaterialType
{
    ViewerMaterialType_Fur = 0,
    ViewerMaterialType_Plain,
    ViewerMaterialType_Hidden,
};

enum ViewerTexSlot
{
    ViewerTexSlot_Base = 0,
    ViewerTexSlot_Normal,
    ViewerTexSlot_ORM,
    ViewerTexSlot_Emission,
    ViewerTexSlot_FurMap,
    ViewerTexSlot_Count,
};

const char* const TEX_SLOT_LABELS[ViewerTexSlot_Count] = {"base color...", "normal...", "ORM...", "emission...", "fur mask..."};

const char* const MATERIAL_TYPE_NAMES[] = {"fur", "plain", "hidden"};
const char* const TEX_SLOT_NAMES[ViewerTexSlot_Count] = {"base", "normal", "orm", "emission", "furMask"};

struct ViewerMaterial
{
    std::string label;
    int type = ViewerMaterialType_Fur;
    uint16_t subMeshCount = 0;
    std::wstring texPath[ViewerTexSlot_Count];
};

enum FurMotionType
{
    FurMotionType_None = 0,
    FurMotionType_Orbit,
    FurMotionType_Bob,
    FurMotionType_Spin,
    FurMotionType_Shake,
};


DirectX::XMMATRIX projM = DirectX::XMMatrixIdentity();

float camYaw = CAM_YAW_DEFAULT;
float camPitch = CAM_PITCH_DEFAULT;
float camDistance = CAM_DISTANCE_DEFAULT;
DirectX::XMFLOAT3 camPan = {0.0f, 0.0f, 0.0f};
float camViewHeight = 720.0f;
bool camDrag = false;
bool camPanDrag = false;
bool mouseValid = false;
int mouseX = 0;
int mouseY = 0;

RTB_SetGlobalLight globalLight;
float sunYaw = -0.8f;
float sunPitch = 0.9f;
float sunIntensity = 1.0f;
float envIntensity = 1.0f;
bool darkBackground = false;

const int POINT_LIGHT_COUNT = 2;
const uint16_t POINT_LIGHT_SLOT_FIRST = 1;
const float POINT_LIGHT_MARKER_SIZE = 0.06f;
const char* const POINT_LIGHT_LABELS[POINT_LIGHT_COUNT] = {"light 1", "light 2"};

struct ViewerPointLight
{
    bool enable;
    float yaw;
    float pitch;
    float distance;
    DirectX::XMFLOAT3 color;
    float intensity;
    float radius;
};

ViewerPointLight pointLights[POINT_LIGHT_COUNT] =
{
    {false, 0.8f, 0.5f, 1.5f, {1.0f, 0.85f, 0.7f}, 1.5f, 4.0f},
    {false, -2.4f, 0.3f, 1.5f, {0.6f, 0.75f, 1.0f}, 1.5f, 4.0f},
};
DataBoxID pointLightIds[POINT_LIGHT_COUNT];
DataBoxID pointLightMarkerIds[POINT_LIGHT_COUNT];
DataBoxID pointLightColorIds[POINT_LIGHT_COUNT];
bool showLightMarkers = true;

std::wstring skyName = L"res/skybox.dds";
std::wstring envSpecularName = L"res/skybox_specular.dds";
std::wstring envDiffuseName = L"res/skybox_diffuse.dds";
std::string envLabel = "skybox.dds";

uint32_t envSerial = 0;
HANDLE envBakeProcess = nullptr;
std::wstring envBakeSpecular;
std::wstring envBakeDiffuse;
std::string envBakeLabel;

ShadowAtlas sunAtlas;
RTB_SetShadowCascade sunShadow;

enum FurCastType
{
    FurCastType_Full = 0,
    FurCastType_Body,
    FurCastType_None,
};

enum SelfShadowType
{
    SelfShadowType_Body = 0,
    SelfShadowType_Full,
};

const uint16_t BODY_SHADOW_TILE = 0;
const uint16_t BODY_SHADOW_PRESET_SLOT = 1;

ShadowAtlas bodyAtlas;
DataBoxID bodyShadowPresetId = 0;
int furCast = FurCastType_Full;
int selfShadow = SelfShadowType_Body;

RTB_SetSSAO ssaoSet;
RTB_SetAOBlur aoBlurSet;
RTB_SetTonemap tonemapSet;
RTB_SetFXAA fxaaSet;

RTB_DrawOPQ floorDrawReq;
DataBoxID floorDataId;

FurMesh furMesh;
DataBoxID furDataId;
DataBoxID furBoneId;
DtB_3DGeneral furData;
DataBoxID furParamsId;
DataBoxID furParamsNoMapId;
DtB_Fur furParams;
DataBoxID furSimId;
DtB_FurSim furSim;
bool furMapLoaded = false;

// 모델 자리: 읽은 메쉬의 바운딩 박스 (중심 / 크기), 슬라이더 값 (배율 / 옮김)
uint32_t modelSerial = 0;
uint16_t modelSubMeshCount = 1;
std::vector<ViewerMaterial> materialList;
std::vector<uint16_t> subMeshMaterialList;
size_t materialPropCount = 0;
bool materialDirty = false;
DirectX::XMFLOAT3 modelCenter = {0.0f, 0.0f, 0.0f};
DirectX::XMFLOAT3 modelExtent = {1.0f, 1.0f, 1.0f};
float modelScale = 1.0f;
DirectX::XMFLOAT3 modelOffset = {0.0f, 0.0f, 0.0f};
bool showFloor = true;

std::string modelLabel = "-";
std::string statusText;

// 이번 프레임에 보낼 리소스 명령 (RTBCMD_UpdateResource 비트)
uint32_t resourceCommand = 0;

int furMotion = FurMotionType_None;
int furStyle = FurStyleType_Toon;
float motionSpeed = 1.0f;
float motionTime = 0.0f;


static float FrameSeconds()
{
    static std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now();

    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    float seconds = std::chrono::duration<float>(now - last).count();
    last = now;

    if (seconds > 0.1f)
        seconds = 0.1f;

    return seconds;
}

static void ApplyBackground()
{
    SetLayerBackground(darkBackground ? 0 : GetTexId(skyName));

    const float tint = darkBackground ? 0.0f : 1.0f;

    SetLayerBackgroundColor(tint, tint, tint, 1.0f);
}

static bool UseBodyShadow()
{
    return sunShadow.enable && selfShadow == SelfShadowType_Body;
}

static void ApplyBodyShadow()
{
    RTB_ActionDraw& action = LayerList[0].actionLocalSDWs[BODY_SHADOW_TILE];

    if (!UseBodyShadow())
    {
        action.output.useDS = false;
        return;
    }

    const TexID texId = GetTexId(bodyAtlas.name);

    action.output.useDS = true;
    action.output.DSTex = texId;
    action.output.dsLoadOpt = Action_Output_LoadOption_Clear;
    action.viewport = Action_Viewport{0.0f, 0.0f, (float)bodyAtlas.size, (float)bodyAtlas.size};

    DtB_ShadowView view = DtB_ShadowView();
    view.viewProj = sunShadow.lightViewProj;

    if (action.actionDataBoxId == 0)
        action.actionDataBoxId = AddDataBox(view);
    else
        UpdateDataBox(action.actionDataBoxId, view);

    DtB_ShadowPreset preset = DtB_ShadowPreset();
    preset.global.lightViewProj = sunShadow.lightViewProj;
    preset.global.shadowTile = DirectX::XMFLOAT4{1.0f, 1.0f, 0.0f, 0.0f};
    preset.global.lightSlot = 1;

    UpdateDataBox(bodyShadowPresetId, preset);

    LayerList[0].localShadowTexId = texId;
}

static void ApplySun()
{
    const float cp = cosf(sunPitch);
    auto toSun = DirectX::XMVectorSet(cp * sinf(sunYaw), sinf(sunPitch), cp * cosf(sunYaw), 0.0f);
    auto sunDir = DirectX::XMVectorNegate(toSun);

    globalLight.color = DirectX::XMFLOAT4(sunIntensity, sunIntensity, sunIntensity, 1.0f);
    DirectX::XMStoreFloat3(&globalLight.direction, sunDir);

    SendRTB(globalLight);


    auto sunTarget = DirectX::XMVectorSet(0.0f, 0.5f, 0.0f, 1.0f);
    auto sunEye = DirectX::XMVectorAdd(sunTarget, DirectX::XMVectorScale(toSun, 20.0f));
    auto upVec = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

    auto sunViewM = DirectX::XMMatrixLookAtLH(sunEye, sunTarget, upVec);
    auto sunProjM = DirectX::XMMatrixOrthographicLH(10.0f, 10.0f, 0.1f, 40.0f);

    sunShadow.lightViewProj = DirectX::XMMatrixMultiplyTranspose(sunViewM, sunProjM);

    SendRTB(sunShadow);

    ApplyBodyShadow();
}

static float ModelWorldScale()
{
    float longest = modelExtent.x;

    if (modelExtent.y > longest)
        longest = modelExtent.y;
    if (modelExtent.z > longest)
        longest = modelExtent.z;

    if (longest < 1e-6f)
        longest = 1.0f;

    return MODEL_FIT_SIZE / longest * modelScale;
}

// 모델 중심이 놓이는 월드 자리 (움직임 제외): 바닥 위에 세우고 슬라이더만큼 옮김
static DirectX::XMFLOAT3 ModelWorldCenter()
{
    return DirectX::XMFLOAT3{modelOffset.x, modelOffset.y + modelExtent.y * 0.5f * ModelWorldScale() + MODEL_FLOOR_GAP, modelOffset.z};
}

static void ApplyPointLights()
{
    const DirectX::XMFLOAT3 center = ModelWorldCenter();

    for (int i = 0; i < POINT_LIGHT_COUNT; i++)
    {
        const ViewerPointLight& light = pointLights[i];
        const float cp = cosf(light.pitch);

        LightDesc desc;
        desc.type = 2;
        desc.inverseSquared = false;
        desc.falloffExponent = 2.0f;
        desc.position.x = center.x + cp * sinf(light.yaw) * light.distance;
        desc.position.y = center.y + sinf(light.pitch) * light.distance;
        desc.position.z = center.z + cp * cosf(light.yaw) * light.distance;
        desc.color = light.color;
        desc.intensity = light.enable ? light.intensity : 0.0f;
        desc.attenuationRadius = light.radius;

        UpdateDataBox(pointLightIds[i], MakeLight(desc));

        DtB_3DGeneral marker = DtB_3DGeneral();
        marker.worldMat = DirectX::XMMatrixTranspose(DirectX::XMMatrixScaling(POINT_LIGHT_MARKER_SIZE, POINT_LIGHT_MARKER_SIZE, POINT_LIGHT_MARKER_SIZE) *
                DirectX::XMMatrixTranslation(desc.position.x, desc.position.y, desc.position.z));
        UpdateDataBox(pointLightMarkerIds[i], marker);

        DtB_DebugColor markerColor = DtB_DebugColor();
        markerColor.color = DirectX::XMFLOAT4{light.color.x, light.color.y, light.color.z, 1.0f};
        UpdateDataBox(pointLightColorIds[i], markerColor);
    }
}

static void ResetCamera()
{
    camYaw = CAM_YAW_DEFAULT;
    camPitch = CAM_PITCH_DEFAULT;
    camDistance = CAM_DISTANCE_DEFAULT;
    camPan = DirectX::XMFLOAT3{0.0f, 0.0f, 0.0f};
}

static void SendCamera()
{
    const DirectX::XMFLOAT3 center = ModelWorldCenter();

    const float cp = cosf(camPitch);
    auto target = DirectX::XMVectorSet(center.x + camPan.x, center.y + camPan.y, center.z + camPan.z, 1.0f);
    auto toEye = DirectX::XMVectorSet(cp * sinf(camYaw), sinf(camPitch), -cp * cosf(camYaw), 0.0f);
    auto eyePos = DirectX::XMVectorAdd(target, DirectX::XMVectorScale(toEye, camDistance));
    auto upVec = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

    auto viewM = DirectX::XMMatrixLookAtLH(eyePos, target, upVec);

    RTB_SetCamera rtbCam = {};
    rtbCam.view = DirectX::XMMatrixTranspose(viewM);
    rtbCam.proj = DirectX::XMMatrixTranspose(projM);
    rtbCam.viewProj = DirectX::XMMatrixMultiplyTranspose(viewM, projM);
    DirectX::XMStoreFloat3(&rtbCam.eyePos, eyePos);

    SendRTB(rtbCam);
}

static DirectX::XMMATRIX MakeFurWorld()
{
    const DirectX::XMFLOAT3 center = ModelWorldCenter();
    const float scale = ModelWorldScale();

    float px = center.x;
    float py = center.y;
    float pz = center.z;
    float rotY = 0.0f;

    if (furMotion == FurMotionType_Orbit)
    {
        px += 0.8f * cosf(motionTime);
        pz += 0.8f * sinf(motionTime);
    }
    else if (furMotion == FurMotionType_Bob)
        py += 0.3f * sinf(motionTime * 2.0f);
    else if (furMotion == FurMotionType_Spin)
        rotY = motionTime * 2.0f;
    else if (furMotion == FurMotionType_Shake)
        px += 0.15f * sinf(motionTime * 12.0f);

    return DirectX::XMMatrixTranslation(-modelCenter.x, -modelCenter.y, -modelCenter.z) * DirectX::XMMatrixScaling(scale, scale, scale) *
            DirectX::XMMatrixRotationY(rotY) * DirectX::XMMatrixTranslation(px, py, pz);
}


static std::string FileLabel(const std::wstring& path)
{
    const size_t slash = path.find_last_of(L"\\/");
    const std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);

    const int len = WideCharToMultiByte(CP_UTF8, 0, name.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1)
        return "-";

    std::string label((size_t)len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, name.c_str(), -1, label.data(), len, nullptr, nullptr);

    return label;
}

static std::string ToUtf8(const std::wstring& text)
{
    const int len = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1)
        return std::string();

    std::string out((size_t)len - 1, ' ');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), len, nullptr, nullptr);

    return out;
}

static std::wstring FromUtf8(const std::string& text)
{
    const int len = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (len <= 1)
        return std::wstring();

    std::wstring out((size_t)len - 1, L' ');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), len);

    return out;
}

static std::wstring FileDir(const std::wstring& path)
{
    const size_t slash = path.find_last_of(L"\\/");

    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
}

static std::wstring FindTextureFile(const std::wstring& path, const std::wstring& fallbackDir)
{
    if (path.empty())
        return std::wstring();

    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
        return path;

    const size_t slash = path.find_last_of(L"\\/");
    const std::wstring beside = fallbackDir + (slash == std::wstring::npos ? path : path.substr(slash + 1));

    if (GetFileAttributesW(beside.c_str()) != INVALID_FILE_ATTRIBUTES)
        return beside;

    return std::wstring();
}

static bool NameHasFur(const std::string& name)
{
    std::string lower = name;

    for (size_t i = 0; i < lower.size(); i++)
        lower[i] = (char)tolower((unsigned char)lower[i]);

    return lower.find("fur") != std::string::npos;
}

static bool AskOpenPath(const wchar_t* filter, std::wstring& path)
{
    wchar_t buffer[MAX_PATH] = {};

    OPENFILENAMEW dialog = {};
    dialog.lStructSize = sizeof(OPENFILENAMEW);
    dialog.hwndOwner = GetActiveWindow();
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = buffer;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetOpenFileNameW(&dialog))
        return false;

    path = buffer;

    return true;
}

static bool AskSavePath(const wchar_t* filter, const wchar_t* extension, std::wstring& path)
{
    wchar_t buffer[MAX_PATH] = {};

    OPENFILENAMEW dialog = {};
    dialog.lStructSize = sizeof(OPENFILENAMEW);
    dialog.hwndOwner = GetActiveWindow();
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = buffer;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = extension;
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetSaveFileNameW(&dialog))
        return false;

    path = buffer;

    return true;
}


static bool SetMaterialTexture(size_t material, int slot, const std::wstring& path, bool reload);
static bool IsTexturePathUsed(const std::wstring& path);
static void ReleaseViewerTexture(const std::wstring& name);

// 모델 갈아 끼우기: 새 메쉬 + 털 버퍼를 새 이름으로 만들고 이전 것은 같은 프레임에 해제 요청 (같은 이름을 해제하고 다시 만드는 건 허브 계약 밖)
// 본이 있는 파일은 스킨드 그대로 넘김 (본 행렬은 furBoneId 의 단위 행렬 = 바인드 포즈)
static bool LoadFurModel(const std::wstring& path)
{
    Mesh mesh;
    MeshFileInfo info;

    if (!ReadMeshFile(path.c_str(), mesh, &info))
        return false;

    const bool skinned = mesh.vertexType == VertexType_Skinned;
    const size_t vertexCount = skinned ? mesh.verticesSkinned.size() : mesh.verticesStatic.size();

    if ((!skinned && mesh.vertexType != VertexType_Static) || vertexCount == 0)
        return false;

    DirectX::XMFLOAT3 lo = skinned ? mesh.verticesSkinned[0].Pos : mesh.verticesStatic[0].Pos;
    DirectX::XMFLOAT3 hi = lo;

    for (size_t i = 1; i < vertexCount; i++)
    {
        const DirectX::XMFLOAT3& p = skinned ? mesh.verticesSkinned[i].Pos : mesh.verticesStatic[i].Pos;

        lo.x = p.x < lo.x ? p.x : lo.x;
        lo.y = p.y < lo.y ? p.y : lo.y;
        lo.z = p.z < lo.z ? p.z : lo.z;
        hi.x = p.x > hi.x ? p.x : hi.x;
        hi.y = p.y > hi.y ? p.y : hi.y;
        hi.z = p.z > hi.z ? p.z : hi.z;
    }

    const std::wstring name = FUR_MODEL_NAME + std::to_wstring(++modelSerial);
    const uint16_t subMeshCount = mesh.subMeshes.empty() ? 1 : (uint16_t)mesh.subMeshes.size();

    std::vector<ViewerMaterial> materials(info.materials.empty() ? 1 : info.materials.size());
    std::vector<uint16_t> subMeshMaterials(subMeshCount, 0);
    bool anyFurName = false;

    for (size_t i = 0; i < materials.size(); i++)
    {
        if (i < info.materials.size())
            materials[i].label = info.materials[i].name;

        if (materials[i].label.empty())
            materials[i].label = "material " + std::to_string(i);

        anyFurName = anyFurName || NameHasFur(materials[i].label);
    }

    for (size_t i = 0; i < materials.size(); i++)
    {
        if (anyFurName && !NameHasFur(materials[i].label))
            materials[i].type = ViewerMaterialType_Plain;

        for (size_t k = 0; k < materialList.size(); k++)
        {
            if (materialList[k].label != materials[i].label)
                continue;

            materials[i].type = materialList[k].type;

            for (int slot = 0; slot < ViewerTexSlot_Count; slot++)
                materials[i].texPath[slot] = materialList[k].texPath[slot];

            break;
        }
    }

    for (uint16_t s = 0; s < subMeshCount; s++)
    {
        uint16_t material = s < info.subMeshMaterial.size() ? info.subMeshMaterial[s] : 0;

        if (material >= materials.size())
            material = 0;

        subMeshMaterials[s] = material;
        materials[material].subMeshCount++;
    }

    FurMesh loaded;

    if (!CreateFurMesh(loaded, name.c_str(), std::move(mesh)))
        return false;

    resourceCommand |= RTBCMD_Upload_Resource;

    if (!furMesh.name.empty())
    {
        ReleaseMesh(furMesh.name);
        ReleaseMesh(furMesh.name + FUR_SHELL_SUFFIX);
        ReleaseComputeBuffer(furMesh.name);
        ReleaseComputeBuffer(furMesh.name + FUR_SHELL_SUFFIX);
        ReleaseComputeBuffer(furMesh.name + FUR_SOURCE_SUFFIX);

        resourceCommand |= RTBCMD_Release_Resource;
    }

    const std::vector<ViewerMaterial> oldMaterials = materialList;

    furMesh = loaded;
    modelSubMeshCount = subMeshCount;
    materialList = materials;
    subMeshMaterialList = subMeshMaterials;
    materialDirty = true;

    const std::wstring modelDir = FileDir(path);

    for (size_t i = 0; i < materialList.size() && i < info.materials.size(); i++)
    {
        const std::wstring* filePaths[ViewerTexSlot_Count] = {&info.materials[i].diffusePath, &info.materials[i].normalPath, &info.materials[i].ormPath, &info.materials[i].emissionPath, nullptr};

        for (int slot = 0; slot < ViewerTexSlot_Count; slot++)
        {
            if (filePaths[slot] == nullptr || filePaths[slot]->empty() || !materialList[i].texPath[slot].empty())
                continue;

            const std::wstring found = FindTextureFile(*filePaths[slot], modelDir);

            if (!found.empty())
                SetMaterialTexture(i, slot, found, false);
        }
    }

    std::vector<std::wstring> released;

    for (size_t i = 0; i < oldMaterials.size(); i++)
    {
        for (int slot = 0; slot < ViewerTexSlot_Count; slot++)
        {
            const std::wstring& oldPath = oldMaterials[i].texPath[slot];

            if (IsTexturePathUsed(oldPath) || std::find(released.begin(), released.end(), oldPath) != released.end())
                continue;

            released.push_back(oldPath);
            ReleaseViewerTexture(oldPath);
        }
    }

    modelCenter = DirectX::XMFLOAT3{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
    modelExtent = DirectX::XMFLOAT3{hi.x - lo.x, hi.y - lo.y, hi.z - lo.z};
    modelLabel = FileLabel(path);

    furSim.vertexCount = furMesh.vertexCount;
    furSim.reset = 1;

    return true;
}

// 텍스처 읽기: 처음 보는 경로는 새로 올리고, 이미 올린 경로는 내용만 다시 읽어 덮어씀 (그림 고치고 다시 읽기)
// 이전에 끼워 뒀던 텍스처는 갈아 끼울 때 해제함: 해제로 텍스처 id 가 밀리니 뷰어는 이름만 들고, 레이어 (배경 / IBL) 는 매 프레임, 털 texProp 은 보낼 때마다 이름으로 id 를 다시 얻음
static TexID LoadFurTexture(const std::wstring& path, TextureColorSpace colorSpace)
{
    const size_t dot = path.find_last_of(L'.');
    const bool dds = dot != std::wstring::npos && _wcsicmp(path.c_str() + dot, L".dds") == 0;
    const TextureFileFormat format = dds ? TextureFileFormat_DDS : TextureFileFormat_None;

    if (GetTexId(path) == 0)
    {
        const TexID id = LoadTexture(path.c_str(), format, TextureType_2D, colorSpace);

        if (id != 0)
            resourceCommand |= RTBCMD_Upload_Resource;

        return id;
    }

    Texture tex = {};

    if (!ReadTextureFile(path.c_str(), format, TextureType_2D, colorSpace, tex))
        return 0;

    if (!UpdateTexture(path, std::move(tex)))
        return 0;

    resourceCommand |= RTBCMD_Update_Resource;

    return GetTexId(path);
}

static void ReleaseViewerTexture(const std::wstring& name)
{
    if (name.empty() || GetTexId(name) == 0)
        return;

    if (ReleaseTexture(name))
        resourceCommand |= RTBCMD_Release_Resource;
}

static TextureColorSpace TexSlotColorSpace(int slot)
{
    return slot == ViewerTexSlot_Base || slot == ViewerTexSlot_Emission ? TextureColorSpace_SRGB : TextureColorSpace_Linear;
}

static bool IsTexSlotShown(int type, int slot)
{
    if (type == ViewerMaterialType_Fur)
        return slot != ViewerTexSlot_Emission;

    if (type == ViewerMaterialType_Plain)
        return slot != ViewerTexSlot_FurMap;

    return false;
}

static bool IsTexturePathUsed(const std::wstring& path)
{
    if (path.empty())
        return false;

    for (size_t i = 0; i < materialList.size(); i++)
    {
        for (int slot = 0; slot < ViewerTexSlot_Count; slot++)
        {
            if (materialList[i].texPath[slot] == path)
                return true;
        }
    }

    return false;
}

static bool SetMaterialTexture(size_t material, int slot, const std::wstring& path, bool reload)
{
    if (material >= materialList.size() || slot < 0 || slot >= ViewerTexSlot_Count)
        return false;

    if ((reload || GetTexId(path) == 0) && LoadFurTexture(path, TexSlotColorSpace(slot)) == 0)
        return false;

    const std::wstring oldPath = materialList[material].texPath[slot];

    materialList[material].texPath[slot] = path;
    materialDirty = true;

    if (!IsTexturePathUsed(oldPath))
        ReleaseViewerTexture(oldPath);

    if (slot == ViewerTexSlot_FurMap)
        furParams.flags |= FurFlag_UseMap;

    return true;
}

static void ClearMaterialTexture(size_t material, int slot)
{
    const std::wstring oldPath = materialList[material].texPath[slot];

    materialList[material].texPath[slot].clear();
    materialDirty = true;

    if (!IsTexturePathUsed(oldPath))
        ReleaseViewerTexture(oldPath);
}

static bool ReloadMaterialTextures()
{
    std::vector<std::wstring> done;
    bool ok = true;

    for (size_t i = 0; i < materialList.size(); i++)
    {
        for (int slot = 0; slot < ViewerTexSlot_Count; slot++)
        {
            const std::wstring& path = materialList[i].texPath[slot];

            if (path.empty() || std::find(done.begin(), done.end(), path) != done.end())
                continue;

            done.push_back(path);
            ok = LoadFurTexture(path, TexSlotColorSpace(slot)) != 0 && ok;
        }
    }

    materialDirty = true;

    return ok;
}

static std::string MaterialTexPropName(size_t material)
{
    return MATERIAL_TEXPROP + std::to_string(material);
}

static TexID MaterialTexId(const std::wstring& path, TexID fallback)
{
    const TexID id = path.empty() ? 0 : GetTexId(path);

    return id != 0 ? id : fallback;
}

static void ApplyMaterials()
{
    for (size_t i = 0; i < materialList.size(); i++)
    {
        const ViewerMaterial& material = materialList[i];
        const bool fur = material.type == ViewerMaterialType_Fur;

        TexProp prop = {};
        prop.texId[0] = MaterialTexId(material.texPath[ViewerTexSlot_Base], RESERVED_TEX_NONE_DIFFUSE_ID);
        prop.texId[1] = MaterialTexId(material.texPath[ViewerTexSlot_Normal], RESERVED_TEX_NONE_NORMAL_ID);
        prop.texId[2] = MaterialTexId(material.texPath[ViewerTexSlot_ORM], RESERVED_TEX_NONE_ORM_ID);
        prop.texId[3] = MaterialTexId(material.texPath[fur ? ViewerTexSlot_FurMap : ViewerTexSlot_Emission], RESERVED_TEX_NONE_EMISSION_ID);

        const std::string name = MaterialTexPropName(i);

        if (i < materialPropCount)
        {
            UpdateTexProp(name, prop);
            resourceCommand |= RTBCMD_Update_Prop;
            continue;
        }

        CreateTexProp(name.c_str(), prop);
        resourceCommand |= RTBCMD_Upload_Prop;
        materialPropCount = i + 1;
    }

    materialDirty = false;
}

static void ApplyEnvironment()
{
    Layer_IBL ibl;
    ibl.specularTexId = GetTexId(envSpecularName);
    ibl.diffuseTexId = GetTexId(envDiffuseName);

    SetLayerIBL(ibl);
    ApplyBackground();
}

static bool StartEnvBake(const std::wstring& path)
{
    if (envBakeProcess != nullptr)
        return false;

    CreateDirectoryW(ENV_OUT_DIR, nullptr);

    const std::wstring stem = std::wstring(ENV_OUT_DIR) + L"/env_" + std::to_wstring(++envSerial);

    envBakeSpecular = stem + L"_specular.dds";
    envBakeDiffuse = stem + L"_diffuse.dds";
    envBakeLabel = FileLabel(path);

    std::wstring command = std::wstring(L"\"") + ENV_BAKE_EXE + L"\" \"" + path + L"\" \"" + envBakeSpecular + L"\" \"" + envBakeDiffuse + L"\" " +
            ENV_SPECULAR_SIZE + L" " + ENV_DIFFUSE_SIZE;

    STARTUPINFOW startup = {};
    startup.cb = sizeof(STARTUPINFOW);

    PROCESS_INFORMATION process = {};

    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process))
        return false;

    CloseHandle(process.hThread);
    envBakeProcess = process.hProcess;

    return true;
}

static void PollEnvBake()
{
    if (envBakeProcess == nullptr)
        return;

    if (WaitForSingleObject(envBakeProcess, 0) != WAIT_OBJECT_0)
        return;

    DWORD exitCode = 1;
    GetExitCodeProcess(envBakeProcess, &exitCode);
    CloseHandle(envBakeProcess);
    envBakeProcess = nullptr;

    if (exitCode != 0)
    {
        statusText = "environment bake FAILED (hdr panorama or square cube dds)";
        return;
    }

    const TexID specularId = LoadTexture(envBakeSpecular.c_str(), TextureFileFormat_DDS, TextureType_Cube, TextureColorSpace_Linear);
    const TexID diffuseId = LoadTexture(envBakeDiffuse.c_str(), TextureFileFormat_DDS, TextureType_Cube, TextureColorSpace_Linear);

    if (specularId == 0 || diffuseId == 0)
    {
        statusText = "environment load FAILED";
        return;
    }

    resourceCommand |= RTBCMD_Upload_Resource;

    ReleaseViewerTexture(skyName);

    if (envSpecularName != skyName)
        ReleaseViewerTexture(envSpecularName);

    ReleaseViewerTexture(envDiffuseName);

    skyName = envBakeSpecular;
    envSpecularName = envBakeSpecular;
    envDiffuseName = envBakeDiffuse;
    envLabel = envBakeLabel;

    statusText = "environment loaded";
}


// 슬라이더 값 저장 / 불러오기: 한 줄에 "이름 값 ..." (모르는 이름은 건너뜀, 없는 이름은 지금 값 유지)
struct SettingField
{
    const char* name;
    float* value;
    int count;
};

static const SettingField SETTING_FIELDS[] =
{
    {"length", &furParams.length, 1},
    {"densityU", &furParams.densityU, 1},
    {"densityV", &furParams.densityV, 1},
    {"thickness", &furParams.thickness, 1},
    {"body", &furParams.body, 1},
    {"tipSharp", &furParams.tipSharp, 1},
    {"scatter", &furParams.scatter, 1},
    {"minLength", &furParams.minLength, 1},
    {"fineDensity", &furParams.fineDensity, 1},
    {"fineVariation", &furParams.fineVariation, 1},
    {"comb", &furSim.comb.x, 3},
    {"rootColor", &furParams.rootColor.x, 3},
    {"tipColor", &furParams.tipColor.x, 3},
    {"colorJitter", &furParams.colorJitter, 1},
    {"rootDarkness", &furParams.rootDarkness, 1},
    {"wrap", &furParams.wrap, 1},
    {"shadeThreshold", &furParams.shadeThreshold, 1},
    {"shadeSoftness", &furParams.shadeSoftness, 1},
    {"shadeJitter", &furParams.shadeJitter, 1},
    {"shadeColor", &furParams.shadeColor.x, 3},
    {"shadeStrength", &furParams.shadeStrength, 1},
    {"envAmount", &furParams.envAmount, 1},
    {"specStrength", &furParams.specStrength, 1},
    {"rimStrength", &furParams.rimStrength, 1},
    {"rimPower", &furParams.rimPower, 1},
    {"backStrength", &furParams.backStrength, 1},
    {"backPower", &furParams.backPower, 1},
    {"stiffness", &furSim.stiffness, 1},
    {"damping", &furSim.damping, 1},
    {"gravity", &furSim.gravity.x, 3},
    {"bendCurve", &furParams.bendCurve, 1},
    {"modelScale", &modelScale, 1},
    {"modelOffset", &modelOffset.x, 3},
    {"sunYaw", &sunYaw, 1},
    {"sunPitch", &sunPitch, 1},
    {"sunIntensity", &sunIntensity, 1},
    {"envIntensity", &envIntensity, 1},
    {"exposureEV", &tonemapSet.exposureEV, 1},
};

static bool SaveSettings(const std::wstring& path)
{
    std::ofstream file(path);

    if (!file.is_open())
        return false;

    file << "shells " << furParams.shellCount << "\n";
    file << "style " << furStyle << "\n";
    file << "texBlend " << ((furParams.flags & FurFlag_TexBlend) != 0 ? 1 : 0) << "\n";
    file << "furCast " << furCast << "\n";
    file << "selfShadow " << selfShadow << "\n";

    for (int i = 0; i < POINT_LIGHT_COUNT; i++)
    {
        const ViewerPointLight& light = pointLights[i];

        file << "pointLight " << i << " " << (light.enable ? 1 : 0) << " " << light.yaw << " " << light.pitch << " " << light.distance << " "
             << light.color.x << " " << light.color.y << " " << light.color.z << " " << light.intensity << " " << light.radius << "\n";
    }

    for (const SettingField& field : SETTING_FIELDS)
    {
        file << field.name;

        for (int i = 0; i < field.count; i++)
            file << " " << field.value[i];

        file << "\n";
    }

    for (size_t i = 0; i < materialList.size(); i++)
    {
        const ViewerMaterial& material = materialList[i];

        if (material.subMeshCount == 0)
            continue;

        file << "material\t" << material.label << "\t" << MATERIAL_TYPE_NAMES[material.type] << "\n";

        for (int slot = 0; slot < ViewerTexSlot_Count; slot++)
        {
            if (!material.texPath[slot].empty())
                file << "materialTex\t" << material.label << "\t" << TEX_SLOT_NAMES[slot] << "\t" << ToUtf8(material.texPath[slot]) << "\n";
        }
    }

    return file.good();
}

static void LoadMaterialLine(const std::string& line, const std::wstring& settingsDir)
{
    std::vector<std::string> parts;
    size_t start = 0;

    while (start <= line.size())
    {
        size_t end = line.find('\t', start);

        if (end == std::string::npos)
            end = line.size();

        parts.push_back(line.substr(start, end - start));
        start = end + 1;
    }

    if (parts.size() < 3)
        return;

    size_t material = 0;

    while (material < materialList.size() && materialList[material].label != parts[1])
        material++;

    if (material >= materialList.size())
        return;

    if (parts[0] == "material")
    {
        for (int type = 0; type <= ViewerMaterialType_Hidden; type++)
        {
            if (parts[2] == MATERIAL_TYPE_NAMES[type])
                materialList[material].type = type;
        }

        materialDirty = true;
        return;
    }

    if (parts.size() < 4)
        return;

    for (int slot = 0; slot < ViewerTexSlot_Count; slot++)
    {
        if (parts[2] != TEX_SLOT_NAMES[slot])
            continue;

        const std::wstring found = FindTextureFile(FromUtf8(parts[3]), settingsDir);

        if (!found.empty())
            SetMaterialTexture(material, slot, found, false);
    }
}

static bool LoadSettings(const std::wstring& path)
{
    std::ifstream file(path);

    if (!file.is_open())
        return false;

    std::string line;

    while (std::getline(file, line))
    {
        std::istringstream words(line);
        std::string name;

        if (!(words >> name))
            continue;

        if (name == "rootColor1")
            name = "rootColor";

        if (name == "tipColor1")
            name = "tipColor";

        if (name == "material" || name == "materialTex")
        {
            LoadMaterialLine(line, FileDir(path));
            continue;
        }

        if (name == "shells")
        {
            int shells = 0;

            if (words >> shells && shells >= 1 && shells <= 64)
                furParams.shellCount = (uint32_t)shells;
        }
        else if (name == "style")
        {
            int style = 0;

            if (words >> style && (style == FurStyleType_Lit || style == FurStyleType_Toon))
                furStyle = style;
        }
        else if (name == "texBlend")
        {
            int blend = 0;

            if (words >> blend)
                furParams.flags = blend != 0 ? (furParams.flags | FurFlag_TexBlend) : (furParams.flags & ~(uint32_t)FurFlag_TexBlend);
        }
        else if (name == "furCast")
        {
            int cast = 0;

            if (words >> cast && cast >= FurCastType_Full && cast <= FurCastType_None)
                furCast = cast;
        }
        else if (name == "selfShadow")
        {
            int self = 0;

            if (words >> self && (self == SelfShadowType_Body || self == SelfShadowType_Full))
                selfShadow = self;
        }
        else if (name == "pointLight")
        {
            int index = -1;
            int enable = 0;
            ViewerPointLight light = {};

            if (words >> index >> enable >> light.yaw >> light.pitch >> light.distance >> light.color.x >> light.color.y >> light.color.z >> light.intensity >> light.radius
                && index >= 0 && index < POINT_LIGHT_COUNT)
            {
                light.enable = enable != 0;
                pointLights[index] = light;
            }
        }
        else
        {
            for (const SettingField& field : SETTING_FIELDS)
            {
                if (name != field.name)
                    continue;

                float values[3] = {};
                bool ok = true;

                for (int i = 0; i < field.count; i++)
                    ok = ok && (bool)(words >> values[i]);

                if (ok)
                {
                    for (int i = 0; i < field.count; i++)
                        field.value[i] = values[i];
                }

                break;
            }
        }
    }

    ApplySun();
    SetLayerEnvIntensity(envIntensity);
    SendRTB(tonemapSet);

    return true;
}



GameService::GameService()
{
}


bool GameService::Init(int width, int height)
{
    // 리소스 이름이 곧 나중에 사용할 키, 잘 보관해 두세요
    #pragma region UploadResources

    sunAtlas = CreateShadowAtlas(L"SunShadowAtlas", 2048, 1);

    if (sunAtlas.size == 0)
        return false;

    bodyAtlas = CreateShadowAtlas(L"BodyShadowAtlas", 2048, 1);

    if (bodyAtlas.size == 0)
        return false;

    bodyShadowPresetId = AddDataBox(DtB_ShadowPreset());

    RTB_SetShadowPreset rtbBodyPreset = {};
    rtbBodyPreset.shadowPreset = bodyShadowPresetId;
    rtbBodyPreset.slot = BODY_SHADOW_PRESET_SLOT;

    SendRTB(rtbBodyPreset);

    if (!InitFur())
        return false;

    if (!LoadMesh(L"res/Box2.obj"))
        return false;

    furParams = MakeDefaultFur();
    furSim = MakeDefaultFurSim();

    if (!LoadFurModel(FUR_MODEL_FILE))
        return false;

    if (!LoadTexture(L"res/skybox.dds", TextureFileFormat_DDS, TextureType_Cube, TextureColorSpace_SRGB))
        return false;

    if (!LoadTexture(L"res/skybox_specular.dds", TextureFileFormat_DDS, TextureType_Cube, TextureColorSpace_Linear))
        return false;

    if (!LoadTexture(L"res/skybox_diffuse.dds", TextureFileFormat_DDS, TextureType_Cube, TextureColorSpace_Linear))
        return false;

    size_t firstMaterial = 0;

    while (firstMaterial + 1 < materialList.size() && materialList[firstMaterial].subMeshCount == 0)
        firstMaterial++;

    if (GetFileAttributesW(FUR_BASE_FILE) != INVALID_FILE_ATTRIBUTES)
        SetMaterialTexture(firstMaterial, ViewerTexSlot_Base, FUR_BASE_FILE, false);

    if (GetFileAttributesW(FUR_MAP_FILE) != INVALID_FILE_ATTRIBUTES)
        SetMaterialTexture(firstMaterial, ViewerTexSlot_FurMap, FUR_MAP_FILE, false);

    ApplyMaterials();

    RTB_UpdateResources res = {};
    res.command = RTBCMD_Upload;

    SendRTB(res);

    resourceCommand = 0;

    #pragma endregion



    // 화면 층을 나누고(Layer) 층별로 배경이나 기타 설정을 해줘요
    #pragma region SetLayerOption

    ApplyBackground();

    Layer_IBL ibl;
    ibl.specularTexId = GetTexId(L"res/skybox_specular.dds");
    ibl.diffuseTexId = GetTexId(L"res/skybox_diffuse.dds");

    SetLayerIBL(ibl);
    SetLayerEnvIntensity(envIntensity);

    #pragma endregion



    // 후처리는 헬퍼로 한 번 보내두면 계속 적용돼요 (값을 바꾸거나 끌 때만 다시 보내기)
    #pragma region SetPostProcess

    ssaoSet.enable = false;
    aoBlurSet.enable = false;
    SendRTB(ssaoSet);
    SendRTB(aoBlurSet);

    tonemapSet.ppSlot = PP_SLOT_TONEMAP;
    SendRTB(tonemapSet);

    fxaaSet.ppSlot = PP_SLOT_FXAA;
    SendRTB(fxaaSet);

    #pragma endregion



    // 전역 데이터, 카메라나 조명 값을 설정해요
    #pragma region SetCondition

    projM = DirectX::XMMatrixPerspectiveFovLH(CAM_FOV, (float)width / (float)height, 0.05f, 200.0f);
    camViewHeight = (float)height;

    SendCamera();

    globalLight.ambient = DirectX::XMFLOAT4(0.0f, 0.0f, 0.0f, 1.0f);

    sunShadow.cascade = 0;
    sunShadow.atlas = sunAtlas;
    sunShadow.splitEnd = 1000.0f;
    sunShadow.enable = false;

    ApplySun();

    for (int i = 0; i < POINT_LIGHT_COUNT; i++)
    {
        pointLightIds[i] = AddDataBox(MakeLight(LightDesc()));
        pointLightMarkerIds[i] = AddDataBox(DtB_3DGeneral());
        pointLightColorIds[i] = AddDataBox(DtB_DebugColor());

        RTB_SetLight rtbLight = {};
        rtbLight.light = pointLightIds[i];
        rtbLight.slot = (uint16_t)(POINT_LIGHT_SLOT_FIRST + i);

        SendRTB(rtbLight);
    }

    ApplyPointLights();

    #pragma endregion



    // 렌더러에 넘겨줄수 있는 데이터를 보관해요 - 데이터는 서비스 자율 접근, 고정 아이디를 씁니다
    #pragma region StoreData

    DtB_3DGeneral floorData = DtB_3DGeneral();
    floorData.worldMat = DirectX::XMMatrixTranspose(DirectX::XMMatrixScaling(4.0f, 0.05f, 4.0f) * DirectX::XMMatrixTranslation(0.0f, -0.05f, 0.0f));
    floorData.blendColor = DirectX::XMFLOAT4{0.45f, 0.45f, 0.45f, 1.0f};
    floorData.roughness = 1.0f;
    floorData.metalic = 0.0f;

    for (int i = 0; i < POINT_LIGHT_COUNT; i++)
        floorData.affectLights[i] = (uint32_t)(POINT_LIGHT_SLOT_FIRST + i);

    floorDataId = AddDataBox(floorData);

    furData = DtB_3DGeneral();
    furData.worldMat = DirectX::XMMatrixTranspose(MakeFurWorld());
    furData.blendColor = DirectX::XMFLOAT4{1.0f, 1.0f, 1.0f, 1.0f};
    furData.roughness = 1.0f;
    furData.metalic = 1.0f;

    for (int i = 0; i < POINT_LIGHT_COUNT; i++)
        furData.affectLights[i] = (uint32_t)(POINT_LIGHT_SLOT_FIRST + i);

    furDataId = AddDataBox(furData);

    DtB_3DOptional furBones = DtB_3DOptional();

    for (size_t i = 0; i < SKIN_BONE_MAX; i++)
        furBones.boneTransforms[i] = DirectX::XMMatrixIdentity();

    furBoneId = AddDataBox(furBones);

    furParamsId = AddDataBox(furParams);
    furParamsNoMapId = AddDataBox(furParams);
    furSimId = AddDataBox(furSim);

    DrawOption floorOption;

    if (!MakeDrawRequestAndProps(floorOption, "FloorDraw", "FloorMat", floorDrawReq, GetMeshId(L"res/Box2.obj"), floorDataId))
        return false;

    #pragma endregion

    return true;
}

void GameService::Finalize()
{
    if (envBakeProcess != nullptr)
    {
        CloseHandle(envBakeProcess);
        envBakeProcess = nullptr;
    }

    DataBoxCustomizer::RemoveDataBox<DtB_FurSim>(furSimId);
    DataBoxCustomizer::RemoveDataBox<DtB_Fur>(furParamsNoMapId);
    DataBoxCustomizer::RemoveDataBox<DtB_Fur>(furParamsId);
    LayerList[0].shadowPresets[BODY_SHADOW_PRESET_SLOT] = 0;
    RemoveDataBox(DataBoxType_DataBox_RenderShadowPreset, bodyShadowPresetId);

    for (int i = 0; i < POINT_LIGHT_COUNT; i++)
    {
        RemoveDataBox(DataBoxType_DataBox_RenderDebugColor, pointLightColorIds[i]);
        RemoveDataBox(DataBoxType_DataBox_Render3DGeneral, pointLightMarkerIds[i]);
        RemoveDataBox(DataBoxType_DataBox_RenderLight, pointLightIds[i]);
    }

    RemoveDataBox(DataBoxType_DataBox_Render3DOptional, furBoneId);
    RemoveDataBox(DataBoxType_DataBox_Render3DGeneral, furDataId);
    RemoveDataBox(DataBoxType_DataBox_Render3DGeneral, floorDataId);
}


void GameService::Update()
{
    const float dt = FrameSeconds();

    PollEnvBake();
    ApplyEnvironment();

#if RENDER_IMGUI_MODE == RENDER_IMGUI_ENABLE
    ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(380.0f, 640.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Fur Demo");

    std::wstring picked;

    if (ImGui::Button("save settings...") && AskSavePath(SETTINGS_FILTER, L"txt", picked))
        statusText = SaveSettings(picked) ? "settings saved" : "settings save FAILED";

    ImGui::SameLine();

    if (ImGui::Button("load settings...") && AskOpenPath(SETTINGS_FILTER, picked))
        statusText = LoadSettings(picked) ? "settings loaded" : "settings load FAILED";

    if (!statusText.empty())
        ImGui::TextUnformatted(statusText.c_str());

    furMapLoaded = false;

    for (size_t i = 0; i < materialList.size(); i++)
    {
        if (materialList[i].subMeshCount != 0 && materialList[i].type == ViewerMaterialType_Fur && !materialList[i].texPath[ViewerTexSlot_FurMap].empty())
            furMapLoaded = true;
    }

    if (ImGui::BeginTabBar("tabs"))
    {
        if (ImGui::BeginTabItem("model"))
        {
            if (ImGui::Button("model...") && AskOpenPath(MODEL_FILTER, picked))
                statusText = LoadFurModel(picked) ? "model loaded" : "model load FAILED (needs UV + normals)";

            ImGui::SameLine();
            ImGui::TextUnformatted(modelLabel.c_str());

            if (ImGui::Button("reload textures"))
                statusText = ReloadMaterialTextures() ? "textures reloaded" : "texture reload FAILED";

            ImGui::SeparatorText("materials");

            for (size_t i = 0; i < materialList.size(); i++)
            {
                if (materialList[i].subMeshCount == 0)
                    continue;

                const int typeBefore = materialList[i].type;

                ImGui::PushID((int)i);
                ImGui::SetNextItemWidth(90.0f);
                ImGui::Combo("##type", &materialList[i].type, "fur\0plain\0hidden\0");
                ImGui::SameLine();
                ImGui::Text("%s (%d)", materialList[i].label.c_str(), (int)materialList[i].subMeshCount);

                if (materialList[i].type != typeBefore)
                    materialDirty = true;

                ImGui::Indent();

                for (int slot = 0; slot < ViewerTexSlot_Count; slot++)
                {
                    if (!IsTexSlotShown(materialList[i].type, slot))
                        continue;

                    ImGui::PushID(slot);

                    if (ImGui::Button(TEX_SLOT_LABELS[slot]) && AskOpenPath(TEXTURE_FILTER, picked))
                        statusText = SetMaterialTexture(i, slot, picked, true) ? "texture loaded" : "texture load FAILED";

                    if (slot == ViewerTexSlot_FurMap && ImGui::IsItemHovered())
                        ImGui::SetTooltip("brightness = fur length, black = no fur");

                    ImGui::SameLine();

                    if (materialList[i].texPath[slot].empty())
                        ImGui::TextUnformatted("-");
                    else
                    {
                        ImGui::TextUnformatted(FileLabel(materialList[i].texPath[slot]).c_str());
                        ImGui::SameLine();

                        if (ImGui::SmallButton("x"))
                            ClearMaterialTexture(i, slot);
                    }

                    ImGui::PopID();
                }

                ImGui::Unindent();
                ImGui::PopID();
            }

            ImGui::SeparatorText("placement");

            ImGui::SliderFloat("scale", &modelScale, 0.1f, 4.0f);
            ImGui::SliderFloat3("position", &modelOffset.x, -2.0f, 2.0f);
            ImGui::Checkbox("floor", &showFloor);

            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("fur"))
        {
            ImGui::SeparatorText("shape");

            int shellCount = (int)furParams.shellCount;
            if (ImGui::SliderInt("shells", &shellCount, 1, 64))
                furParams.shellCount = (uint32_t)shellCount;

            ImGui::SliderFloat("length", &furParams.length, 0.01f, 0.4f);
            ImGui::SliderFloat("density U", &furParams.densityU, 1.0f, 2000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
            ImGui::SliderFloat("density V", &furParams.densityV, 1.0f, 2000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
            ImGui::SliderFloat("thickness", &furParams.thickness, 0.05f, 2.0f);
            ImGui::SliderFloat("body", &furParams.body, 0.3f, 8.0f);
            ImGui::SliderFloat("tip sharp", &furParams.tipSharp, 0.3f, 6.0f);
            ImGui::SliderFloat("scatter", &furParams.scatter, 0.0f, 1.0f);
            ImGui::SliderFloat("min length", &furParams.minLength, 0.0f, 1.0f);
            ImGui::SliderFloat("fine density", &furParams.fineDensity, 1.0f, 32.0f, "%.0f");
            ImGui::SliderFloat("fine variation", &furParams.fineVariation, 0.0f, 1.0f);
            ImGui::SliderFloat3("comb", &furSim.comb.x, -2.0f, 2.0f);

            ImGui::SeparatorText("color");

            ImGui::ColorEdit3("root color", &furParams.rootColor.x);
            ImGui::ColorEdit3("tip color", &furParams.tipColor.x);

            ImGui::BeginDisabled(!furMapLoaded);
            ImGui::CheckboxFlags("use fur map", &furParams.flags, FurFlag_UseMap);
            ImGui::EndDisabled();
            ImGui::CheckboxFlags("multiply base texture", &furParams.flags, FurFlag_TexBlend);
            ImGui::CheckboxFlags("show mask", &furParams.flags, FurFlag_ShowMask);

            ImGui::SliderFloat("color jitter", &furParams.colorJitter, 0.0f, 1.0f);
            ImGui::SliderFloat("root darkness", &furParams.rootDarkness, 0.0f, 1.0f);

            ImGui::SeparatorText("spring");

            ImGui::SliderFloat("stiffness", &furSim.stiffness, 1.0f, 300.0f);
            ImGui::SliderFloat("damping", &furSim.damping, 0.0f, 30.0f);
            ImGui::SliderFloat("gravity", &furSim.gravity.y, -20.0f, 0.0f);
            ImGui::SliderFloat("bend curve", &furParams.bendCurve, 0.5f, 4.0f);

            if (ImGui::Button("reset fur"))
                furSim.reset = 1;

            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("light"))
        {
            ImGui::SeparatorText("shading");

            ImGui::Combo("style", &furStyle, "lit\0toon\0");

            if (furStyle == FurStyleType_Lit)
            {
                ImGui::SliderFloat("wrap", &furParams.wrap, 0.0f, 2.0f);
            }
            else
            {
                ImGui::SliderFloat("shade threshold", &furParams.shadeThreshold, -1.0f, 1.0f);
                ImGui::SliderFloat("shade softness", &furParams.shadeSoftness, 0.0f, 1.0f);
                ImGui::SliderFloat("shade jitter", &furParams.shadeJitter, 0.0f, 1.0f);
                ImGui::ColorEdit3("shade color", &furParams.shadeColor.x);
                ImGui::SliderFloat("shade strength", &furParams.shadeStrength, 0.0f, 1.0f);
                ImGui::SliderFloat("env amount", &furParams.envAmount, 0.0f, 2.0f);
                ImGui::SliderFloat("spec strength (plain)", &furParams.specStrength, 0.0f, 2.0f);
                ImGui::SliderFloat("rim strength", &furParams.rimStrength, 0.0f, 2.0f);
                ImGui::SliderFloat("rim power", &furParams.rimPower, 0.5f, 8.0f);
                ImGui::SliderFloat("back strength", &furParams.backStrength, 0.0f, 3.0f);
                ImGui::SliderFloat("back power", &furParams.backPower, 0.5f, 16.0f);
            }

            ImGui::SeparatorText("sun");

            bool sunChanged = false;
            sunChanged |= ImGui::SliderAngle("yaw", &sunYaw, -180.0f, 180.0f);
            sunChanged |= ImGui::SliderAngle("pitch", &sunPitch, 5.0f, 85.0f);
            sunChanged |= ImGui::SliderFloat("intensity", &sunIntensity, 0.0f, 4.0f);
            sunChanged |= ImGui::Checkbox("shadow", &sunShadow.enable);

            if (sunShadow.enable)
            {
                ImGui::Combo("fur cast", &furCast, "full\0body only\0none\0");
                sunChanged |= ImGui::Combo("self shadow", &selfShadow, "body only\0full\0");
            }

            if (sunChanged)
                ApplySun();

            ImGui::SeparatorText("point lights");

            for (int i = 0; i < POINT_LIGHT_COUNT; i++)
            {
                ViewerPointLight& light = pointLights[i];

                ImGui::PushID(i);
                ImGui::Checkbox(POINT_LIGHT_LABELS[i], &light.enable);

                if (light.enable)
                {
                    ImGui::SliderAngle("yaw", &light.yaw, -180.0f, 180.0f);
                    ImGui::SliderAngle("pitch", &light.pitch, -85.0f, 85.0f);
                    ImGui::SliderFloat("distance", &light.distance, 0.2f, 5.0f);
                    ImGui::ColorEdit3("color", &light.color.x);
                    ImGui::SliderFloat("intensity", &light.intensity, 0.0f, 8.0f);
                    ImGui::SliderFloat("radius", &light.radius, 0.5f, 10.0f);
                }

                ImGui::PopID();
            }

            ImGui::Checkbox("light markers", &showLightMarkers);

            ImGui::SeparatorText("environment");

            ImGui::BeginDisabled(envBakeProcess != nullptr);

            if (ImGui::Button("environment...") && AskOpenPath(ENV_FILTER, picked))
                statusText = StartEnvBake(picked) ? "baking environment..." : "environment bake could not start (HakkoIBLBake.exe missing?)";

            ImGui::EndDisabled();

            ImGui::SameLine();
            ImGui::TextUnformatted(envBakeProcess != nullptr ? "baking..." : envLabel.c_str());

            if (ImGui::Checkbox("dark background", &darkBackground))
                ApplyBackground();

            if (ImGui::SliderFloat("env intensity", &envIntensity, 0.0f, 4.0f))
                SetLayerEnvIntensity(envIntensity);

            if (ImGui::SliderFloat("exposure", &tonemapSet.exposureEV, -4.0f, 4.0f))
                SendRTB(tonemapSet);

            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("view"))
        {
            ImGui::SeparatorText("camera");

            ImGui::SliderFloat("distance", &camDistance, 0.3f, 10.0f);

            if (ImGui::Button("reset camera"))
                ResetCamera();

            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("left drag = orbit / right drag = pan / wheel = zoom / F = reset");

            if (ImGui::Checkbox("SSAO", &ssaoSet.enable))
            {
                aoBlurSet.enable = ssaoSet.enable;
                SendRTB(ssaoSet);
                SendRTB(aoBlurSet);
            }

            ImGui::SeparatorText("test motion");

            ImGui::Combo("type", &furMotion, "none\0orbit\0bob\0spin\0shake\0");
            ImGui::SliderFloat("speed", &motionSpeed, 0.0f, 3.0f);

            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    ImGui::End();
#endif

    if (materialDirty)
        ApplyMaterials();

    if (resourceCommand != 0)
    {
        RTB_UpdateResources res = {};
        res.command = resourceCommand;

        SendRTB(res);

        resourceCommand = 0;
    }

    if (furMotion != FurMotionType_None)
        motionTime += dt * motionSpeed;



    // 이전 프레임 데이터는 서비스에서 직접 비워요 (선택)
    #pragma region ClearPrevRequest

    ClearOpaqueDrawRequests();
    ClearTranslucentDrawRequests();
    ClearScreenDrawRequests();
    ClearShadowDrawRequests();
    ClearDebugDrawRequests();

    for (int i = 0; i < POINT_LIGHT_COUNT; i++)
    {
        if (showLightMarkers && pointLights[i].enable)
            SendRTB(MakeDebugBoxRequest(pointLightMarkerIds[i], pointLightColorIds[i]));
    }

    #pragma endregion



    // 데이터는 마음대로 접근 가능, 저장해놓은 위치에 값 업데이트 (아이디 그대로 유지)
    #pragma region SetData

    furData.worldMat = DirectX::XMMatrixTranspose(MakeFurWorld());
    furData.shadowPreset = UseBodyShadow() ? BODY_SHADOW_PRESET_SLOT : 0;
    UpdateDataBox(furDataId, furData);

    ApplyPointLights();

    furSim.length = furParams.length;
    furSim.dt = dt < 1.0f / 30.0f ? dt : 1.0f / 30.0f;
    UpdateDataBox(furSimId, furSim);

    UpdateDataBox(furParamsId, furParams);

    DtB_Fur furParamsNoMap = furParams;
    furParamsNoMap.flags &= ~(uint32_t)FurFlag_UseMap;
    UpdateDataBox(furParamsNoMapId, furParamsNoMap);

    furSim.reset = 0;

    SendCamera();

    #pragma endregion



    // 렌더러에게 이거 가지고 그려줘 요청해요
    #pragma region DrawRequest

    floorDrawReq.drawProp = GetDrawPropId("FloorDraw");
    floorDrawReq.texProp = GetTexPropId("FloorMat");
    floorDrawReq.meshId = GetMeshId(L"res/Box2.obj");

    if (showFloor)
        SendRTB(floorDrawReq);

    SetFurCompute(furMesh, 0, furDataId, furSimId, furBoneId);

    FurDraw furDraw;
    furDraw.generalId = furDataId;
    furDraw.shellCount = furParams.shellCount;
    furDraw.style = (FurStyleType)furStyle;

    for (uint16_t s = 0; s < modelSubMeshCount; s++)
    {
        const size_t materialIdx = subMeshMaterialList[s];
        const int type = materialList[materialIdx].type;

        if (type == ViewerMaterialType_Hidden)
            continue;

        const TexPropID materialTexProp = GetTexPropId(MaterialTexPropName(materialIdx));

        if (type == ViewerMaterialType_Fur)
        {
            furDraw.subMeshId = s;
            furDraw.texProp = materialTexProp;
            furDraw.furId = materialList[materialIdx].texPath[ViewerTexSlot_FurMap].empty() ? furParamsNoMapId : furParamsId;

            SendFurDraw(furMesh, furDraw);

            FurDraw bodyDraw = furDraw;
            bodyDraw.shellCount = 0;

            if (sunShadow.enable && furCast != FurCastType_None)
                SendFurShadow(furMesh, furCast == FurCastType_Full ? furDraw : bodyDraw, LayerList[0].actionGlobalSDWs[sunShadow.cascade]);

            if (UseBodyShadow())
                SendFurShadow(furMesh, bodyDraw, LayerList[0].actionLocalSDWs[BODY_SHADOW_TILE]);

            continue;
        }

        RTB_DrawOPQ plainDraw = {};
        plainDraw.drawProp = RESERVED_DRAWPROP_OPAQUE_ID;
        plainDraw.texProp = materialTexProp;
        plainDraw.meshId = GetMeshId(furMesh.name);
        plainDraw.subMeshId = s;
        plainDraw.generalId = furDataId;

        if (furStyle == FurStyleType_Toon)
            SendPlainToonDraw(plainDraw, furParamsId);
        else
            SendRTB(plainDraw);

        if (sunShadow.enable)
        {
            RTB_DrawRequest plainShadow = MakeDrawRequest(MakeShadowRequest(plainDraw));

            SendRTB(plainShadow, LayerList[0].actionGlobalSDWs[sunShadow.cascade]);

            if (UseBodyShadow())
                SendRTB(plainShadow, LayerList[0].actionLocalSDWs[BODY_SHADOW_TILE]);
        }
    }

    #pragma endregion
}

void GameService::OnRender()
{
}


void GameService::OnResize(int width, int height)
{
    if (width == 0 || height == 0)
        return;

    Layer_Viewport viewport = {0, 0, (float)width, (float)height};

    SetLayerViewport(viewport);

    projM = DirectX::XMMatrixPerspectiveFovLH(CAM_FOV, (float)width / (float)height, 0.05f, 200.0f);
    camViewHeight = (float)height;
}


void GameService::OnMouseMove(int x, int y)
{
    if (camDrag && mouseValid)
    {
        camYaw -= (float)(x - mouseX) * 0.01f;
        camPitch += (float)(y - mouseY) * 0.01f;

        if (camPitch < -1.4f)
            camPitch = -1.4f;
        if (camPitch > 1.4f)
            camPitch = 1.4f;
    }

    if (camPanDrag && mouseValid)
    {
        const float perPixel = camDistance * 2.0f * tanf(CAM_FOV * 0.5f) / camViewHeight;
        const float moveRight = -(float)(x - mouseX) * perPixel;
        const float moveUp = (float)(y - mouseY) * perPixel;

        const float sy = sinf(camYaw);
        const float cy = cosf(camYaw);
        const float sp = sinf(camPitch);
        const float cp = cosf(camPitch);

        camPan.x += cy * moveRight - sp * sy * moveUp;
        camPan.y += cp * moveUp;
        camPan.z += sy * moveRight + sp * cy * moveUp;
    }

    mouseX = x;
    mouseY = y;
    mouseValid = true;
}

void GameService::OnMouseWheel(int delta)
{
    camDistance *= delta > 0 ? 0.9f : 1.1f;

    if (camDistance < 0.3f)
        camDistance = 0.3f;
    if (camDistance > 10.0f)
        camDistance = 10.0f;
}

void GameService::OnKeyDown(int keyCode)
{
    if (keyCode == (int)KeyCode::Mouse0)
    {
        camDrag = true;
        mouseValid = false;
    }
    else if (keyCode == (int)KeyCode::Mouse1)
    {
        camPanDrag = true;
        mouseValid = false;
    }
    else if (keyCode == (int)KeyCode::F)
        ResetCamera();
}

void GameService::OnKeyUp(int keyCode)
{
    if (keyCode == (int)KeyCode::Mouse0)
        camDrag = false;
    else if (keyCode == (int)KeyCode::Mouse1)
        camPanDrag = false;
}

}
