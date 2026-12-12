#include "DataHub_Interface.h"

#include <utility>
#include <string>
#include <cstring>
#include <cmath>


namespace Hakko::DataHub
{

    #pragma region Interface

    template <>
    void DataHub::SendRTB<DataHub::RTB_UpdateResources>(const RTB_UpdateResources& RTB, uint8_t layer)
    {
        flag_updateResources |= RTB.command;
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_ReadbackTexture>(const RTB_ReadbackTexture& RTB, uint8_t layer)
    {
        if (RTB.texId >= textureIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB(Readback): 텍스처 id 범위 밖 (요청 버림)");
            return;
        }

        ReadbackRequestList.push_back(RTB);
    }

    #pragma region SetLayerOption

    void SetLayerBackground(TexID texId, float rotationY, uint8_t layer)
    {
        if (layer >= LayerList.size() || texId >= textureIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerBackground: 레이어 / 텍스처 id 범위 밖 (무시됨)");
            return;
        }

        LayerList[layer].backGround.bgTexId = texId;
        LayerList[layer].condition.global_EnvRotation.z = sinf(rotationY);
        LayerList[layer].condition.global_EnvRotation.w = cosf(rotationY);
    }

    void SetLayerBackgroundColor(float r, float g, float b, float a, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerBackgroundColor: 레이어 범위 밖 (무시됨)");
            return;
        }

        float* color = LayerList[layer].backGround.color;
        color[0] = r;   color[1] = g;   color[2] = b;   color[3] = a;
    }

    void SetLayerIBL(const Layer_IBL& ibl, uint8_t layer)
    {
        if (layer >= LayerList.size() || ibl.specularTexId >= textureIdLUT.size() || ibl.diffuseTexId >= textureIdLUT.size() || ibl.brdfLutTexId >= textureIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerIBL: 레이어 / 텍스처 id 범위 밖 (무시됨)");
            return;
        }

        LayerList[layer].ibl = ibl;
    }

    void SetLayerEnv(float intensity, float rotationY, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerEnv: 레이어 범위 밖 (무시됨)");
            return;
        }

        LayerList[layer].condition.global_EnvIntensity = intensity;
        LayerList[layer].condition.global_EnvRotation.x = sinf(rotationY);
        LayerList[layer].condition.global_EnvRotation.y = cosf(rotationY);
    }

    void SetLayerEnvIntensity(float intensity, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerEnvIntensity: 레이어 범위 밖 (무시됨)");
            return;
        }

        LayerList[layer].condition.global_EnvIntensity = intensity;
    }

    void SetLayerVolume(TexID texId, uint8_t layer)
    {
        if (layer >= LayerList.size() || texId >= textureIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerVolume: 레이어 / 텍스처 id 범위 밖 (무시됨)");
            return;
        }

        LayerList[layer].volumeTexId = texId;
    }

    void SetLayerViewport(const Layer_Viewport& viewport, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerViewport: 레이어 범위 밖 (무시됨)");
            return;
        }

        LayerList[layer].viewport = viewport;
    }

    ViewTarget CreateViewTarget(const wchar_t* name, uint32_t width, uint32_t height)
    {
        ViewTarget target;

        if (name == nullptr || width == 0 || height == 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] CreateViewTarget: 이름 / 크기가 잘못됨");
            return target;
        }

        Texture tex = {};
        tex.data.format = TextureReadFormat::RGBA8_SRGB;
        tex.data.textureType = TextureType_2D;
        tex.data.width = width;
        tex.data.height = height;
        tex.usage = TextureUsage_RT;

        if (CreateTexture(name, std::move(tex)) == 0)
            return target;

        target.name = name;
        target.width = width;
        target.height = height;

        return target;
    }

    void SetLayerCompositeTarget(const ViewTarget& target, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerCompositeTarget: 레이어 범위 밖 (무시됨)");
            return;
        }

        if (target.name.empty())
        {
            LayerList[layer].compositeTexId = 0;
            return;
        }

        const TexID texId = GetTexId(target.name);
        if (texId == 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerCompositeTarget: 타깃 텍스처가 없음 (무시됨)");
            return;
        }

        LayerList[layer].compositeTexId = texId;
    }

    void SetLayerPipelineType(Layer_PipelineType type, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerPipelineType: 레이어 범위 밖 (무시됨)");
            return;
        }

        LayerList[layer].pipelineType = type;

        if (type == Layer_PipelineType_Deferred && LayerList[layer].actionLighting.drawProp == 0)
            LayerList[layer].actionLighting.drawProp = RESERVED_DRAWPROP_DEFERRED_LIGHTING_ID;
    }

    void SetLayerEarlyZ(bool enable, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLayerEarlyZ: 레이어 범위 밖 (무시됨)");
            return;
        }

        LayerList[layer].actionEarlyZ.output.useDS = enable;
    }

    #pragma endregion


    #pragma region SetLayerData

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetCondition>(const RTB_SetCondition& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        LayerList[layer].condition = RTB.condition;
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetCamera>(const RTB_SetCamera& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        RenderCondition& condition = LayerList[layer].condition;
        condition.camera_View = RTB.view;
        condition.camera_Proj = RTB.proj;
        condition.camera_ViewProj = RTB.viewProj;
        condition.camera_EyePos = RTB.eyePos;
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetGlobalLight>(const RTB_SetGlobalLight& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        RenderCondition& condition = LayerList[layer].condition;
        condition.global_LightAmbient = RTB.ambient;
        condition.global_LightColor = RTB.color;
        condition.global_LightDirection = RTB.direction;
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetTime>(const RTB_SetTime& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        LayerList[layer].condition.global_TotalTime = RTB.totalTime;
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetLight>(const RTB_SetLight& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.slot >= RENDER_LIGHT_MAX || RTB.light >= RenderLightList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLight: 슬롯 / 조명 id 범위 밖");
            return;
        }

        LayerList[layer].lights[RTB.slot] = RTB.light;
    }

    static DirectX::XMFLOAT3 TemperatureToRGB(float kelvin)
    {
        float t = kelvin;

        if (t < 1000.0f)
            t = 1000.0f;

        if (t > 15000.0f)
            t = 15000.0f;

        const float u = (0.860117757f + 1.54118254e-4f * t + 1.28641212e-7f * t * t) / (1.0f + 8.42420235e-4f * t + 7.08145163e-7f * t * t);
        const float v = (0.317398726f + 4.22806245e-5f * t + 4.20481691e-8f * t * t) / (1.0f - 2.89741816e-5f * t + 1.61456053e-7f * t * t);

        const float d = 2.0f * u - 8.0f * v + 4.0f;
        const float x = 3.0f * u / d;
        const float y = 2.0f * v / d;

        const float X = x / y;
        const float Z = (1.0f - x - y) / y;

        DirectX::XMFLOAT3 rgb;
        rgb.x = 3.2404542f * X - 1.5371385f - 0.4985314f * Z;
        rgb.y = -0.9692660f * X + 1.8760108f + 0.0415560f * Z;
        rgb.z = 0.0556434f * X - 0.2040259f + 1.0572252f * Z;

        if (rgb.x < 0.0f)
            rgb.x = 0.0f;

        if (rgb.y < 0.0f)
            rgb.y = 0.0f;

        if (rgb.z < 0.0f)
            rgb.z = 0.0f;

        return rgb;
    }

    DataBox_RenderLight MakeLight(const LightDesc& desc)
    {
        const float pi = 3.14159265f;
        const float degToRad = pi / 180.0f;

        DataBox_RenderLight light = DataBox_RenderLight();

        light.type = desc.type;
        light.falloffType = desc.inverseSquared ? 1 : 0;
        light.position = desc.position;
        light.range = desc.attenuationRadius;
        light.direction = desc.direction;
        light.spotAngle = desc.outerConeAngle * 2.0f * degToRad;
        light.spotInnerAngle = desc.innerConeAngle * 2.0f * degToRad;
        light.falloff = desc.falloffExponent;
        light.specularScale = desc.specularScale;
        light.volumetricScale = desc.volumetricScale;
        light.sourceRadius = desc.sourceRadius;
        light.sourceLength = desc.sourceLength;

        float scale = desc.intensity;

        if (desc.unit != LightUnit_Unitless && desc.inverseSquared && (desc.type == 2 || desc.type == 3))
        {
            float candela = desc.intensity;

            if (desc.unit == LightUnit_Lumen)
            {
                float solidAngle = 4.0f * pi;

                if (desc.type == 3)
                    solidAngle = 2.0f * pi * (1.0f - cosf(desc.outerConeAngle * degToRad));

                if (solidAngle < 1e-4f)
                    solidAngle = 1e-4f;

                candela = desc.intensity / solidAngle;
            }
            else if (desc.unit == LightUnit_EV)
                candela = powf(2.0f, desc.intensity - 3.0f);

            scale = candela * desc.unitsPerMeter * desc.unitsPerMeter / pi;
        }

        DirectX::XMFLOAT3 color = desc.color;

        if (desc.useTemperature)
        {
            const DirectX::XMFLOAT3 tint = ColorFromTemperature(desc.temperature);

            color.x *= tint.x;
            color.y *= tint.y;
            color.z *= tint.z;
        }

        light.color.x = color.x * scale;
        light.color.y = color.y * scale;
        light.color.z = color.z * scale;

        return light;
    }

    DirectX::XMFLOAT3 ColorFromTemperature(float kelvin)
    {
        const DirectX::XMFLOAT3 rgb = TemperatureToRGB(kelvin);
        const DirectX::XMFLOAT3 white = TemperatureToRGB(6500.0f);

        DirectX::XMFLOAT3 color;
        color.x = rgb.x / white.x;
        color.y = rgb.y / white.y;
        color.z = rgb.z / white.z;

        return color;
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetShadowPreset>(const RTB_SetShadowPreset& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.slot >= RENDER_SHADOW_PRESET_MAX || RTB.shadowPreset >= RenderShadowPresetList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetShadowPreset: 슬롯 / 프리셋 id 범위 밖");
            return;
        }

        LayerList[layer].shadowPresets[RTB.slot] = RTB.shadowPreset;
    }

    #pragma endregion


    #pragma region SetActionData

    static void ResetEditAction(RTB_ActionEdit& action)
    {
        const DataBoxTID keptTypeId = action.actionDataBoxTypeId;
        const DataBoxID keptId = action.actionDataBoxId;

        action = RTB_ActionEdit();
        action.actionDataBoxTypeId = keptTypeId;
        action.actionDataBoxId = keptId;
    }

    static void ResetComputeAction(RTB_ActionCompute& action)
    {
        const DataBoxTID keptTypeId = action.actionDataBoxTypeId;
        const DataBoxID keptId = action.actionDataBoxId;

        action = RTB_ActionCompute();
        action.actionDataBoxTypeId = keptTypeId;
        action.actionDataBoxId = keptId;
    }

    static void ResetPPAction(RTB_ActionEdit& action)
    {
        ResetEditAction(action);
        action.inputs[0].DSInputType = Action_Input_OrderOnly;
        action.output.useRT[0] = true;
    }

    static void SetEditActionData(RTB_ActionEdit& action, DrawPropID drawProp, const DtB_EditCustom& data)
    {
        action.drawProp = drawProp;

        if (action.actionDataBoxId == 0)
            action.actionDataBoxId = AddDataBox(data);
        else
            UpdateDataBox(action.actionDataBoxId, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetTonemap>(const RTB_SetTonemap& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.ppSlot >= RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetTonemap: PP 칸 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionPPs[RTB.ppSlot];
        if (!RTB.enable)
        {
            ResetPPAction(action);
            return;
        }

        const float balanceR = 1.0f + RTB.temperature * 0.2f + RTB.tint * 0.1f;
        const float balanceG = 1.0f - RTB.tint * 0.2f;
        const float balanceB = 1.0f - RTB.temperature * 0.2f + RTB.tint * 0.1f;
        const float balanceLuma = balanceR * 0.2126f + balanceG * 0.7152f + balanceB * 0.0722f;

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.exposureEV;
        data.values[1] = (float)RTB.mode;
        data.values[2] = RTB.gainR * balanceR / balanceLuma;
        data.values[3] = RTB.gainG * balanceG / balanceLuma;
        data.values[4] = RTB.gainB * balanceB / balanceLuma;
        data.values[5] = RTB.contrast;
        data.values[6] = RTB.saturation;
        data.values[7] = RTB.gamma;
        data.values[8] = RTB.vibrance;
        data.values[9] = RTB.shadows.x;
        data.values[10] = RTB.shadows.y;
        data.values[11] = RTB.shadows.z;
        data.values[12] = RTB.midtones.x;
        data.values[13] = RTB.midtones.y;
        data.values[14] = RTB.midtones.z;
        data.values[15] = RTB.highlights.x;
        data.values[16] = RTB.highlights.y;
        data.values[17] = RTB.highlights.z;

        SetEditActionData(action, RESERVED_DRAWPROP_TONEMAP_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetFXAA>(const RTB_SetFXAA& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.ppSlot >= RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetFXAA: PP 칸 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionPPs[RTB.ppSlot];
        if (!RTB.enable)
        {
            ResetPPAction(action);
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.edgeThresholdScale;
        data.values[1] = RTB.spanMaxScale;

        SetEditActionData(action, RESERVED_DRAWPROP_FXAA_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetFXAAQuality>(const RTB_SetFXAAQuality& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.ppSlot >= RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetFXAAQuality: PP 칸 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionPPs[RTB.ppSlot];
        if (!RTB.enable)
        {
            ResetPPAction(action);
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.edgeThresholdScale;
        data.values[1] = RTB.subPixel;

        SetEditActionData(action, RESERVED_DRAWPROP_FXAA_QUALITY_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetSharpen>(const RTB_SetSharpen& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.ppSlot >= RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetSharpen: PP 칸 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionPPs[RTB.ppSlot];
        if (!RTB.enable)
        {
            ResetPPAction(action);
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.sharpness;

        SetEditActionData(action, RESERVED_DRAWPROP_SHARPEN_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetDoF>(const RTB_SetDoF& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.ppSlot >= RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetDoF: PP 칸 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionPPs[RTB.ppSlot];
        if (!RTB.enable)
        {
            ResetPPAction(action);
            return;
        }

        action.inputs[0].DSInputType = Action_InputType_Convert;

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.maxBlur;
        data.values[1] = RTB.focusDistance;
        data.values[2] = RTB.focusRange;
        data.values[3] = RTB.nearRange;
        data.values[4] = RTB.farRange;

        SetEditActionData(action, RESERVED_DRAWPROP_DOF_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetGodray>(const RTB_SetGodray& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.ppSlot >= RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetGodray: PP 칸 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionPPs[RTB.ppSlot];
        if (!RTB.enable)
        {
            ResetPPAction(action);
            return;
        }

        action.inputs[0].DSInputType = Action_InputType_Convert;

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.intensity;
        data.values[1] = RTB.length;
        data.values[2] = RTB.decay;
        data.values[3] = RTB.threshold;
        data.values[4] = RTB.sunSize;
        data.values[5] = RTB.sourceRadius;

        SetEditActionData(action, RESERVED_DRAWPROP_GODRAY_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetRadialBlur>(const RTB_SetRadialBlur& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.ppSlot >= RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetRadialBlur: PP 칸 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionPPs[RTB.ppSlot];
        if (!RTB.enable)
        {
            ResetPPAction(action);
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.zoom;
        data.values[1] = RTB.spin;
        data.values[2] = RTB.clearRadius;
        data.values[3] = RTB.clearFade;
        data.values[4] = RTB.center.x;
        data.values[5] = RTB.center.y;

        SetEditActionData(action, RESERVED_DRAWPROP_RADIAL_BLUR_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetGlitch>(const RTB_SetGlitch& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.ppSlot >= RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetGlitch: PP 칸 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionPPs[RTB.ppSlot];
        if (!RTB.enable)
        {
            ResetPPAction(action);
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.blockShift;
        data.values[1] = RTB.blockHeight;
        data.values[2] = RTB.wave;
        data.values[3] = RTB.waveScale;
        data.values[4] = RTB.colorSplit;
        data.values[5] = RTB.scanline;
        data.values[6] = RTB.rate;
        data.values[7] = RTB.chance;

        SetEditActionData(action, RESERVED_DRAWPROP_GLITCH_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetLens>(const RTB_SetLens& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.ppSlot >= RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetLens: PP 칸 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionPPs[RTB.ppSlot];
        if (!RTB.enable)
        {
            ResetPPAction(action);
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.distortion;
        data.values[1] = RTB.chromaStrength;
        data.values[2] = RTB.chromaEdge;
        data.values[3] = RTB.center.x;
        data.values[4] = RTB.center.y;

        SetEditActionData(action, RESERVED_DRAWPROP_LENS_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetFinish>(const RTB_SetFinish& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.ppSlot >= RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetFinish: PP 칸 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionPPs[RTB.ppSlot];
        if (!RTB.enable)
        {
            ResetPPAction(action);
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.vignetteIntensity;
        data.values[1] = RTB.vignetteRadius;
        data.values[2] = RTB.vignetteSoftness;
        data.values[3] = RTB.vignetteRound;
        data.values[4] = RTB.fadeColor.x;
        data.values[5] = RTB.fadeColor.y;
        data.values[6] = RTB.fadeColor.z;
        data.values[7] = RTB.fadeAmount;
        data.values[8] = RTB.grainIntensity;
        data.values[9] = RTB.grainSize;
        data.values[10] = RTB.grainFps;
        data.values[11] = RTB.ditherBits;

        SetEditActionData(action, RESERVED_DRAWPROP_FINISH_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetSSAO>(const RTB_SetSSAO& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionAO;
        if (!RTB.enable)
        {
            ResetEditAction(action);
            action.output.useRT[RENDER_BUILTIN_AO_SLOT] = true;
            action.output.useDS = true;
            action.output.depthOpt = Action_Output_DepthOption_ForceDepthRead;
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.radiusScale;
        data.values[1] = RTB.intensity;
        data.values[2] = RTB.biasScale;

        SetEditActionData(action, RESERVED_DRAWPROP_SSAO_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetAOBlur>(const RTB_SetAOBlur& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionAOBlur;
        if (!RTB.enable)
        {
            ResetEditAction(action);
            action.output.useRT[RENDER_BUILTIN_AO_SLOT] = true;
            action.output.useDS = true;
            action.output.depthOpt = Action_Output_DepthOption_ForceDepthRead;
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.depthThresholdScale;

        SetEditActionData(action, RESERVED_DRAWPROP_AOBLUR_ID, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetFog>(const RTB_SetFog& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        RTB_ActionEdit& action = LayerList[layer].actionFog;
        RenderCondition& condition = LayerList[layer].condition;

        if (!RTB.enable)
        {
            ResetEditAction(action);
            action.inputs[0].RTInputType.fill(Action_InputType_NoConvert);
            action.inputs[0].RTInputType[RENDER_BUILTIN_AO_SLOT] = Action_Input_OrderOnly;
            action.inputs[0].DSInputType = Action_InputType_Convert;
            action.output.useRT[0] = true;
            action.output.useDS = true;
            action.output.depthOpt = Action_Output_DepthOption_ForceDepthRead;
            condition.fog_Density = 0.0f;
            return;
        }

        condition.fog_Color = RTB.color;
        condition.fog_Density = RTB.density;
        condition.fog_HeightFalloff = RTB.heightFalloff;
        condition.fog_BaseHeight = RTB.baseHeight;
        condition.fog_StartDistance = RTB.startDistance;
        condition.fog_CutoffDistance = RTB.cutoffDistance;
        condition.fog_InscatterColor = RTB.inscatterColor;
        condition.fog_InscatterExponent = RTB.inscatterExponent;
        condition.fog_InscatterStartDistance = RTB.inscatterStartDistance;
        condition.fog_MaxOpacity = RTB.maxOpacity;

        action.drawProp = RESERVED_DRAWPROP_FOG_ID;
    }

    VolumeFog CreateVolumeFog(const wchar_t* name, uint32_t width, uint32_t height, uint32_t depth)
    {
        VolumeFog volume;

        if (name == nullptr || width == 0 || height == 0 || depth == 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] CreateVolumeFog: 이름 / 격자 크기가 잘못됨");
            return volume;
        }

        for (uint32_t i = 0; i < 2; i++)
        {
            const std::wstring texName = std::wstring(name) + std::to_wstring(i);

            Texture tex = {};
            tex.data.format = TextureReadFormat::RGBA16_Float;
            tex.data.textureType = TextureType_3D;
            tex.data.width = width;
            tex.data.height = height;
            tex.data.depth = depth;
            tex.usage = TextureUsage_Compute;

            if (CreateTexture(texName.c_str(), std::move(tex)) == 0)
            {
                Internal::PushHubReport(HubReport_Contract, L"[Hub] CreateVolumeFog: 텍스처 생성 실패");
                return volume;
            }
        }

        volume.name = name;
        volume.width = width;
        volume.height = height;
        volume.depth = depth;

        return volume;
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetVolumeFog>(const RTB_SetVolumeFog& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        RTB_ActionCompute& lightAction = LayerList[layer].actionFogComputes[0];
        RTB_ActionCompute& integrateAction = LayerList[layer].actionFogComputes[1];
        RenderCondition& condition = LayerList[layer].condition;

        if (!RTB.enable)
        {
            ResetComputeAction(lightAction);
            ResetComputeAction(integrateAction);
            LayerList[layer].volumeTexId = 0;
            condition.fog_VolumeDistance = 0.0f;
            return;
        }

        const TexID scatterTexId = GetTexId(std::wstring(RTB.volume.name) + L"0");
        const TexID resultTexId = GetTexId(std::wstring(RTB.volume.name) + L"1");

        if (scatterTexId == 0 || resultTexId == 0 || RTB.volume.width == 0 || RTB.volume.height == 0 || RTB.volume.depth == 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetVolumeFog: 격자 텍스처 / 크기가 비어 있음 (무시됨)");
            return;
        }

        RTB_SetFog fog;
        fog.color = RTB.color;
        fog.density = RTB.density;
        fog.heightFalloff = RTB.heightFalloff;
        fog.baseHeight = RTB.baseHeight;
        fog.startDistance = RTB.startDistance;
        fog.cutoffDistance = RTB.cutoffDistance;
        fog.maxOpacity = RTB.maxOpacity;
        fog.inscatterColor = RTB.inscatterColor;
        fog.inscatterExponent = RTB.inscatterExponent;
        fog.inscatterStartDistance = RTB.inscatterStartDistance;

        SendRTB(fog, layer);

        condition.fog_VolumeDistance = RTB.volumeDistance;
        condition.fog_VolumeIntensity = RTB.volumeIntensity;
        condition.fog_VolumeAnisotropy = RTB.volumeAnisotropy;
        condition.fog_VolumeAlbedo = RTB.volumeAlbedo;

        const TexID globalShadowTexId = LayerList[layer].globalShadowTexId != 0 ? LayerList[layer].globalShadowTexId : (TexID)RESERVED_TEX_NONE_SHADOW_ID;
        const TexID localShadowTexId = LayerList[layer].localShadowTexId != 0 ? LayerList[layer].localShadowTexId : (TexID)RESERVED_TEX_NONE_SHADOW_ID;

        lightAction.csId = RESERVED_SHADER_FOG_LIGHT_CS_ID;
        lightAction.dispatchX = (RTB.volume.width + 7) / 8;
        lightAction.dispatchY = (RTB.volume.height + 7) / 8;
        lightAction.dispatchZ = (RTB.volume.depth + 7) / 8;
        lightAction.reads.fill({});
        lightAction.writes.fill({});
        lightAction.reads[0] = ActionCompute_Binding{ActionCompute_Binding_Type_Texture, globalShadowTexId};
        lightAction.reads[1] = ActionCompute_Binding{ActionCompute_Binding_Type_Texture, localShadowTexId};
        lightAction.writes[0] = ActionCompute_Binding{ActionCompute_Binding_Type_Texture, scatterTexId};

        integrateAction.csId = RESERVED_SHADER_FOG_INTEGRATE_CS_ID;
        integrateAction.dispatchX = (RTB.volume.width + 7) / 8;
        integrateAction.dispatchY = (RTB.volume.height + 7) / 8;
        integrateAction.dispatchZ = 1;
        integrateAction.reads.fill({});
        integrateAction.writes.fill({});
        integrateAction.reads[0] = ActionCompute_Binding{ActionCompute_Binding_Type_Texture, scatterTexId};
        integrateAction.writes[0] = ActionCompute_Binding{ActionCompute_Binding_Type_Texture, resultTexId};

        LayerList[layer].volumeTexId = resultTexId;
    }

    BloomChain CreateBloomChain(const char* name, uint32_t width, uint32_t height, uint32_t levels)
    {
        BloomChain chain;

        if (name == nullptr || width == 0 || height == 0 || levels == 0 || levels > RENDER_BLOOM_LEVEL_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] CreateBloomChain: 이름 / 크기 / 단계 수가 잘못됨");
            return chain;
        }

        for (uint32_t i = 0; i < levels; i++)
        {
            const std::string propName = std::string(name) + std::to_string(i);
            const std::wstring texName(propName.begin(), propName.end());

            uint32_t w = width >> (i + 1);
            uint32_t h = height >> (i + 1);
            if (w == 0)
                w = 1;
            if (h == 0)
                h = 1;

            Texture tex = {};
            tex.data.format = TextureReadFormat::RGBA16_Float;
            tex.data.textureType = TextureType_2D;
            tex.data.width = w;
            tex.data.height = h;
            tex.usage = TextureUsage_RT;

            const TexID texId = CreateTexture(texName.c_str(), std::move(tex));

            TexProp prop = {};
            prop.texId[0] = texId;

            const TexPropID texPropId = CreateTexProp(propName.c_str(), prop);

            if (texId == 0 || texPropId == 0)
            {
                Internal::PushHubReport(HubReport_Contract, L"[Hub] CreateBloomChain: 텍스처 / texProp 생성 실패");
                return BloomChain();
            }
        }

        chain.name = name;
        chain.levels = levels;
        chain.width = width;
        chain.height = height;

        return chain;
    }

    static void SetBloomNode(RTB_ActionEdit& action, DrawPropID drawProp, TexPropID readProp, const BloomChain& chain, uint32_t target, TexID targetTex, bool additive)
    {
        action.drawProp = drawProp;
        action.texProp = readProp;
        action.output.blendOpt[0] = additive ? Action_Output_BlendOption_ForceAddtive : Action_Output_BlendOption_ByBlendType;

        if (target >= chain.levels)
        {
            action.output.RTTex[0] = 0;
            action.viewport = Action_Viewport{};
            return;
        }

        uint32_t w = chain.width >> (target + 1);
        uint32_t h = chain.height >> (target + 1);
        if (w == 0)
            w = 1;
        if (h == 0)
            h = 1;

        action.output.RTTex[0] = targetTex;
        action.viewport = Action_Viewport{0.0f, 0.0f, (float)w, (float)h};
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetBloom>(const RTB_SetBloom& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        const uint32_t levels = RTB.chain.levels;
        const uint32_t first = RTB.ppSlot;

        if (levels == 0 || levels > RENDER_BLOOM_LEVEL_MAX || first + levels * 2 > RENDER_BUILTIN_PP_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetBloom: 블룸 세트가 비었거나 PP 칸을 넘음 (무시됨)");
            return;
        }

        auto& pps = LayerList[layer].actionPPs;
        const uint32_t last = first + levels * 2 - 1;

        if (!RTB.enable)
        {
            for (uint32_t i = first; i <= last; i++)
                ResetPPAction(pps[i]);
            return;
        }

        TexID texIds[RENDER_BLOOM_LEVEL_MAX] = {0};
        TexPropID texPropIds[RENDER_BLOOM_LEVEL_MAX] = {0};

        for (uint32_t i = 0; i < levels; i++)
        {
            const std::string propName = std::string(RTB.chain.name) + std::to_string(i);
            const std::wstring texName(propName.begin(), propName.end());

            texIds[i] = GetTexId(texName);
            texPropIds[i] = GetTexPropId(propName);

            if (texIds[i] == 0 || texPropIds[i] == 0)
            {
                Internal::PushHubReport(HubReport_Contract, L"[Hub] SetBloom: 블룸 세트의 텍스처 / texProp 이 없음 (무시됨)");
                return;
            }
        }

        DtB_EditCustom prefilterData = DtB_EditCustom();
        prefilterData.values[0] = RTB.thresholdScale;
        prefilterData.values[1] = RTB.kneeScale;

        DtB_EditCustom upData = DtB_EditCustom();
        upData.values[0] = RTB.radiusScale;

        DtB_EditCustom combineData = DtB_EditCustom();
        combineData.values[0] = RTB.intensity;
        combineData.values[1] = RTB.radiusScale;

        SetBloomNode(pps[first], RESERVED_DRAWPROP_BLOOM_PREFILTER_ID, 0, RTB.chain, 0, texIds[0], false);
        SetEditActionData(pps[first], RESERVED_DRAWPROP_BLOOM_PREFILTER_ID, prefilterData);

        for (uint32_t i = 1; i < levels; i++)
            SetBloomNode(pps[first + i], RESERVED_DRAWPROP_BLOOM_DOWN_ID, texPropIds[i - 1], RTB.chain, i, texIds[i], false);

        for (uint32_t i = levels - 1; i >= 1; i--)
        {
            RTB_ActionEdit& up = pps[first + levels + (levels - 1 - i)];
            SetBloomNode(up, RESERVED_DRAWPROP_BLOOM_UP_ID, texPropIds[i], RTB.chain, i - 1, texIds[i - 1], true);
            SetEditActionData(up, RESERVED_DRAWPROP_BLOOM_UP_ID, upData);
        }

        SetBloomNode(pps[last], RESERVED_DRAWPROP_BLOOM_COMBINE_ID, texPropIds[0], RTB.chain, levels, 0, false);
        SetEditActionData(pps[last], RESERVED_DRAWPROP_BLOOM_COMBINE_ID, combineData);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetDebugHighlight>(const RTB_SetDebugHighlight& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        RTB_ActionDraw& maskAction = LayerList[layer].actionDebugMask;
        RTB_ActionEdit& action = LayerList[layer].actionDebugHighlight;

        maskAction.output.useRT[RENDER_BUILTIN_DEBUG_MASK_SLOT] = RTB.enable;
        if (!RTB.enable)
        {
            ResetEditAction(action);
            action.inputs[0].RTInputType.fill(Action_InputType_NoConvert);
            action.inputs[0].DSInputType = Action_Input_OrderOnly;
            action.inputs[1].RTInputType.fill(Action_Input_OrderOnly);
            action.inputs[1].RTInputType[RENDER_BUILTIN_DEBUG_MASK_SLOT] = Action_InputType_Convert;
            action.inputs[1].DSInputType = Action_Input_OrderOnly;
            action.output.useRT[0] = true;
            action.output.blendOpt[0] = Action_Output_BlendOption_ForceAlpha;
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.width;
        data.values[1] = RTB.strength;
        data.values[2] = RTB.fill;

        SetEditActionData(action, RESERVED_DRAWPROP_DEBUG_HIGHLIGHT_ID, data);
    }

    #pragma endregion


    #pragma region SetShadowData

    ShadowAtlas CreateShadowAtlas(const wchar_t* name, uint32_t size, uint32_t grid)
    {
        Texture tex = {};
        tex.data.format = TextureReadFormat::D32_Float;
        tex.data.textureType = TextureType_2D;
        tex.data.width = size;
        tex.data.height = size;
        tex.usage = TextureUsage_DS;

        ShadowAtlas atlas;
        if (CreateTexture(name, std::move(tex)) == 0)
            return atlas;

        atlas.name = name;
        atlas.size = size;
        atlas.grid = grid;

        return atlas;
    }

    static bool CheckShadowTile(const ShadowAtlas& atlas, TexID texId, uint32_t tile)
    {
        if (texId == 0 || atlas.size == 0 || atlas.grid == 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetShadow: 아틀라스 텍스처 / 크기 / 격자가 비어 있음 (무시됨)");
            return false;
        }
        if (tile >= atlas.grid * atlas.grid)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetShadow: 타일 번호가 아틀라스 격자 칸 수를 넘음 (무시됨)");
            return false;
        }

        return true;
    }

    static void SetShadowActionTile(RTB_ActionDraw& action, const ShadowAtlas& atlas, TexID texId, uint32_t tile, const DirectX::XMMATRIX& lightViewProj)
    {
        const float tileSize = (float)(atlas.size / atlas.grid);

        action.output.useDS = true;
        action.output.DSTex = texId;
        action.output.dsLoadOpt = Action_Output_LoadOption_Clear;
        action.viewport = Action_Viewport{(float)(tile % atlas.grid) * tileSize, (float)(tile / atlas.grid) * tileSize, tileSize, tileSize};

        DtB_ShadowView view = DtB_ShadowView();
        view.viewProj = lightViewProj;

        if (action.actionDataBoxId == 0)
            action.actionDataBoxId = AddDataBox(view);
        else
            UpdateDataBox(action.actionDataBoxId, view);
    }

    static DirectX::XMFLOAT4 ShadowTileUV(const ShadowAtlas& atlas, uint32_t tile)
    {
        const float scale = 1.0f / (float)atlas.grid;

        return DirectX::XMFLOAT4{scale, scale, (float)(tile % atlas.grid) * scale, (float)(tile / atlas.grid) * scale};
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetShadowCascade>(const RTB_SetShadowCascade& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.cascade >= RENDER_BUILTIN_CSM_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetShadowCascade: 캐스케이드 번호 범위 밖 (무시됨)");
            return;
        }

        RTB_ActionDraw& action = LayerList[layer].actionGlobalSDWs[RTB.cascade];
        RenderCondition& condition = LayerList[layer].condition;
        float* splits = &condition.global_LightCascadeSplit.x;

        if (!RTB.enable)
        {
            action.output.useDS = false;
            splits[RTB.cascade] = 0.0f;
            return;
        }

        const TexID texId = GetTexId(RTB.atlas.name);

        if (!CheckShadowTile(RTB.atlas, texId, RTB.cascade))
            return;

        SetShadowActionTile(action, RTB.atlas, texId, RTB.cascade, RTB.lightViewProj);

        condition.global_LightViewProj[RTB.cascade] = RTB.lightViewProj;
        condition.global_LightCascadeTile[RTB.cascade] = ShadowTileUV(RTB.atlas, RTB.cascade);
        splits[RTB.cascade] = RTB.splitEnd;

        LayerList[layer].globalShadowTexId = texId;
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetShadowLocal>(const RTB_SetShadowLocal& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        const uint32_t tileCount = RTB.point ? 6 : 1;

        if ((uint32_t)RTB.tile + tileCount > RENDER_BUILTIN_LOCAL_SDW_MAX || RTB.presetSlot >= RENDER_SHADOW_PRESET_MAX || RTB.entry >= RENDER_SHADOW_PRESET_LOCAL_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetShadowLocal: 타일 / 프리셋 칸 / 프리셋 안의 칸 범위 밖 (무시됨)");
            return;
        }

        RTB_ActionDraw& action = LayerList[layer].actionLocalSDWs[RTB.tile];
        DataBoxID& presetId = LayerList[layer].shadowPresets[RTB.presetSlot];

        if (!RTB.enable)
        {
            for (uint32_t f = 0; f < tileCount; f++)
                LayerList[layer].actionLocalSDWs[RTB.tile + f].output.useDS = false;

            if (presetId != 0 && presetId < RenderShadowPresetList.size())
                RenderShadowPresetList[presetId].locals[RTB.entry] = ShadowPreset_Entry();
            return;
        }

        if (RTB.lightSlot == 0 || RTB.lightSlot >= RENDER_LIGHT_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetShadowLocal: 조명칸 범위 밖 (0 은 빈 자리, 무시됨)");
            return;
        }

        const TexID texId = GetTexId(RTB.atlas.name);

        if (!CheckShadowTile(RTB.atlas, texId, RTB.tile + tileCount - 1))
            return;

        const DataBoxID lightId = LayerList[layer].lights[RTB.lightSlot];

        if (RTB.point && (lightId == 0 || lightId >= RenderLightList.size()))
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetShadowLocal: 점광원 그림자는 조명칸에 조명 박스가 먼저 꽂혀 있어야 함 (위치를 거기서 읽음, 무시됨)");
            return;
        }

        if (presetId == 0)
            presetId = AddDataBox(DtB_ShadowPreset());
        if (presetId == 0 || presetId >= RenderShadowPresetList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetShadowLocal: 프리셋 칸의 프리셋 id 가 잘못됨 (무시됨)");
            return;
        }

        if (RTB.point)
        {
            static const DirectX::XMFLOAT3 faceDirs[6] = {{1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}};
            static const DirectX::XMFLOAT3 faceUps[6] = {{0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};

            const DirectX::XMVECTOR eye = DirectX::XMLoadFloat3(&RenderLightList[lightId].position);
            const DirectX::XMMATRIX proj = DirectX::XMMatrixTranspose(RTB.lightViewProj);

            for (uint32_t f = 0; f < 6; f++)
            {
                const DirectX::XMMATRIX view = DirectX::XMMatrixLookToLH(eye, DirectX::XMLoadFloat3(&faceDirs[f]), DirectX::XMLoadFloat3(&faceUps[f]));

                SetShadowActionTile(LayerList[layer].actionLocalSDWs[RTB.tile + f], RTB.atlas, texId, RTB.tile + f, DirectX::XMMatrixTranspose(view * proj));
            }
        }
        else
            SetShadowActionTile(action, RTB.atlas, texId, RTB.tile, RTB.lightViewProj);

        ShadowPreset_Entry& presetEntry = RenderShadowPresetList[presetId].locals[RTB.entry];
        presetEntry.lightViewProj = RTB.lightViewProj;
        presetEntry.shadowTile = ShadowTileUV(RTB.atlas, RTB.tile);
        presetEntry.lightSlot = RTB.lightSlot;
        presetEntry.type = RTB.point ? 1 : 0;

        LayerList[layer].localShadowTexId = texId;
    }

    #pragma endregion


    #pragma region SetPickData

    PickTarget CreatePickTarget(const wchar_t* idName, const wchar_t* depthName)
    {
        PickTarget target;

        if (idName == nullptr || depthName == nullptr)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] CreatePickTarget: 이름이 잘못됨");
            return target;
        }

        Texture idTex = {};
        idTex.data.format = TextureReadFormat::R32_UInt;
        idTex.data.textureType = TextureType_2D;
        idTex.usage = TextureUsage_RT;

        Texture depthTex = {};
        depthTex.data.format = TextureReadFormat::D32_Float;
        depthTex.data.textureType = TextureType_2D;
        depthTex.usage = TextureUsage_DS;

        if (CreateTexture(idName, std::move(idTex)) == 0)
            return target;
        if (CreateTexture(depthName, std::move(depthTex)) == 0)
            return target;

        target.idName = idName;
        target.depthName = depthName;

        return target;
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetActionPick>(const RTB_SetActionPick& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        RTB_ActionDraw& action = LayerList[layer].actionPick;

        if (!RTB.enable || RTB.pixelX < 0.0f || RTB.pixelY < 0.0f || RTB.pixelX >= RTB.viewWidth || RTB.pixelY >= RTB.viewHeight)
        {
            action.output.useRT[0] = false;
            action.output.useDS = false;
            return;
        }

        const TexID idTexId = GetTexId(RTB.target.idName);
        const TexID depthTexId = GetTexId(RTB.target.depthName);

        if (idTexId == 0 || depthTexId == 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetPick: 타깃 텍스처가 없음 (피킹 안 함)");
            action.output.useRT[0] = false;
            action.output.useDS = false;
            return;
        }

        Layer_Viewport layerVp = LayerList[layer].viewport;
        if (layerVp.width <= 0.0f || layerVp.height <= 0.0f)
            layerVp = Layer_Viewport{ 0.0f, 0.0f, RTB.viewWidth, RTB.viewHeight };

        const float pixelX = (float)(int)RTB.pixelX;
        const float pixelY = (float)(int)RTB.pixelY;

        action.output.useRT[0] = true;
        action.output.RTTex[0] = idTexId;
        action.output.useDS = true;
        action.output.DSTex = depthTexId;
        action.viewport = Action_Viewport{ layerVp.originX - pixelX, layerVp.originY - pixelY, layerVp.width, layerVp.height, layerVp.minZ, layerVp.maxZ };
        action.rect = Action_Rect{ 0, 0, 1, 1 };

        RTB_ReadbackTexture readback;
        readback.texId = idTexId;
        ReadbackRequestList.push_back(readback);
    }

    bool GetPickResult(const PickTarget& target, uint32_t& pickId)
    {
        const TexID idTexId = GetTexId(target.idName);
        bool found = false;

        for (const STB_ReadbackTexture& result : ReadbackResultList)
        {
            if (idTexId == 0 || result.texId != idTexId || result.rawData.size() < sizeof(uint32_t))
                continue;

            memcpy(&pickId, result.rawData.data(), sizeof(uint32_t));
            found = true;
        }

        return found;
    }

    #pragma endregion


    #pragma region SetParticleData

    ParticleBuffer CreateParticleBuffer(const wchar_t* name, uint32_t count)
    {
        ParticleBuffer buffer;

        const uint32_t rounded = (count + RENDER_PARTICLE_GROUP - 1) / RENDER_PARTICLE_GROUP * RENDER_PARTICLE_GROUP;
        if (name == nullptr || count == 0 || rounded > 0xFFFF)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] CreateParticleBuffer: 이름 / 파티클 수가 잘못됨 (최대 65472)");
            return buffer;
        }

        ComputeBuffer desc;
        desc.stride = RENDER_PARTICLE_STRIDE;
        desc.count = rounded;
        desc.data.resize((size_t)desc.stride * desc.count);

        if (CreateComputeBuffer(name, desc) == 0)
            return buffer;

        buffer.name = name;
        buffer.count = rounded;

        return buffer;
    }

    static void BindParticleAction(RTB_ActionCompute& action, ShaderID csId, const ParticleBuffer& buffer, CSBufferID bufferId, CSBufferID counterId, const DtB_EditCustom& data)
    {
        action.csId = csId;
        action.dispatchX = buffer.count / RENDER_PARTICLE_GROUP;
        action.dispatchY = 1;
        action.dispatchZ = 1;
        action.writes.fill({});
        action.reads.fill({});
        action.writes[0] = ActionCompute_Binding{ActionCompute_Binding_Type_Buffer, bufferId};

        if (counterId != 0)
            action.writes[1] = ActionCompute_Binding{ActionCompute_Binding_Type_Buffer, counterId};

        if (action.actionDataBoxTypeId != DataBoxType_DtB_EditCustom)
        {
            action.actionDataBoxTypeId = DataBoxType_DtB_EditCustom;
            action.actionDataBoxId = 0;
        }

        if (action.actionDataBoxId == 0)
            action.actionDataBoxId = AddDataBox(data);
        else
            UpdateDataBox(action.actionDataBoxId, data);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetParticle>(const RTB_SetParticle& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.computeSlot >= RENDER_BUILTIN_PRECOMPUTE_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetParticle: 컴퓨트 선계산 칸 범위 밖 (무시됨)");
            return;
        }

        RTB_ActionCompute& action = LayerList[layer].actionPreComputes[RTB.computeSlot];

        if (!RTB.enable)
        {
            ResetComputeAction(action);
            return;
        }

        const CSBufferID bufferId = GetComputeBufferId(RTB.buffer.name);

        if (bufferId == 0 || RTB.buffer.count == 0 || RTB.buffer.count % RENDER_PARTICLE_GROUP != 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetParticle: 파티클 버퍼가 비었거나 칸 수가 그룹 배수가 아님 (무시됨)");
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.dt;
        data.values[1] = RTB.time;
        data.values[2] = RTB.emitRatio;
        data.values[3] = (float)RTB.shape;
        data.values[4] = RTB.emitPos.x;
        data.values[5] = RTB.emitPos.y;
        data.values[6] = RTB.emitPos.z;
        data.values[7] = RTB.coneAngle;
        data.values[8] = RTB.emitDir.x;
        data.values[9] = RTB.emitDir.y;
        data.values[10] = RTB.emitDir.z;
        data.values[11] = RTB.drag;
        data.values[12] = RTB.shapeSize.x;
        data.values[13] = RTB.shapeSize.y;
        data.values[14] = RTB.shapeSize.z;
        data.values[16] = RTB.accel.x;
        data.values[17] = RTB.accel.y;
        data.values[18] = RTB.accel.z;
        data.values[20] = RTB.speedMin;
        data.values[21] = RTB.speedMax;
        data.values[22] = RTB.lifeMin;
        data.values[23] = RTB.lifeMax;
        data.values[24] = RTB.sizeMin;
        data.values[25] = RTB.sizeMax;
        data.values[26] = RTB.sizeEnd;
        data.values[28] = RTB.colorStart.x;
        data.values[29] = RTB.colorStart.y;
        data.values[30] = RTB.colorStart.z;
        data.values[32] = RTB.colorEnd.x;
        data.values[33] = RTB.colorEnd.y;
        data.values[34] = RTB.colorEnd.z;

        BindParticleAction(action, RESERVED_SHADER_PARTICLE_CS_ID, RTB.buffer, bufferId, 0, data);
    }

    ParticleCounter CreateParticleCounter(const wchar_t* name, uint32_t count)
    {
        ParticleCounter counter;

        if (name == nullptr || count == 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] CreateParticleCounter: 이름 / 칸 수가 잘못됨");
            return counter;
        }

        ComputeBuffer desc;
        desc.stride = sizeof(uint32_t);
        desc.count = count;
        desc.data.resize((size_t)desc.stride * desc.count);
        desc.isDynamic = true;

        if (CreateComputeBuffer(name, desc) == 0)
            return counter;

        counter.name = name;
        counter.count = count;

        return counter;
    }

    bool ResetParticleCounter(const ParticleCounter& counter)
    {
        if (counter.count == 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] ResetParticleCounter: 빈 번호표 버퍼");
            return false;
        }

        ComputeBuffer desc;
        desc.stride = sizeof(uint32_t);
        desc.count = counter.count;
        desc.data.resize((size_t)desc.stride * desc.count);

        return UpdateDynamicComputeBuffer(counter.name, std::move(desc));
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetParticleBurst>(const RTB_SetParticleBurst& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.computeSlot >= RENDER_BUILTIN_PRECOMPUTE_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetParticleBurst: 컴퓨트 선계산 칸 범위 밖 (무시됨)");
            return;
        }

        RTB_ActionCompute& action = LayerList[layer].actionPreComputes[RTB.computeSlot];

        if (!RTB.enable)
        {
            ResetComputeAction(action);
            return;
        }

        const CSBufferID bufferId = GetComputeBufferId(RTB.buffer.name);

        if (bufferId == 0 || RTB.buffer.count == 0 || RTB.buffer.count % RENDER_PARTICLE_GROUP != 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetParticleBurst: 파티클 버퍼가 비었거나 칸 수가 그룹 배수가 아님 (무시됨)");
            return;
        }

        const CSBufferID counterId = GetComputeBufferId(RTB.counter.name);

        if (counterId == 0 || RTB.counterIndex >= RTB.counter.count)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetParticleBurst: 번호표 버퍼가 없거나 칸 번호가 범위 밖 (무시됨)");
            return;
        }

        DtB_EditCustom data = DtB_EditCustom();
        data.values[0] = RTB.dt;
        data.values[1] = RTB.time;
        data.values[3] = (float)RTB.shape;
        data.values[4] = RTB.emitPos.x;
        data.values[5] = RTB.emitPos.y;
        data.values[6] = RTB.emitPos.z;
        data.values[7] = RTB.coneAngle;
        data.values[8] = RTB.emitDir.x;
        data.values[9] = RTB.emitDir.y;
        data.values[10] = RTB.emitDir.z;
        data.values[11] = RTB.drag;
        data.values[12] = RTB.shapeSize.x;
        data.values[13] = RTB.shapeSize.y;
        data.values[14] = RTB.shapeSize.z;
        data.values[15] = (float)RTB.spawnCount;
        data.values[16] = RTB.accel.x;
        data.values[17] = RTB.accel.y;
        data.values[18] = RTB.accel.z;
        data.values[19] = (float)RTB.counterIndex;
        data.values[20] = RTB.speedMin;
        data.values[21] = RTB.speedMax;
        data.values[22] = RTB.lifeMin;
        data.values[23] = RTB.lifeMax;
        data.values[24] = RTB.sizeMin;
        data.values[25] = RTB.sizeMax;
        data.values[26] = RTB.sizeEnd;
        data.values[28] = RTB.colorStart.x;
        data.values[29] = RTB.colorStart.y;
        data.values[30] = RTB.colorStart.z;
        data.values[32] = RTB.colorEnd.x;
        data.values[33] = RTB.colorEnd.y;
        data.values[34] = RTB.colorEnd.z;

        BindParticleAction(action, RESERVED_SHADER_PARTICLE_BURST_CS_ID, RTB.buffer, bufferId, counterId, data);
    }

    RTB_DrawTP MakeParticleRequest(const ParticleBuffer& buffer, DrawPropID drawProp, TexPropID texProp)
    {
        RTB_DrawTP rtb = {};
        rtb.drawProp = drawProp != 0 ? drawProp : RESERVED_DRAWPROP_PARTICLE_ID;
        rtb.texProp = texProp;
        rtb.instanceCount = (uint16_t)buffer.count;
        rtb.meshId = RESERVED_MESH_QUAD_ID;
        rtb.bufferId = GetComputeBufferId(buffer.name);

        return rtb;
    }

    #pragma endregion


    #pragma region SetSkinningData

    static void BuildSkinSource(const std::vector<VertexSkinned>& vertices, ComputeBuffer& out)
    {
        const uint32_t vertexCount = (uint32_t)vertices.size();

        out = ComputeBuffer();
        out.stride = sizeof(VertexSkinned);
        out.count = (vertexCount + RENDER_SKINNING_GROUP - 1) / RENDER_SKINNING_GROUP * RENDER_SKINNING_GROUP;
        out.data.resize((size_t)out.stride * out.count);
        memcpy(out.data.data(), vertices.data(), (size_t)vertexCount * sizeof(VertexSkinned));
    }

    SkinnedMesh CreateSkinnedMesh(const wchar_t* name, Mesh&& mesh, const wchar_t* sourceName)
    {
        SkinnedMesh skinned;

        if (name == nullptr || mesh.vertexType != VertexType_Skinned || mesh.verticesSkinned.empty() || mesh.indices.empty())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] CreateSkinnedMesh: 이름이 없거나 스킨드 메쉬가 아님 / 정점, 인덱스가 비어있음");
            return skinned;
        }

        std::wstring srcName = std::wstring(name) + RENDER_SKINNING_SOURCE_SUFFIX;
        if (sourceName != nullptr)
            srcName = sourceName;

        if (srcName == name
            || meshIdLUT.contains(HashString(std::wstring_view(name)))
            || csBufferIdLUT.contains(HashString(std::wstring_view(name)))
            || csBufferIdLUT.contains(HashString(std::wstring_view(srcName))))
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] CreateSkinnedMesh: 이미 있는 이름 (메쉬 / 결과 버퍼 / 원본 버퍼)");
            return skinned;
        }

        ComputeBuffer src;
        BuildSkinSource(mesh.verticesSkinned, src);

        ComputeBuffer dst;
        dst.stride = sizeof(VertexStatic);
        dst.count = src.count;

        if (CreateComputeBuffer(srcName.c_str(), src) == 0)
            return skinned;
        if (CreateComputeBuffer(name, dst) == 0)
            return skinned;
        if (LinkComputeBufferAsMesh(name, name, std::move(mesh.indices), std::move(mesh.subMeshes)) == 0)
            return skinned;

        skinned.name = name;
        if (sourceName != nullptr)
            skinned.sourceName = sourceName;
        skinned.count = dst.count;

        return skinned;
    }

    std::wstring GetSkinnedMeshSourceName(const SkinnedMesh& skinned)
    {
        if (!skinned.sourceName.empty())
            return std::wstring(skinned.sourceName);

        return std::wstring(skinned.name) + RENDER_SKINNING_SOURCE_SUFFIX;
    }

    bool UpdateSkinnedMeshVertices(const SkinnedMesh& skinned, const std::vector<VertexSkinned>& vertices)
    {
        if (vertices.empty())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] UpdateSkinnedMeshVertices: 정점이 비어있음 (무시됨)");
            return false;
        }

        ComputeBuffer src;
        BuildSkinSource(vertices, src);

        if (src.count != skinned.count)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] UpdateSkinnedMeshVertices: 정점 수가 만들 때와 다름 (무시됨)");
            return false;
        }

        return UpdateComputeBuffer(GetSkinnedMeshSourceName(skinned), src);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_SetSkinning>(const RTB_SetSkinning& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.computeSlot >= RENDER_BUILTIN_PRECOMPUTE_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetSkinning: 컴퓨트 선계산 칸 범위 밖 (무시됨)");
            return;
        }

        RTB_ActionCompute& action = LayerList[layer].actionPreComputes[RTB.computeSlot];

        if (!RTB.enable)
        {
            ResetComputeAction(action);
            return;
        }

        const CSBufferID srcId = GetComputeBufferId(GetSkinnedMeshSourceName(RTB.mesh));
        const CSBufferID dstId = GetComputeBufferId(RTB.mesh.name);

        if (srcId == 0 || dstId == 0 || RTB.mesh.count == 0 || RTB.mesh.count % RENDER_SKINNING_GROUP != 0)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetSkinning: 스킨드 메쉬의 버퍼가 없거나 정점 수가 그룹 배수가 아님 (무시됨)");
            return;
        }

        action.csId = RESERVED_SHADER_SKINNING_CS_ID;
        action.dispatchX = RTB.mesh.count / RENDER_SKINNING_GROUP;
        action.dispatchY = 1;
        action.dispatchZ = 1;
        action.writes.fill({});
        action.reads.fill({});
        action.reads[0] = ActionCompute_Binding{ ActionCompute_Binding_Type_Buffer, srcId };
        action.writes[0] = ActionCompute_Binding{ ActionCompute_Binding_Type_Buffer, dstId };
        action.actionDataBoxTypeId = DataBoxType_DataBox_Render3DOptional;
        action.actionDataBoxId = RTB.boneDataId;
    }

    #pragma endregion


    #pragma region RawDrawRequest

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawOPQ& RTB)
    {
        RenderIdOpaque idp;
        idp.alphaClip = RTB.alphaClip;  idp.layer = RTB.layer;  idp.drawProp = RTB.drawProp;
        idp.texProp = RTB.texProp;      idp.meshId = RTB.meshId;  idp.depth = RTB.depth;

        RTB_DrawRequest req = {};
        req.renderId = idp;
        req.meshId = RTB.meshId;
        req.subMeshId = RTB.subMeshId;
        req.dataBoxIds[0] = RTB.generalId;
        req.dataBoxIds[1] = RTB.optionalId;
        req.dataBoxIds[RENDER_OPAQUE_INSTANCE_COUNT_SLOT] = RTB.instanceCount;

        return req;
    }

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawTP& RTB)
    {
        RenderIdTranslucent idp;
        idp.depth = RTB.depth;  idp.drawProp = RTB.drawProp;  idp.texProp = RTB.texProp;  idp.instanceCount = RTB.instanceCount;

        RTB_DrawRequest req = {};
        req.renderId = idp;
        req.meshId = RTB.meshId;
        req.subMeshId = RTB.subMeshId;
        req.dataBoxIds[0] = RTB.generalId;
        req.dataBoxIds[1] = RTB.optionalId;
        req.dataBoxIds[2] = RTB.bufferId;

        return req;
    }

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawSDW& RTB)
    {
        RenderIdShadow idp;
        idp.alphaClip = RTB.alphaClip;  idp.drawProp = RTB.drawProp;  idp.texProp = RTB.texProp;
        idp.meshId = RTB.meshId;        idp.depth = RTB.depth;  idp.iid = RTB.iid;

        RTB_DrawRequest req = {};
        req.renderId = idp;
        req.meshId = RTB.meshId;
        req.subMeshId = RTB.subMeshId;
        req.dataBoxIds[0] = RTB.generalId;
        req.dataBoxIds[1] = RTB.optionalId;
        req.dataBoxIds[RENDER_OPAQUE_INSTANCE_COUNT_SLOT] = RTB.instanceCount;

        return req;
    }

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawSC& RTB)
    {
        RenderIdScreen idp;
        idp.layer = RTB.layer;  idp.drawProp = RTB.drawProp;  idp.texture = RTB.texture;

        RTB_DrawRequest req = {};
        req.renderId = idp;
        req.meshId = RTB.meshId != 0 ? RTB.meshId : RESERVED_MESH_QUAD_ID;
        req.subMeshId = RTB.subMeshId;
        req.dataBoxIds[0] = RTB.screenId;
        req.dataBoxIds[1] = RTB.instanceId;
        req.dataBoxIds[RENDER_SCREEN_INSTANCE_COUNT_SLOT] = RTB.instanceCount;

        return req;
    }

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawPick& RTB)
    {
        RenderIdOpaque idp;
        idp.alphaClip = RTB.alphaClip;  idp.drawProp = RTB.drawProp;  idp.texProp = RTB.texProp;
        idp.meshId = RTB.meshId;        idp.depth = RTB.depth;

        RTB_DrawRequest req = {};
        req.renderId = idp;
        req.meshId = RTB.meshId;
        req.subMeshId = RTB.subMeshId;
        req.dataBoxIds[0] = RTB.generalId;
        req.dataBoxIds[1] = RTB.optionalId;
        req.dataBoxIds[2] = RTB.pickDataId;

        return req;
    }

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawDebug& RTB)
    {
        RenderIdOpaque idp;
        idp.drawProp = RTB.drawProp;    idp.texProp = RTB.texProp;
        idp.meshId = RTB.meshId;        idp.depth = RTB.depth;

        RTB_DrawRequest req = {};
        req.renderId = idp;
        req.meshId = RTB.meshId;
        req.subMeshId = RTB.subMeshId;
        req.dataBoxIds[0] = RTB.generalId;
        req.dataBoxIds[1] = RTB.optionalId;
        req.dataBoxIds[2] = RTB.colorId;

        return req;
    }

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawDebugMask& RTB)
    {
        RenderIdOpaque idp;
        idp.alphaClip = RTB.alphaClip;  idp.drawProp = RTB.drawProp;  idp.texProp = RTB.texProp;
        idp.meshId = RTB.meshId;        idp.depth = RTB.depth;

        RTB_DrawRequest req = {};
        req.renderId = idp;
        req.meshId = RTB.meshId;
        req.subMeshId = RTB.subMeshId;
        req.dataBoxIds[0] = RTB.generalId;
        req.dataBoxIds[1] = RTB.optionalId;
        req.dataBoxIds[2] = RTB.colorId;

        return req;
    }

    static DrawPropID ShadowDrawPropOf(DrawPropID drawProp)
    {
        switch (drawProp)
        {
        case RESERVED_DRAWPROP_OPAQUE_ID:               return RESERVED_DRAWPROP_SHADOW_ID;
        case RESERVED_DRAWPROP_OPAQUE_SKINNED_ID:       return RESERVED_DRAWPROP_SHADOW_SKINNED_ID;
        case RESERVED_DRAWPROP_OPAQUE_CLIP_ID:          return RESERVED_DRAWPROP_SHADOW_CLIP_ID;
        case RESERVED_DRAWPROP_OPAQUE_SKINNED_CLIP_ID:  return RESERVED_DRAWPROP_SHADOW_SKINNED_CLIP_ID;
        case RESERVED_DRAWPROP_TRANSLUCENT_ID:          return RESERVED_DRAWPROP_SHADOW_ID;
        case RESERVED_DRAWPROP_TRANSLUCENT_SKINNED_ID:  return RESERVED_DRAWPROP_SHADOW_SKINNED_ID;
        default:                                        return 0;
        }
    }

    RTB_DrawSDW MakeShadowRequest(const RTB_DrawOPQ& RTB, DrawPropID shadowDrawProp)
    {
        if (shadowDrawProp == 0)
            shadowDrawProp = ShadowDrawPropOf(RTB.drawProp);
        if (shadowDrawProp == 0)
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeShadowRequest: 짝 섀도우가 없는 drawProp (섀도우 drawProp 을 직접 넘길 것, 요청은 안 그려짐)");

        RTB_DrawSDW sdw = {};
        sdw.alphaClip = RTB.alphaClip;
        sdw.drawProp = shadowDrawProp;
        sdw.texProp = RTB.texProp;
        sdw.meshId = RTB.meshId;
        sdw.subMeshId = RTB.subMeshId;
        sdw.generalId = RTB.generalId;
        sdw.optionalId = RTB.optionalId;
        sdw.instanceCount = RTB.instanceCount;

        return sdw;
    }

    RTB_DrawSDW MakeShadowRequest(const RTB_DrawTP& RTB, DrawPropID shadowDrawProp)
    {
        if (shadowDrawProp == 0)
            shadowDrawProp = ShadowDrawPropOf(RTB.drawProp);
        if (shadowDrawProp == 0)
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeShadowRequest: 짝 섀도우가 없는 drawProp (섀도우 drawProp 을 직접 넘길 것, 요청은 안 그려짐)");

        RTB_DrawSDW sdw = {};
        sdw.alphaClip = (shadowDrawProp == RESERVED_DRAWPROP_SHADOW_CLIP_ID || shadowDrawProp == RESERVED_DRAWPROP_SHADOW_SKINNED_CLIP_ID);
        sdw.drawProp = shadowDrawProp;
        sdw.texProp = RTB.texProp;
        sdw.meshId = RTB.meshId;
        sdw.subMeshId = RTB.subMeshId;
        sdw.generalId = RTB.generalId;
        sdw.optionalId = RTB.optionalId;

        return sdw;
    }

    static DrawPropID PickDrawPropOf(DrawPropID drawProp)
    {
        switch (drawProp)
        {
        case RESERVED_DRAWPROP_OPAQUE_ID:               return RESERVED_DRAWPROP_PICK_ID;
        case RESERVED_DRAWPROP_OPAQUE_SKINNED_ID:       return RESERVED_DRAWPROP_PICK_SKINNED_ID;
        case RESERVED_DRAWPROP_OPAQUE_CLIP_ID:          return RESERVED_DRAWPROP_PICK_CLIP_ID;
        case RESERVED_DRAWPROP_OPAQUE_SKINNED_CLIP_ID:  return RESERVED_DRAWPROP_PICK_SKINNED_CLIP_ID;
        case RESERVED_DRAWPROP_TRANSLUCENT_ID:          return RESERVED_DRAWPROP_PICK_ID;
        case RESERVED_DRAWPROP_TRANSLUCENT_SKINNED_ID:  return RESERVED_DRAWPROP_PICK_SKINNED_ID;
        default:                                        return 0;
        }
    }

    RTB_DrawPick MakePickRequest(const RTB_DrawOPQ& RTB, DataBoxID pickDataId, DrawPropID pickDrawProp)
    {
        if (pickDrawProp == 0)
            pickDrawProp = PickDrawPropOf(RTB.drawProp);
        if (pickDrawProp == 0)
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakePickRequest: 짝 피킹이 없는 drawProp (피킹 drawProp 을 직접 넘길 것, 요청은 안 그려짐)");

        RTB_DrawPick pick = {};
        pick.alphaClip = RTB.alphaClip;
        pick.drawProp = pickDrawProp;
        pick.texProp = RTB.texProp;
        pick.meshId = RTB.meshId;
        pick.depth = RTB.depth;
        pick.subMeshId = RTB.subMeshId;
        pick.generalId = RTB.generalId;
        pick.optionalId = RTB.optionalId;
        pick.pickDataId = pickDataId;

        return pick;
    }

    RTB_DrawPick MakePickRequest(const RTB_DrawTP& RTB, DataBoxID pickDataId, DrawPropID pickDrawProp)
    {
        if (pickDrawProp == 0)
            pickDrawProp = PickDrawPropOf(RTB.drawProp);
        if (pickDrawProp == 0)
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakePickRequest: 짝 피킹이 없는 drawProp (피킹 drawProp 을 직접 넘길 것, 요청은 안 그려짐)");

        RTB_DrawPick pick = {};
        pick.alphaClip = (pickDrawProp == RESERVED_DRAWPROP_PICK_CLIP_ID || pickDrawProp == RESERVED_DRAWPROP_PICK_SKINNED_CLIP_ID);
        pick.drawProp = pickDrawProp;
        pick.texProp = RTB.texProp;
        pick.meshId = RTB.meshId;
        pick.subMeshId = RTB.subMeshId;
        pick.generalId = RTB.generalId;
        pick.optionalId = RTB.optionalId;
        pick.pickDataId = pickDataId;

        return pick;
    }

    static DrawPropID DebugDrawPropOf(DrawPropID drawProp)
    {
        switch (drawProp)
        {
        case RESERVED_DRAWPROP_OPAQUE_ID:               return RESERVED_DRAWPROP_DEBUG_WIRE_ID;
        case RESERVED_DRAWPROP_OPAQUE_SKINNED_ID:       return RESERVED_DRAWPROP_DEBUG_WIRE_SKINNED_ID;
        case RESERVED_DRAWPROP_OPAQUE_CLIP_ID:          return RESERVED_DRAWPROP_DEBUG_WIRE_ID;
        case RESERVED_DRAWPROP_OPAQUE_SKINNED_CLIP_ID:  return RESERVED_DRAWPROP_DEBUG_WIRE_SKINNED_ID;
        case RESERVED_DRAWPROP_TRANSLUCENT_ID:          return RESERVED_DRAWPROP_DEBUG_WIRE_ID;
        case RESERVED_DRAWPROP_TRANSLUCENT_SKINNED_ID:  return RESERVED_DRAWPROP_DEBUG_WIRE_SKINNED_ID;
        default:                                        return 0;
        }
    }

    RTB_DrawDebug MakeDebugRequest(const RTB_DrawOPQ& RTB, DataBoxID colorId, DrawPropID debugDrawProp)
    {
        if (debugDrawProp == 0)
            debugDrawProp = DebugDrawPropOf(RTB.drawProp);
        if (debugDrawProp == 0)
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeDebugRequest: 짝 디버그가 없는 drawProp (디버그 drawProp 을 직접 넘길 것, 요청은 안 그려짐)");

        RTB_DrawDebug debug = {};
        debug.drawProp = debugDrawProp;
        debug.texProp = RTB.texProp;
        debug.meshId = RTB.meshId;
        debug.depth = RTB.depth;
        debug.subMeshId = RTB.subMeshId;
        debug.generalId = RTB.generalId;
        debug.optionalId = RTB.optionalId;
        debug.colorId = colorId;

        return debug;
    }

    RTB_DrawDebug MakeDebugRequest(const RTB_DrawTP& RTB, DataBoxID colorId, DrawPropID debugDrawProp)
    {
        if (debugDrawProp == 0)
            debugDrawProp = DebugDrawPropOf(RTB.drawProp);
        if (debugDrawProp == 0)
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeDebugRequest: 짝 디버그가 없는 drawProp (디버그 drawProp 을 직접 넘길 것, 요청은 안 그려짐)");

        RTB_DrawDebug debug = {};
        debug.drawProp = debugDrawProp;
        debug.texProp = RTB.texProp;
        debug.meshId = RTB.meshId;
        debug.subMeshId = RTB.subMeshId;
        debug.generalId = RTB.generalId;
        debug.optionalId = RTB.optionalId;
        debug.colorId = colorId;

        return debug;
    }

    RTB_DrawDebug MakeDebugBoxRequest(DataBoxID generalId, DataBoxID colorId)
    {
        RTB_DrawDebug debug = {};
        debug.drawProp = RESERVED_DRAWPROP_DEBUG_LINE_ID;
        debug.meshId = RESERVED_MESH_WIREBOX_ID;
        debug.generalId = generalId;
        debug.colorId = colorId;

        return debug;
    }

    static DrawPropID DebugFillDrawPropOf(DrawPropID drawProp)
    {
        switch (drawProp)
        {
        case RESERVED_DRAWPROP_OPAQUE_ID:               return RESERVED_DRAWPROP_DEBUG_FILL_ID;
        case RESERVED_DRAWPROP_OPAQUE_SKINNED_ID:       return RESERVED_DRAWPROP_DEBUG_FILL_SKINNED_ID;
        case RESERVED_DRAWPROP_OPAQUE_CLIP_ID:          return RESERVED_DRAWPROP_DEBUG_FILL_CLIP_ID;
        case RESERVED_DRAWPROP_OPAQUE_SKINNED_CLIP_ID:  return RESERVED_DRAWPROP_DEBUG_FILL_SKINNED_CLIP_ID;
        case RESERVED_DRAWPROP_TRANSLUCENT_ID:          return RESERVED_DRAWPROP_DEBUG_FILL_ID;
        case RESERVED_DRAWPROP_TRANSLUCENT_SKINNED_ID:  return RESERVED_DRAWPROP_DEBUG_FILL_SKINNED_ID;
        default:                                        return 0;
        }
    }

    RTB_DrawDebugMask MakeDebugMaskRequest(const RTB_DrawOPQ& RTB, DataBoxID colorId, DrawPropID fillDrawProp)
    {
        if (fillDrawProp == 0)
            fillDrawProp = DebugFillDrawPropOf(RTB.drawProp);
        if (fillDrawProp == 0)
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeDebugMaskRequest: 짝 채우기가 없는 drawProp (채우기 drawProp 을 직접 넘길 것, 요청은 안 그려짐)");

        RTB_DrawDebugMask mask = {};
        mask.alphaClip = RTB.alphaClip;
        mask.drawProp = fillDrawProp;
        mask.texProp = RTB.texProp;
        mask.meshId = RTB.meshId;
        mask.depth = RTB.depth;
        mask.subMeshId = RTB.subMeshId;
        mask.generalId = RTB.generalId;
        mask.optionalId = RTB.optionalId;
        mask.colorId = colorId;

        return mask;
    }

    RTB_DrawDebugMask MakeDebugMaskRequest(const RTB_DrawTP& RTB, DataBoxID colorId, DrawPropID fillDrawProp)
    {
        if (fillDrawProp == 0)
            fillDrawProp = DebugFillDrawPropOf(RTB.drawProp);
        if (fillDrawProp == 0)
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeDebugMaskRequest: 짝 채우기가 없는 drawProp (채우기 drawProp 을 직접 넘길 것, 요청은 안 그려짐)");

        RTB_DrawDebugMask mask = {};
        mask.alphaClip = (fillDrawProp == RESERVED_DRAWPROP_DEBUG_FILL_CLIP_ID || fillDrawProp == RESERVED_DRAWPROP_DEBUG_FILL_SKINNED_CLIP_ID);
        mask.drawProp = fillDrawProp;
        mask.texProp = RTB.texProp;
        mask.meshId = RTB.meshId;
        mask.subMeshId = RTB.subMeshId;
        mask.generalId = RTB.generalId;
        mask.optionalId = RTB.optionalId;
        mask.colorId = colorId;

        return mask;
    }

    void SendRTB(const RTB_DrawRequest& RTB, RTB_ActionDraw& action)
    {
        if (RTB.meshId >= meshIdLUT.size() || RTB.subMeshId >= meshSubMeshCountList[RTB.meshId])
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: 메쉬 / 서브메쉬 id 범위 밖 (요청 버림)");
            return;
        }

        action.drawReqList.push_back(RTB);
    }

    void SendRTB(const RTB_DrawSDW& RTB, RTB_ActionDraw& action)
    {
        if (action.renderIdType != RenderIdType_Shadow)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest(SDW): 섀도우 액션이 아님 (요청 버림)");
            return;
        }

        if (RTB.meshId >= meshIdLUT.size() || RTB.subMeshId >= meshSubMeshCountList[RTB.meshId])
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: 메쉬 / 서브메쉬 id 범위 밖 (요청 버림)");
            return;
        }
        if (RTB.drawProp >= drawPropIdLUT.size() || RTB.texProp >= texPropIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: drawProp / texProp id 범위 밖 (요청 버림)");
            return;
        }

        action.drawReqList.push_back(MakeDrawRequest(RTB));
    }

    void SetActionDataType(RTB_ActionDraw& action, uint8_t slot, DataBoxTID tid)
    {
        if (slot >= DRAWREQ_DATABOX_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetActionDataType: 데이터 칸 범위 밖 (무시됨)");
            return;
        }

        action.dataBoxTypeIds[slot] = tid;
    }

    void SetActionDataType(RTB_ActionEdit& action, uint8_t slot, DataBoxTID tid)
    {
        if (slot >= DRAWREQ_DATABOX_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetActionDataType: 데이터 칸 범위 밖 (무시됨)");
            return;
        }

        action.extDataBoxTypeIds[slot] = tid;
    }

    void SetActionDataType(RTB_ActionCompute& action, uint8_t slot, DataBoxTID tid)
    {
        if (slot >= DRAWREQ_DATABOX_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetActionDataType: 데이터 칸 범위 밖 (무시됨)");
            return;
        }

        action.extDataBoxTypeIds[slot] = tid;
    }

    void SetActionOutputLayout(RTB_ActionDraw& action, Action_OutputLayout layout)
    {
        if (layout >= OutputLayout_Count)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SetActionOutputLayout: 없는 레이아웃 (무시됨)");
            return;
        }

        action.output.outputLayout = layout;

        if (layout == OutputLayout_None)
            return;

        const uint8_t mask = OutputLayoutTargetMask(layout);
        for (uint8_t r = 0; r < RENDER_TARGET_MAX; r++)
            action.output.useRT[r] = ((mask >> r) & 1) != 0;

        if (layout == OutputLayout_DepthOnly)
            action.output.useDS = true;
    }

    #pragma endregion


    #pragma region SendDrawRequest
    
    template <>
    void DataHub::SendRTB<DataHub::RTB_DrawOPQ>(const RTB_DrawOPQ& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.meshId >= meshIdLUT.size() || RTB.subMeshId >= meshSubMeshCountList[RTB.meshId])
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: 메쉬 / 서브메쉬 id 범위 밖 (요청 버림)");
            return;
        }
        if (RTB.drawProp >= drawPropIdLUT.size() || RTB.texProp >= texPropIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: drawProp / texProp id 범위 밖 (요청 버림)");
            return;
        }

        RTB_DrawRequest req = MakeDrawRequest(RTB);

        if (LayerList[layer].pipelineType == Layer_PipelineType_Deferred)
        {
            LayerList[layer].actionGBuffer.drawReqList.push_back(req);
            return;
        }

        if (LayerList[layer].actionEarlyZ.output.useDS)
            LayerList[layer].actionEarlyZ.drawReqList.push_back(req);

        LayerList[layer].actionOPQ.drawReqList.push_back(req);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_DrawTP>(const RTB_DrawTP& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.meshId >= meshIdLUT.size() || RTB.subMeshId >= meshSubMeshCountList[RTB.meshId])
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: 메쉬 / 서브메쉬 id 범위 밖 (요청 버림)");
            return;
        }
        if (RTB.drawProp >= drawPropIdLUT.size() || RTB.texProp >= texPropIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: drawProp / texProp id 범위 밖 (요청 버림)");
            return;
        }

        RTB_DrawRequest req = MakeDrawRequest(RTB);
        LayerList[layer].actionTP.drawReqList.push_back(req);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_DrawSC>(const RTB_DrawSC& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.meshId >= meshIdLUT.size() || RTB.subMeshId >= meshSubMeshCountList[RTB.meshId])
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest(SC): 메쉬 / 서브메쉬 id 범위 밖 (요청 버림)");
            return;
        }
        if (RTB.drawProp >= drawPropIdLUT.size() || RTB.texture >= textureIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest(SC): drawProp / 텍스처 id 범위 밖 (요청 버림)");
            return;
        }
        if (RTB.instanceCount > RENDER_SCREEN_INSTANCE_MAX)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest(SC): 인스턴스 수가 RENDER_SCREEN_INSTANCE_MAX 초과 (요청 버림)");
            return;
        }

        RTB_DrawRequest req = MakeDrawRequest(RTB);
        LayerList[layer].actionSC.drawReqList.push_back(req);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_DrawPick>(const RTB_DrawPick& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.meshId >= meshIdLUT.size() || RTB.subMeshId >= meshSubMeshCountList[RTB.meshId])
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: 메쉬 / 서브메쉬 id 범위 밖 (요청 버림)");
            return;
        }
        if (RTB.drawProp >= drawPropIdLUT.size() || RTB.texProp >= texPropIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: drawProp / texProp id 범위 밖 (요청 버림)");
            return;
        }

        RTB_DrawRequest req = MakeDrawRequest(RTB);
        LayerList[layer].actionPick.drawReqList.push_back(req);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_DrawDebug>(const RTB_DrawDebug& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.meshId >= meshIdLUT.size() || RTB.subMeshId >= meshSubMeshCountList[RTB.meshId])
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: 메쉬 / 서브메쉬 id 범위 밖 (요청 버림)");
            return;
        }
        if (RTB.drawProp >= drawPropIdLUT.size() || RTB.texProp >= texPropIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: drawProp / texProp id 범위 밖 (요청 버림)");
            return;
        }

        RTB_DrawRequest req = MakeDrawRequest(RTB);
        LayerList[layer].actionDebug.drawReqList.push_back(req);
    }

    template <>
    void DataHub::SendRTB<DataHub::RTB_DrawDebugMask>(const RTB_DrawDebugMask& RTB, uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] SendRTB: 레이어 범위 밖");
            return;
        }

        if (RTB.meshId >= meshIdLUT.size() || RTB.subMeshId >= meshSubMeshCountList[RTB.meshId])
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: 메쉬 / 서브메쉬 id 범위 밖 (요청 버림)");
            return;
        }
        if (RTB.drawProp >= drawPropIdLUT.size() || RTB.texProp >= texPropIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] DrawRequest: drawProp / texProp id 범위 밖 (요청 버림)");
            return;
        }

        RTB_DrawRequest req = MakeDrawRequest(RTB);
        LayerList[layer].actionDebugMask.drawReqList.push_back(req);
    }

    #pragma endregion


    #pragma region MakeDrawRequest

    #pragma region Helper

    static DrawProp MakeDrawProp(const DrawOption& option, DrawProp_DepthUsage depthUsage, ShaderID defaultPSId)
    {
        DrawProp dp = {};
        dp.depthUsage = depthUsage;
        dp.cullType = option.cullType;
        dp.blendType = option.blendType;
        dp.fillType = DrawProp_FillType_Solid;
        dp.depthBias = DrawProp_DepthBias_None;
        dp.stecilOpt.useStencil = false;
        dp.topology = DrawProp_Topology_TriangleList;
        dp.vertexType = option.vertexType;
        dp.VSId = option.VSId != 0 ? option.VSId : RESERVED_SHADER_WORLD_VS_ID;
        dp.PSId = option.PSId != 0 ? option.PSId : defaultPSId;

        return dp;
    }

    static TextureProp MakeTexProp(const DrawOption& option)
    {
        TextureProp tp = {};
        tp.texId[0] = option.diffuseTexId;
        tp.texId[1] = option.normalTexId;
        tp.texId[2] = option.ORMTexId;
        tp.texId[3] = option.emissionTexId;
        for (size_t i = 4; i < TEXPROP_SLOT_COUNT; i++)
            tp.texId[i] = option.flexibleTexId[i - 4];

        return tp;
    }

    static void FillShadowRequest(RTB_DrawSDW& sdw, const DrawOption& option, bool alphaClip, TexPropID texProp, MeshID meshId, DataBoxID generalId, DataBoxID optionalId)
    {
        DrawPropID shadowDrawProp = 0;

        if (option.VSId == 0 && option.vertexType == VertexType_Static)
            shadowDrawProp = alphaClip ? RESERVED_DRAWPROP_SHADOW_CLIP_ID : RESERVED_DRAWPROP_SHADOW_ID;
        if (option.VSId == 0 && option.vertexType == VertexType_Skinned)
            shadowDrawProp = alphaClip ? RESERVED_DRAWPROP_SHADOW_SKINNED_CLIP_ID : RESERVED_DRAWPROP_SHADOW_SKINNED_ID;

        if (shadowDrawProp == 0)
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeDrawRequestAndProps: 이 옵션은 기본 제공 섀도우가 없음 (섀도우 요청의 drawProp 을 직접 채울 것)");

        sdw.alphaClip = alphaClip;
        sdw.drawProp = shadowDrawProp;
        sdw.texProp = texProp;
        sdw.meshId = meshId;
        sdw.depth = 0U;
        sdw.iid = 0U;
        sdw.subMeshId = 0U;
        sdw.generalId = generalId;
        sdw.optionalId = optionalId;
    }

    static void FillPickRequest(RTB_DrawPick& pick, const DrawOption& option, bool alphaClip, TexPropID texProp, MeshID meshId, DataBoxID generalId, DataBoxID optionalId)
    {
        DrawPropID pickDrawProp = 0;

        if (option.VSId == 0 && option.vertexType == VertexType_Static)
            pickDrawProp = alphaClip ? RESERVED_DRAWPROP_PICK_CLIP_ID : RESERVED_DRAWPROP_PICK_ID;
        if (option.VSId == 0 && option.vertexType == VertexType_Skinned)
            pickDrawProp = alphaClip ? RESERVED_DRAWPROP_PICK_SKINNED_CLIP_ID : RESERVED_DRAWPROP_PICK_SKINNED_ID;

        if (pickDrawProp == 0)
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeDrawRequestAndProps: 이 옵션은 기본 제공 피킹이 없음 (피킹 요청의 drawProp 을 직접 채울 것)");

        pick.alphaClip = alphaClip;
        pick.drawProp = pickDrawProp;
        pick.texProp = texProp;
        pick.meshId = meshId;
        pick.depth = 0U;
        pick.subMeshId = 0U;
        pick.generalId = generalId;
        pick.optionalId = optionalId;
        pick.pickDataId = 0U;
    }

    static bool RegisterProps(
        const char* drawPropName, const DrawProp& dp, DrawPropID& dpId,
        const char* texPropName, const TextureProp* tp, TexPropID& tpId)
    {
        if (dp.VSId >= shaderIdLUT.size() || dp.PSId >= shaderIdLUT.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeDrawRequestAndProps: 셰이더 id 범위 밖");
            return false;
        }

        const auto dpKey = HashString(std::string_view(drawPropName));
        const auto tpKey = tp != nullptr ? HashString(std::string_view(texPropName)) : 0U;

        if (drawPropIdLUT.contains(dpKey) || (tp != nullptr && texPropIdLUT.contains(tpKey)))
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeDrawRequestAndProps: 이미 있는 이름");
            return false;
        }

        if (drawPropIdLUT.size() >= 0xFFFF || (tp != nullptr && texPropIdLUT.size() >= 0xFFFF))
        {
            Internal::PushHubReport(HubReport_Limit, L"[Hub] MakeDrawRequestAndProps: id 소진 (16비트)");
            return false;
        }

        dpId = static_cast<DrawPropID>(drawPropIdLUT.size());
        drawPropIdLUT.emplace(dpKey, dpId);
        uploadDrawPropList.emplace_back(dp);

        if (tp != nullptr)
        {
            tpId = static_cast<TexPropID>(texPropIdLUT.size());
            texPropIdLUT.emplace(tpKey, tpId);
            uploadTexPropList.emplace_back(*tp);
        }

        return true;
    }

    #pragma endregion


    bool MakeDrawRequestAndProps(
        DrawOption option,
        const char* drawPropName, const char* texPropName,
        RTB_DrawOPQ& rtb,
        MeshID meshId, DataBoxID generalId, DataBoxID optionalId, RTB_DrawSDW* shadowRtb, RTB_DrawPick* pickRtb)
    {
        if (option.blendType != DrawProp_BlendType_None && option.blendType != DrawProp_BlendType_AlphaClip)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeDrawRequestAndProps(OPQ): 블렌드 옵션은 Translucent 요청으로");
            return false;
        }

        const bool alphaClip = option.alphaClipOrTranslucent || option.blendType == DrawProp_BlendType_AlphaClip;

        DrawProp dp = MakeDrawProp(option, DrawProp_DepthUsage_Opaque, RESERVED_SHADER_WORLD_OPQ_PS_ID);
        if (alphaClip)
            dp.blendType = DrawProp_BlendType_AlphaClip;

        const TextureProp tp = MakeTexProp(option);

        DrawPropID dpId = 0;
        TexPropID tpId = 0;
        if (!RegisterProps(drawPropName, dp, dpId, texPropName, &tp, tpId))
            return false;


        rtb.alphaClip = alphaClip;
        rtb.layer = 0U;
        rtb.drawProp = dpId;
        rtb.texProp = tpId;
        rtb.meshId = meshId;
        rtb.depth = 0U;
        rtb.subMeshId = 0U;
        rtb.generalId = generalId;
        rtb.optionalId = optionalId;

        if (shadowRtb != nullptr)
            FillShadowRequest(*shadowRtb, option, alphaClip, tpId, meshId, generalId, optionalId);

        if (pickRtb != nullptr)
            FillPickRequest(*pickRtb, option, alphaClip, tpId, meshId, generalId, optionalId);


        return true;
    }

    bool MakeDrawRequestAndProps(
        DrawOption option,
        const char *drawPropName, const char *texPropName,
        RTB_DrawTP &rtb,
        MeshID meshId, DataBoxID generalId, DataBoxID optionalId, RTB_DrawSDW* shadowRtb, RTB_DrawPick* pickRtb)
    {
        if (option.blendType == DrawProp_BlendType_AlphaClip)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] MakeDrawRequestAndProps(TP): 알파 클립은 Opaque 요청으로");
            return false;
        }

        DrawProp dp = MakeDrawProp(option, DrawProp_DepthUsage_Translucent, RESERVED_SHADER_WORLD_TP_PS_ID);
        if (dp.blendType == DrawProp_BlendType_None)
            dp.blendType = DrawProp_BlendType_Alpha;

        const TextureProp tp = MakeTexProp(option);

        DrawPropID dpId = 0;
        TexPropID tpId = 0;
        if (!RegisterProps(drawPropName, dp, dpId, texPropName, &tp, tpId))
            return false;


        rtb.depth = 0U;
        rtb.drawProp = dpId;
        rtb.texProp = tpId;
        rtb.instanceCount = 0U;
        rtb.meshId = meshId;
        rtb.subMeshId = 0U;
        rtb.generalId = generalId;
        rtb.optionalId = optionalId;
        rtb.bufferId = 0U;

        if (shadowRtb != nullptr)
            FillShadowRequest(*shadowRtb, option, false, tpId, meshId, generalId, optionalId);

        if (pickRtb != nullptr)
            FillPickRequest(*pickRtb, option, false, tpId, meshId, generalId, optionalId);


        return true;
    }

    bool MakeDrawRequestAndProps(
        DrawOption option,
        const char* drawPropName,
        RTB_DrawSC& rtb,
        TexID texId, DataBoxID screenId)
    {
        DrawProp dp = MakeDrawProp(option, DrawProp_DepthUsage_Screen, RESERVED_SHADER_SCREEN_PS_ID);
        dp.vertexType = VertexType_Simple;
        if (option.VSId == 0)
            dp.VSId = RESERVED_SHADER_SCREEN_QUAD_VS_ID;
        if (dp.blendType == DrawProp_BlendType_None)
            dp.blendType = DrawProp_BlendType_Alpha;

        DrawPropID dpId = 0;
        TexPropID tpId = 0;
        if (!RegisterProps(drawPropName, dp, dpId, nullptr, nullptr, tpId))
            return false;


        rtb.layer = 0U;
        rtb.texture = texId;
        rtb.drawProp = dpId;
        rtb.meshId = RESERVED_MESH_QUAD_ID;
        rtb.subMeshId = 0U;
        rtb.screenId = screenId;
        rtb.instanceId = 0U;
        rtb.instanceCount = 0U;


        return true;
    }

    #pragma endregion


    #pragma region ClearRequests

    void ClearOpaqueDrawRequests(uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] ClearDrawRequests: 레이어 범위 밖");
            return;
        }

        LayerList[layer].actionOPQ.drawReqList.clear();
        LayerList[layer].actionGBuffer.drawReqList.clear();
        LayerList[layer].actionEarlyZ.drawReqList.clear();
    }

    void ClearTranslucentDrawRequests(uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] ClearDrawRequests: 레이어 범위 밖");
            return;
        }

        LayerList[layer].actionTP.drawReqList.clear();
    }

    void ClearScreenDrawRequests(uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] ClearDrawRequests: 레이어 범위 밖");
            return;
        }

        LayerList[layer].actionSC.drawReqList.clear();
    }

    void ClearShadowDrawRequests(uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] ClearDrawRequests: 레이어 범위 밖");
            return;
        }

        for (RTB_ActionDraw& action : LayerList[layer].actionGlobalSDWs)
            action.drawReqList.clear();
        for (RTB_ActionDraw& action : LayerList[layer].actionLocalSDWs)
            action.drawReqList.clear();
    }

    void ClearPickDrawRequests(uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] ClearDrawRequests: 레이어 범위 밖");
            return;
        }

        LayerList[layer].actionPick.drawReqList.clear();
    }

    void ClearDebugDrawRequests(uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] ClearDrawRequests: 레이어 범위 밖");
            return;
        }

        LayerList[layer].actionDebug.drawReqList.clear();
    }

    void ClearDebugMaskDrawRequests(uint8_t layer)
    {
        if (layer >= LayerList.size())
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] ClearDrawRequests: 레이어 범위 밖");
            return;
        }

        LayerList[layer].actionDebugMask.drawReqList.clear();
    }

    void ClearDrawRequests(RTB_ActionDraw& action)
    {
        action.drawReqList.clear();
    }


    void ClearDrawRequests(ActionID action, uint8_t layer)
    {
        Internal::PushHubReport(HubReport_Contract, L"[Hub] ClearDrawRequests: 액션 id 지정은 커스텀 파이프라인용 (미구현), 빌트인은 Clear~DrawRequests 사용");
    }


    void ClearReadbackRequests()
    {
        ReadbackRequestList.clear();
    }

    #pragma endregion


    #pragma region RenameResource

    bool RenameMesh(std::wstring_view oldName, std::wstring_view newName)
    {
        const auto oldKey = HashString(oldName);
        const auto newKey = HashString(newName);

        if (!meshIdLUT.contains(oldKey) || meshIdLUT.contains(newKey))
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] RenameMesh: 없는 이름이거나 새 이름이 이미 있음");
            return false;
        }

        const auto id = meshIdLUT[oldKey];
        if (id < RESERVED_MESH_COUNT)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] RenameMesh: 예약 메쉬 는 이름을 못 바꿈");
            return false;
        }

        meshIdLUT.erase(oldKey);
        meshIdLUT.emplace(newKey, id);

        return true;
    }

    bool RenameTexture(std::wstring_view oldName, std::wstring_view newName)
    {
        const auto oldKey = HashString(oldName);
        const auto newKey = HashString(newName);

        if (!textureIdLUT.contains(oldKey) || textureIdLUT.contains(newKey))
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] RenameTexture: 없는 이름이거나 새 이름이 이미 있음");
            return false;
        }

        const auto id = textureIdLUT[oldKey];
        if (id < RESERVED_TEXTURE_COUNT)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] RenameTexture: 예약 텍스처 는 이름을 못 바꿈");
            return false;
        }

        textureIdLUT.erase(oldKey);
        textureIdLUT.emplace(newKey, id);

        return true;
    }

    bool RenameComputeBuffer(std::wstring_view oldName, std::wstring_view newName)
    {
        const auto oldKey = HashString(oldName);
        const auto newKey = HashString(newName);

        if (!csBufferIdLUT.contains(oldKey) || csBufferIdLUT.contains(newKey))
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] RenameComputeBuffer: 없는 이름이거나 새 이름이 이미 있음");
            return false;
        }

        const auto id = csBufferIdLUT[oldKey];
        if (id < RESERVED_CSBUFFER_COUNT)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] RenameComputeBuffer: 예약 컴퓨트 버퍼 는 이름을 못 바꿈");
            return false;
        }

        csBufferIdLUT.erase(oldKey);
        csBufferIdLUT.emplace(newKey, id);

        return true;
    }

    bool RenameDrawProp(std::string_view oldName, std::string_view newName)
    {
        const auto oldKey = HashString(oldName);
        const auto newKey = HashString(newName);

        if (!drawPropIdLUT.contains(oldKey) || drawPropIdLUT.contains(newKey))
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] RenameDrawProp: 없는 이름이거나 새 이름이 이미 있음");
            return false;
        }

        const auto id = drawPropIdLUT[oldKey];
        if (id < RESERVED_DRAWPROP_COUNT)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] RenameDrawProp: 예약 drawProp 는 이름을 못 바꿈");
            return false;
        }

        drawPropIdLUT.erase(oldKey);
        drawPropIdLUT.emplace(newKey, id);

        return true;
    }

    bool RenameTexProp(std::string_view oldName, std::string_view newName)
    {
        const auto oldKey = HashString(oldName);
        const auto newKey = HashString(newName);

        if (!texPropIdLUT.contains(oldKey) || texPropIdLUT.contains(newKey))
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] RenameTexProp: 없는 이름이거나 새 이름이 이미 있음");
            return false;
        }

        const auto id = texPropIdLUT[oldKey];
        if (id < RESERVED_TEXPROP_COUNT)
        {
            Internal::PushHubReport(HubReport_Contract, L"[Hub] RenameTexProp: 예약 texProp 는 이름을 못 바꿈");
            return false;
        }

        texPropIdLUT.erase(oldKey);
        texPropIdLUT.emplace(newKey, id);

        return true;
    }

    #pragma endregion

    #pragma endregion

    

}
