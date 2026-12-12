#pragma once

#include "DataHub.h"

// 데이터허브 사용에 도움을 주는 조작 헬퍼들입니다
// 선택 기능 헤더
// Create~ 공통: 리소스를 만들어 등록 (업로드 RTB 는 서비스가 같은 프레임에)


namespace Hakko::DataHub
{
    
    #pragma region Interface

    template <std::derived_from<RTB> T>
    void SendRTB(const T& RTB, uint8_t layer = 0U) = delete;
    
    template <std::derived_from<RTB> T>
    void SendRTB(const T& RTB, ActionID action, uint8_t layer = 0U) = delete;


    // (미구현) 커스텀 파이프라인용 액션 노드 추가
    template <std::derived_from<RTB_Action> T>
    bool AddActionNode(const T& Action, ActionID frontNode, uint8_t layer = 0U)
    {
        Internal::PushHubReport(HubReport_Contract, L"[Hub] AddActionNode: 커스텀 파이프라인 미구현");
        return false;
    }


    // SendRTB 로 전송
    #pragma region LayerCommand

    struct RenderTransferBox_SetRenderCondition : public RTB
    {
        RenderCondition condition;
    };
    typedef RenderTransferBox_SetRenderCondition RTB_SetRenderCondition, RTB_SetCondition;


    struct RenderTransferBox_SetRenderCamera : public RTB
    {
        DirectX::XMMATRIX view;
        DirectX::XMMATRIX proj;
        DirectX::XMMATRIX viewProj;
        DirectX::XMFLOAT3 eyePos;
    };
    typedef RenderTransferBox_SetRenderCamera RTB_SetRenderCamera, RTB_SetCamera;


    struct RenderTransferBox_SetRenderGlobalLight : public RTB
    {
        DirectX::XMFLOAT4 ambient;
        DirectX::XMFLOAT4 color;
        DirectX::XMFLOAT3 direction;
    };
    typedef RenderTransferBox_SetRenderGlobalLight RTB_SetRenderGlobalLight, RTB_SetGlobalLight;


    struct RenderTransferBox_SetRenderTime : public RTB
    {
        float totalTime;
    };
    typedef RenderTransferBox_SetRenderTime RTB_SetRenderTime, RTB_SetTime;



    struct RenderTransferBox_SetRenderLight : public RTB
    {
        DataBoxID light;
        uint16_t slot;
    };
    typedef RenderTransferBox_SetRenderLight RTB_SetRenderLight, RTB_SetLight;


    // 조명 박스 만들기 도우미: 익숙한 입력 (세기 / 단위 / 색온도 / 반각) 을 DataBox_RenderLight 값으로 변환만 함
    // 박스 추가 / 갱신 / 레이어 칸 세팅은 그대로 직접 (AddDataBox / UpdateDataBox / RTB_SetLight)
    enum LightUnit
    {
        LightUnit_Unitless,     // intensity 를 색에 그대로 곱함
        LightUnit_Candela,
        LightUnit_Lumen,
        LightUnit_EV,
    };

    struct LightDesc
    {
        uint8_t type = 2;                       // DataBox_RenderLight.type 과 같음
        LightUnit unit = LightUnit_Unitless;    // 물리 단위는 inverseSquared 인 Point / Spot 에서만, 그 외엔 Unitless 로 취급
        bool inverseSquared = true;             // 거리 제곱 반비례 감쇠 (끄면 범위 창 + falloffExponent)
        bool useTemperature = false;            // 켜면 color 에 색온도 색을 곱함

        DirectX::XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };
        DirectX::XMFLOAT3 direction = { 0.0f, -1.0f, 0.0f };
        DirectX::XMFLOAT3 color = { 1.0f, 1.0f, 1.0f };
        float intensity = 1.0f;
        float temperature = 6500.0f;            // 켈빈, 6500 = 흰색

        float attenuationRadius = 10.0f;
        float falloffExponent = 8.0f;
        float innerConeAngle = 0.0f;            // 반각, 도 단위
        float outerConeAngle = 44.0f;           // 반각, 도 단위

        float specularScale = 1.0f;
        float volumetricScale = 1.0f;

        float sourceRadius = 0.0f;              // 광원 반지름 (Point, Spot), 0 = 점
        float sourceLength = 0.0f;              // 광원 길이 (Point, direction 축), 0 = 구 / 점

        float unitsPerMeter = 1.0f;             // 월드 단위로 1미터가 몇인지 (물리 단위 환산용)
    };

    DataBox_RenderLight MakeLight(const LightDesc& desc);

    // 색온도 (켈빈, 1000 ~ 15000) 의 색, 밝기는 유지하고 색조만 (6500 = 1, 1, 1)
    DirectX::XMFLOAT3 ColorFromTemperature(float kelvin);



    // 레이어 그림자 프리셋 칸에 프리셋 세팅, 칸 0 = 레이어 기본 프리셋
    struct RenderTransferBox_SetRenderShadowPreset : public RTB
    {
        DataBoxID shadowPreset;
        uint16_t slot;
    };
    typedef RenderTransferBox_SetRenderShadowPreset RTB_SetRenderShadowPreset, RTB_SetShadowPreset;

    #pragma endregion


    void SetLayerBackground(TexID texId, float rotationY = 0.0f, uint8_t layer = 0U);       // 0 이면 안 그림. rotationY = 큐브 배경을 Y축으로 돌리는 각도 (라디안)

    void SetLayerBackgroundColor(float r, float g, float b, float a, uint8_t layer = 0U);

    void SetLayerIBL(const Layer_IBL& ibl, uint8_t layer = 0U);     // 스페큘러 / 디퓨즈는 큐브맵만, LUT 는 2D, 0 이면 없음 (기본값으로 묶임)

    void SetLayerEnv(float intensity, float rotationY, uint8_t layer = 0U);     // 환경광 (IBL) 배율 (기본 1) + 환경맵을 Y축으로 돌리는 각도 (라디안)

    void SetLayerEnvIntensity(float intensity, uint8_t layer = 0U);     // 예전 이름 (배율만 바꿈, 회전은 그대로). 새 코드는 SetLayerEnv

    void SetLayerVolume(TexID texId, uint8_t layer = 0U);       // 레이어 3D 텍스처 자율칸 (g_LayerVolume), 3D 텍스처만, 0 이면 없음 (빈 3D 로 묶임)

    void SetLayerViewport(const Layer_Viewport& viewport, uint8_t layer = 0U);


    // 레이어 합성 대상: 레이어 결과를 백버퍼 대신 받는 텍스처 (ImGui::Image 등으로 직접 그릴 때)
    // 결과는 텍스처 전체에 늘려서 들어감 (그림의 비율은 화면 비율), 텍스처 하나에 레이어 하나
    struct ViewTarget
    {
        std::wstring_view name;
        uint32_t width = 0;
        uint32_t height = 0;
    };

    // RGBA8_SRGB RT 텍스처, 실패하면 width 0
    ViewTarget CreateViewTarget(const wchar_t* name, uint32_t width, uint32_t height);

    // 이름으로 id 를 찾아 레이어 합성 대상에 꽂음 (id 는 밀릴 수 있으니 매 프레임), 빈 타깃이면 백버퍼로
    void SetLayerCompositeTarget(const ViewTarget& target, uint8_t layer = 0U);


    // 아래 둘은 해당 프레임 요청을 보내기 전에 호출 (불투명 요청이 설정을 따라 OPQ / GBuffer / EarlyZ 액션으로 자동 입력)

    // 포워드 / 디퍼드 전환 (디퍼드면 기본 제공 라이팅 셰이더도 세팅)
    void SetLayerPipelineType(Layer_PipelineType type, uint8_t layer = 0U);

    // 포워드 뎁스 프리패스 켜고 끄기 (포워드에서 끄면 SSAO도 무효)
    void SetLayerEarlyZ(bool enable, uint8_t layer = 0U);


    // SendRTB 로 전송: 빌트인 Edit 액션에 기본 제공 셰이더를 꽂고 (노드가 켜짐) 액션 데이터를 채움
    // 공통: enable = false 면 그 칸을 레이어 기본값으로 되돌림 (입출력 / 뷰포트 설정까지, 액션 데이터 박스만 남음)
    #pragma region ActionCommand

    enum Tonemap_Mode
    {
        Tonemap_Mode_ACES,
        Tonemap_Mode_Reinhard,
        Tonemap_Mode_None,      // 곡선 없음 (0~1 로 자르기만)
        Tonemap_Mode_AgX,       // 밝은 원색이 틀어지지 않고 하양으로 빠짐
        Tonemap_Mode_Neutral,   // PBR 재질의 베이스 컬러를 그대로 (암부가 조금 내려감)
        Tonemap_Mode_GT,        // 중간 톤은 입력 그대로, 밝은 쪽만 누름 (툰 등)
    };

    struct RenderTransferBox_SetActionTonemap : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;         // actionPPs 칸 번호

        float exposureEV = 0.0f;    // 노출, 스톱 단위 (+1 = 2배, -1 = 절반)
        Tonemap_Mode mode = Tonemap_Mode_ACES;
        float gainR = 1.0f;         // 화이트 밸런스 배율
        float gainG = 1.0f;
        float gainB = 1.0f;
        float contrast = 1.0f;
        float saturation = 1.0f;    // 0 = 흑백
        float gamma = 1.0f;
        float vibrance = 0.0f;      // 연한 색일수록 더 올리는 채도 (0 = 그대로, -1 ~ 1)
        float temperature = 0.0f;   // 색온도 (0 = 그대로, + 따뜻하게 / - 차갑게, -1 ~ 1). gain 에 곱해짐
        float tint = 0.0f;          // 틴트 (0 = 그대로, + 자홍 / - 초록, -1 ~ 1). gain 에 곱해짐
        DirectX::XMFLOAT3 shadows = {0.0f, 0.0f, 0.0f};        // 암부에 더하는 색 (0 = 그대로)
        DirectX::XMFLOAT3 midtones = {1.0f, 1.0f, 1.0f};       // 중간 톤 감마, 채널별 (1 = 그대로)
        DirectX::XMFLOAT3 highlights = {1.0f, 1.0f, 1.0f};     // 명부 배율 (1 = 그대로)
    };
    typedef RenderTransferBox_SetActionTonemap RTB_SetActionTonemap, RTB_SetTonemap;


    struct RenderTransferBox_SetActionFXAA : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;                 // actionPPs 칸 번호

        float edgeThresholdScale = 1.0f;
        float spanMaxScale = 1.0f;
    };
    typedef RenderTransferBox_SetActionFXAA RTB_SetActionFXAA, RTB_SetFXAA;


    // 긴 계단까지 펴는 FXAA (RTB_SetFXAA 대신, 둘 중 하나만)
    struct RenderTransferBox_SetActionFXAAQuality : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;                 // actionPPs 칸 번호

        float edgeThresholdScale = 1.0f;
        float subPixel = 0.75f;
    };
    typedef RenderTransferBox_SetActionFXAAQuality RTB_SetActionFXAAQuality, RTB_SetFXAAQuality;


    // 선명도 (FXAA 뒤 칸에)
    struct RenderTransferBox_SetActionSharpen : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;         // actionPPs 칸 번호

        float sharpness = 0.5f;
    };
    typedef RenderTransferBox_SetActionSharpen RTB_SetActionSharpen, RTB_SetSharpen;


    // 심도 (블룸 앞 칸에). 뎁스를 읽음: 꽂는 칸의 DS 입력을 Convert 로 바꿈
    struct RenderTransferBox_SetActionDoF : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;             // actionPPs 칸 번호

        float maxBlur = 0.015f;
        float focusDistance = 10.0f;
        float focusRange = 1.0f;
        float nearRange = 5.0f;
        float farRange = 10.0f;
    };
    typedef RenderTransferBox_SetActionDoF RTB_SetActionDoF, RTB_SetDoF;


    // 빛줄기 (블룸 앞 칸에), 전역조명 방향 / 색을 씀. 뎁스를 읽음: 꽂는 칸의 DS 입력을 Convert 로 바꿈
    struct RenderTransferBox_SetActionGodray : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;             // actionPPs 칸 번호

        float intensity = 1.0f;
        float length = 0.8f;
        float decay = 0.95f;
        float threshold = 0.6f;
        float sunSize = 0.15f;
        float sourceRadius = 0.6f;
    };
    typedef RenderTransferBox_SetActionGodray RTB_SetActionGodray, RTB_SetGodray;


    // 방사형 블러 (블룸 뒤, 톤맵 앞 칸에)
    struct RenderTransferBox_SetActionRadialBlur : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;             // actionPPs 칸 번호

        float zoom = 0.1f;
        float spin = 0.0f;
        float clearRadius = 0.1f;
        float clearFade = 0.3f;
        DirectX::XMFLOAT2 center = {0.0f, 0.0f};
    };
    typedef RenderTransferBox_SetActionRadialBlur RTB_SetActionRadialBlur, RTB_SetRadialBlur;


    // 글리치 (톤맵 뒤 칸에). 시간을 읽음: RTB_SetTime 을 매 프레임 보낼 것
    struct RenderTransferBox_SetActionGlitch : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;             // actionPPs 칸 번호

        float blockShift = 0.05f;
        float blockHeight = 0.08f;
        float wave = 0.01f;
        float waveScale = 40.0f;
        float colorSplit = 0.004f;
        float scanline = 0.15f;
        float rate = 12.0f;
        float chance = 0.3f;
    };
    typedef RenderTransferBox_SetActionGlitch RTB_SetActionGlitch, RTB_SetGlitch;


    // 렌즈 왜곡 / 색수차 (블룸 뒤, 톤맵 앞 칸에)
    struct RenderTransferBox_SetActionLens : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;             // actionPPs 칸 번호

        float distortion = 0.0f;
        float chromaStrength = 0.01f;
        float chromaEdge = 1.0f;
        DirectX::XMFLOAT2 center = {0.0f, 0.0f};
    };
    typedef RenderTransferBox_SetActionLens RTB_SetActionLens, RTB_SetLens;


    // 마무리: 비네트 / 페이드 / 필름 노이즈 / 디더 (맨 마지막 칸에). 필름 노이즈는 시간을 읽음: RTB_SetTime 을 매 프레임 보낼 것
    struct RenderTransferBox_SetActionFinish : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;                 // actionPPs 칸 번호

        float vignetteIntensity = 0.3f;
        float vignetteRadius = 0.5f;
        float vignetteSoftness = 0.8f;
        float vignetteRound = 0.0f;
        DirectX::XMFLOAT3 fadeColor = {0.0f, 0.0f, 0.0f};
        float fadeAmount = 0.0f;
        float grainIntensity = 0.0f;
        float grainSize = 1.0f;
        float grainFps = 24.0f;
        float ditherBits = 0.0f;
    };
    typedef RenderTransferBox_SetActionFinish RTB_SetActionFinish, RTB_SetFinish;


    // actionAO 에 꽂음
    struct RenderTransferBox_SetActionSSAO : public RTB
    {
        bool enable = true;

        float radiusScale = 1.0f;
        float intensity = 1.0f;
        float biasScale = 1.0f;
    };
    typedef RenderTransferBox_SetActionSSAO RTB_SetActionSSAO, RTB_SetSSAO;


    // actionAOBlur 에 꽂음 (SSAO 결과를 읽으니 SSAO 와 같이)
    struct RenderTransferBox_SetActionAOBlur : public RTB
    {
        bool enable = true;

        float depthThresholdScale = 1.0f;
    };
    typedef RenderTransferBox_SetActionAOBlur RTB_SetActionAOBlur, RTB_SetAOBlur;


    // 높이 포그: actionFog + 레이어 컨디션의 포그 칸 (fog_*) 을 세팅 (반투명은 기본 제공 TP 셰이더가 직접 바름)
    // enable = false 면 끔, RTB_SetCondition 으로 컨디션을 통째로 보내면 포그 칸이 덮어써짐
    struct RenderTransferBox_SetFog : public RTB
    {
        bool enable = true;

        DirectX::XMFLOAT3 color = { 0.5f, 0.6f, 0.7f };
        float density = 0.02f;
        float heightFalloff = 0.2f;
        float baseHeight = 0.0f;
        float startDistance = 0.0f;
        float cutoffDistance = 0.0f;
        float maxOpacity = 1.0f;

        DirectX::XMFLOAT3 inscatterColor = { 0.0f, 0.0f, 0.0f };
        float inscatterExponent = 4.0f;
        float inscatterStartDistance = 0.0f;
    };
    typedef RenderTransferBox_SetFog RTB_SetFog;


    // 볼륨 포그 세트: 조명 / 그림자를 받는 안개 (빛줄기) 용 격자 3D 텍스처 둘, 격자 크기는 창 크기와 무관
    struct VolumeFog
    {
        std::wstring_view name;     // 텍스처 이름의 앞부분 (뒤에 0 / 1 이 붙음)
        uint32_t width = 0;         // 격자 크기
        uint32_t height = 0;
        uint32_t depth = 0;
    };

    // 3D 텍스처 (RGBA16_Float, Compute) 둘, 실패하면 width 0
    VolumeFog CreateVolumeFog(const wchar_t* name, uint32_t width = 160, uint32_t height = 90, uint32_t depth = 64);


    // 볼륨 포그: 높이 포그 (RTB_SetFog 와 같은 값, 같은 동작) + 그 위에 격자 계산을 한번에 세팅
    // 그림자 헬퍼 (RTB_SetShadowCascade / RTB_SetShadowLocal) 를 먼저 보낸 뒤에 보낼 것, 아틀라스를 바꿨으면 다시 보낼 것
    // 그림자는 레이어 기본 프리셋 (칸 0) 기준, 조명별 세기는 조명 박스의 volumetricScale
    // enable = false 면 볼륨 쪽만 끔 (높이 포그는 RTB_SetFog 로)
    struct RenderTransferBox_SetVolumeFog : public RTB
    {
        bool enable = true;

        VolumeFog volume;

        float volumeDistance = 60.0f;
        float volumeIntensity = 1.0f;
        float volumeAnisotropy = 0.3f;
        DirectX::XMFLOAT3 volumeAlbedo = { 1.0f, 1.0f, 1.0f };

        DirectX::XMFLOAT3 color = { 0.5f, 0.6f, 0.7f };
        float density = 0.02f;
        float heightFalloff = 0.2f;
        float baseHeight = 0.0f;
        float startDistance = 0.0f;
        float cutoffDistance = 0.0f;
        float maxOpacity = 1.0f;

        DirectX::XMFLOAT3 inscatterColor = { 0.0f, 0.0f, 0.0f };
        float inscatterExponent = 4.0f;
        float inscatterStartDistance = 0.0f;
    };
    typedef RenderTransferBox_SetVolumeFog RTB_SetVolumeFog;


    // 블룸 세트: 줄인 RT 텍스처들과 그걸 읽는 texProp 묶음 (단계 i 의 크기 = 기준 크기의 1 / 2^(i + 1))
    // 크기는 만들 때 고정 (창 크기가 바뀌어도 돌긴 함, 해상도만 안 맞음)
    #define RENDER_BLOOM_LEVEL_MAX 6

    struct BloomChain
    {
        std::string_view name;      // 텍스처 / texProp 이름의 앞부분 (뒤에 단계 번호가 붙음)
        uint32_t levels = 0;        // 줄이는 단계 수
        uint32_t width = 0;         // 기준 (화면) 크기
        uint32_t height = 0;
    };

    // 텍스처 / texProp (이름 = name + 단계 번호), 실패하면 levels 0
    BloomChain CreateBloomChain(const char* name, uint32_t width, uint32_t height, uint32_t levels = 3);

    // actionPPs[ppSlot] 부터 단계 수 x 2 칸 차지, 톤맵보다 앞 칸에 둘 것
    // 끄면 차지한 칸의 출력 설정도 기본으로 되돌림
    struct RenderTransferBox_SetActionBloom : public RTB
    {
        bool enable = true;
        uint8_t ppSlot = 0;             // 첫 칸

        BloomChain chain;

        float thresholdScale = 1.0f;
        float kneeScale = 1.0f;
        float radiusScale = 1.0f;
        float intensity = 1.0f;
    };
    typedef RenderTransferBox_SetActionBloom RTB_SetActionBloom, RTB_SetBloom;

    #pragma endregion


    // 그림자 한 장을 그리는 쪽 (섀도우 액션) 과 읽는 쪽 (캐스케이드 / 그림자 프리셋) 에 한번에 세팅
    // 아틀라스는 정사각 격자, 타일 번호 = 격자 칸 번호 = 섀도우 액션 칸 번호 (왼쪽 위가 0, 가로로 먼저)
    // 캐스터 요청은 그 액션에 SendRTB(요청, 액션), 자세한 규칙과 제한은 가이드 참조
    #pragma region ShadowCommand

    struct ShadowAtlas
    {
        std::wstring_view name; // DS 텍스처 이름 (CreateShadowAtlas 로 만들거나 직접)
        uint32_t size = 0;      // 한 변 픽셀
        uint32_t grid = 1;      // 한 변을 몇 칸으로 나누는지 (2 = 타일 4장)
    };

    // DS 텍스처, 실패하면 size 0
    ShadowAtlas CreateShadowAtlas(const wchar_t* name, uint32_t size, uint32_t grid = 1);


    // 전역조명 캐스케이드 한 장: actionGlobalSDWs[cascade] + 레이어 컨디션의 캐스케이드 칸 + globalShadowTexId
    struct RenderTransferBox_SetShadowCascade : public RTB
    {
        bool enable = true;
        uint8_t cascade = 0;                // 캐스케이드 번호 = 타일 번호

        ShadowAtlas atlas;

        DirectX::XMMATRIX lightViewProj;    // 조명 뷰프로젝션 (다른 행렬처럼 전치해서)
        float splitEnd = 0.0f;              // 이 캐스케이드가 덮는 뷰 깊이의 끝
    };
    typedef RenderTransferBox_SetShadowCascade RTB_SetShadowCascade;


    // 로컬 조명 그림자 한 장: actionLocalSDWs[tile] + 레이어 프리셋 칸에 꽂힌 프리셋의 칸 하나 + localShadowTexId
    // 프리셋 칸이 비어 있으면 프리셋을 새로 만들어 꽂음 (해제는 서비스가)
    struct RenderTransferBox_SetShadowLocal : public RTB
    {
        bool enable = true;
        uint16_t tile = 0;                  // 타일 번호

        ShadowAtlas atlas;

        DirectX::XMMATRIX lightViewProj;    // point 면 6면 공용 프로젝션 (종횡비 1, 시야각 90도를 조금 넘게)
        uint16_t lightSlot = 0;             // 이 그림자를 내는 조명칸 (0 은 빈 자리라 불가)
        uint16_t presetSlot = 0;            // 레이어 프리셋 칸 (0 = 기본 프리셋)
        uint8_t entry = 0;                  // 프리셋 안의 칸

        // 점광원 그림자: 타일 tile ~ tile + 5 를 씀 (+X, -X, +Y, -Y, +Z, -Z 순서), 프리셋 칸은 하나
        // 조명 박스를 조명칸 lightSlot 에 먼저 꽂을 것 (위치를 거기서 읽음), 조명이 움직이면 다시 보낼 것
        bool point = false;
    };
    typedef RenderTransferBox_SetShadowLocal RTB_SetShadowLocal;

    #pragma endregion


    // 피킹: 화면의 한 픽셀에 그려진 물체의 id 를 읽어옴 (결과는 몇 프레임 뒤)
    // 물체마다 DataBox_RenderPickId 를 하나씩 만들어 두고 (AddDataBox), 피킹할 물체만 MakePickRequest 로 만들어 SendRTB
    #pragma region PickCommand

    struct PickTarget
    {
        std::wstring_view idName;       // id 텍스처 이름 (1x1 R32_UInt RT)
        std::wstring_view depthName;    // 뎁스 텍스처 이름 (1x1 DS)
    };

    // 텍스처 두 장, 실패하면 이름이 빔
    PickTarget CreatePickTarget(const wchar_t* idName, const wchar_t* depthName);


    // 이번 프레임에 찍을 픽셀 (actionPick 세팅 + id 텍스처 리드백 요청까지), 매 프레임 다시 보낼 것
    // 리드백 요청은 ClearReadbackRequests 로 비움, 끄거나 픽셀이 창 밖이면 그 프레임은 피킹 안 함
    struct RenderTransferBox_SetActionPick : public RTB
    {
        bool enable = true;

        PickTarget target;

        float pixelX = 0.0f;            // 레이어가 그려지는 창 기준 픽셀 (왼쪽 위 원점)
        float pixelY = 0.0f;
        float viewWidth = 0.0f;         // 그 창의 크기 (레이어 뷰포트가 비어 있으면 이 크기 전체에 그린다고 봄)
        float viewHeight = 0.0f;
    };
    typedef RenderTransferBox_SetActionPick RTB_SetActionPick, RTB_SetPick;

    // 이번 프레임에 올라온 결과가 있으면 true (pickId 0 = 아무것도 없음), 요청 하나당 몇 프레임 뒤에 한 번
    bool GetPickResult(const PickTarget& target, uint32_t& pickId);

    #pragma endregion


    // 디버그 하이라이트 (외곽선): actionDebugMask 의 마스크 칸을 켜고 actionDebugHighlight 에 꽂음
    // 외곽선을 두를 물체는 MakeDebugMaskRequest 로 만들어 SendRTB (색은 요청마다 DataBox_RenderDebugColor 로)
    // enable = false 면 두 액션 다 끔
    #pragma region DebugCommand

    struct RenderTransferBox_SetActionDebugHighlight : public RTB
    {
        bool enable = true;

        float width = 4.0f;
        float strength = 1.0f;
        float fill = 0.0f;
    };
    typedef RenderTransferBox_SetActionDebugHighlight RTB_SetActionDebugHighlight, RTB_SetDebugHighlight;

    #pragma endregion
    

    // 기본 제공 파티클 (가산 블렌드 사각형, 방출 모양 3종): 시뮬은 컴퓨트 선계산 칸, 그리기는 반투명 요청
    #pragma region ParticleCommand

    #define RENDER_PARTICLE_STRIDE 64       // 파티클 하나의 바이트 수 (defaultParticle_CS 의 Particle 과 손으로 맞춤)
    #define RENDER_PARTICLE_GROUP 64        // 스레드 그룹 하나가 도는 파티클 수 (버퍼 칸 수는 이 배수)

    struct ParticleBuffer
    {
        std::wstring_view name;
        uint32_t count = 0;         // 파티클 수
    };

    // 파티클 버퍼 (count 는 그룹 배수로 올림), 실패하면 count 0
    ParticleBuffer CreateParticleBuffer(const wchar_t* name, uint32_t count);

    enum Particle_Shape
    {
        Particle_Shape_Cone,        // 한 점에서 emitDir 축 둘레로 coneAngle 만큼 벌어져 나감
        Particle_Shape_Sphere,      // 반지름 (shapeSize.x) 안의 무작위 자리에서 바깥쪽으로
        Particle_Shape_Box,         // 상자 (반 변 길이 shapeSize) 안의 무작위 자리에서 emitDir 방향으로
    };

    // SendRTB 로 전송: actionPreComputes[computeSlot] 에 파티클 시뮬을 꽂음
    // 시간 두 칸은 매 프레임 채워서 다시 보낼 것 (dt 0 이면 멈춤)
    struct RenderTransferBox_SetActionParticle : public RTB
    {
        bool enable = true;
        uint8_t computeSlot = 0;        // actionPreComputes 칸 번호

        ParticleBuffer buffer;

        float dt = 0.0f;                // 이번 프레임에 흐른 시간 (초)
        float time = 0.0f;              // 누적 시간 (난수 시드용, 프레임마다 달라지기만 하면 됨)
        float emitRatio = 1.0f;         // 버퍼 칸 중 순환시킬 비율 (0 = 방출 멈춤, 살아 있던 건 수명대로 사라짐)

        Particle_Shape shape = Particle_Shape_Cone;
        DirectX::XMFLOAT3 emitPos = {0.0f, 0.0f, 0.0f};         // 방출 위치 (월드)
        DirectX::XMFLOAT3 emitDir = {0.0f, 1.0f, 0.0f};         // 방출 방향
        float coneAngle = 0.34f;                                // 축에서 벌어지는 최대 각도 (라디안), Cone 용
        DirectX::XMFLOAT3 shapeSize = {0.0f, 0.0f, 0.0f};       // Sphere: x = 반지름 / Box: 반 변 길이

        DirectX::XMFLOAT3 accel = {0.0f, -3.0f, 0.0f};          // 가속도 (중력 포함)
        float drag = 0.0f;              // 저항: 초당 속도가 줄어드는 비율
        float speedMin = 1.8f;          // 태어날 때의 속도 범위 (초당 이동량)
        float speedMax = 3.0f;
        float lifeMin = 1.0f;           // 수명 범위 (초)
        float lifeMax = 2.0f;
        float sizeMin = 0.02f;          // 태어날 때의 크기 범위 (사각형 반 변 길이)
        float sizeMax = 0.04f;
        float sizeEnd = 1.0f;           // 수명이 끝날 때의 크기 배율 (1 = 그대로)
        DirectX::XMFLOAT3 colorStart = {4.0f, 1.6f, 0.4f};      // 태어날 때의 색 (HDR)
        DirectX::XMFLOAT3 colorEnd = {0.0f, 0.0f, 0.0f};        // 수명이 끝날 때의 색 (가산 블렌드라 검정 = 사라짐)
    };
    typedef RenderTransferBox_SetActionParticle RTB_SetActionParticle, RTB_SetParticle;

    // 버스트용 번호표 버퍼: 방출기마다 칸 하나. 쏘는 프레임에 Reset + RTBCMD_Update_Dynamic
    struct ParticleCounter
    {
        std::wstring_view name;
        uint32_t count = 0;         // 칸 수
    };

    // 실패하면 count 0
    ParticleCounter CreateParticleCounter(const wchar_t* name, uint32_t count);
    bool ResetParticleCounter(const ParticleCounter& counter);

    // SendRTB 로 전송: actionPreComputes[computeSlot] 에 버스트 시뮬을 꽂음 (보낸 프레임에 spawnCount 개가 한꺼번에 태어남)
    // 설명 없는 칸은 RTB_SetParticle 과 같음
    struct RenderTransferBox_SetActionParticleBurst : public RTB
    {
        bool enable = true;
        uint8_t computeSlot = 0;

        ParticleBuffer buffer;
        ParticleCounter counter;
        uint32_t counterIndex = 0;      // 번호표 버퍼에서 쓸 칸

        float dt = 0.0f;
        float time = 0.0f;
        uint32_t spawnCount = 0;        // 이번 프레임에 태어날 개수 (쏜 다음 프레임엔 0 으로)

        Particle_Shape shape = Particle_Shape_Cone;
        DirectX::XMFLOAT3 emitPos = {0.0f, 0.0f, 0.0f};
        DirectX::XMFLOAT3 emitDir = {0.0f, 1.0f, 0.0f};
        float coneAngle = 0.34f;
        DirectX::XMFLOAT3 shapeSize = {0.0f, 0.0f, 0.0f};

        DirectX::XMFLOAT3 accel = {0.0f, -3.0f, 0.0f};
        float drag = 0.0f;
        float speedMin = 1.8f;
        float speedMax = 3.0f;
        float lifeMin = 1.0f;
        float lifeMax = 2.0f;
        float sizeMin = 0.02f;
        float sizeMax = 0.04f;
        float sizeEnd = 1.0f;
        DirectX::XMFLOAT3 colorStart = {4.0f, 1.6f, 0.4f};
        DirectX::XMFLOAT3 colorEnd = {0.0f, 0.0f, 0.0f};
    };
    typedef RenderTransferBox_SetActionParticleBurst RTB_SetActionParticleBurst, RTB_SetParticleBurst;

    // (반투명)파티클 그리기 요청
    // drawProp 0 = 발광 (RESERVED_DRAWPROP_PARTICLE_NAME, 가산 블렌드) / 먼지 = RESERVED_DRAWPROP_PARTICLE_DUST_NAME (색 = 파티클 색 x 받은 빛)
    // texProp 0 = 둥근 점 (0번 칸에 텍스처를 넣은 texProp 을 넘기면 그 텍스처로)
    // 요청에 든 버퍼 id 는 만든 시점 것 (보내기 전에 다시 만들거나 id 를 다시 얻을 것)
    RTB_DrawTP MakeParticleRequest(const ParticleBuffer& buffer, DrawPropID drawProp = 0, TexPropID texProp = 0);

    #pragma endregion


    // 기본 제공 컴퓨트 스키닝: 스킨드 정점을 컴퓨트 선계산 칸에서 미리 변형, 그릴 땐 스태틱 메쉬로 그리기
    #pragma region SkinningCommand

    #define RENDER_SKINNING_GROUP 64                        // 스레드 그룹 하나가 도는 정점 수 (defaultSkinning_CS 와 맞춤)
    #define RENDER_SKINNING_SOURCE_SUFFIX L"|SkinSource"    // 원본 버퍼 이름을 안 넘겼을 때의 기본 이름 접미사

    struct SkinnedMesh
    {
        std::wstring_view name;
        std::wstring_view sourceName;   // 원본 버퍼 이름, 비어 있으면 기본 이름
        uint32_t count = 0;             // 그룹 배수로 올린 정점 수
    };

    // 스킨드 메쉬를 받아 원본 버퍼 / 결과 버퍼 / 결과를 가리키는 메쉬, 실패하면 count 0
    // 메쉬 / 결과 버퍼 = name, 원본 버퍼 = sourceName (안 넘기면 기본 이름), 이름이 하나라도 겹치면 실패
    SkinnedMesh CreateSkinnedMesh(const wchar_t* name, Mesh&& mesh, const wchar_t* sourceName = nullptr);

    // 원본 버퍼의 실제 이름 (넘긴 이름 또는 기본 이름)
    std::wstring GetSkinnedMeshSourceName(const SkinnedMesh& skinned);

    // 원본 정점을 통째로 바꿈 (모프 등). 정점 수는 만들 때와 같을 것 (업데이트 RTB 는 서비스가 같은 프레임에)
    bool UpdateSkinnedMeshVertices(const SkinnedMesh& skinned, const std::vector<VertexSkinned>& vertices);

    // SendRTB 로 전송: actionPreComputes[computeSlot] 에 스키닝을 꽂음 (메쉬 하나가 한 칸)
    // 본 행렬은 서비스가 boneDataId 의 박스 값을 고치면 됨 (재전송 필요 x, 드로우 요청이 아니므로)
    struct RenderTransferBox_SetActionSkinning : public RTB
    {
        bool enable = true;
        uint8_t computeSlot = 0;        // actionPreComputes 칸 번호

        SkinnedMesh mesh;
        DataBoxID boneDataId = 0;       // DtB_3DOptional (본 행렬)
    };
    typedef RenderTransferBox_SetActionSkinning RTB_SetActionSkinning, RTB_SetSkinning;

    #pragma endregion


    // 일반 드로우 요청: 빌트인 요청을 RTB_DrawRequest 로 바꿔서 남는 데이터 칸을 채우거나, 원하는 액션에 직접 보낼 때
    // 액션은 레이어의 필드로 지정 (예: LayerList[0].actionLocalSDWs[3]), 이 경로는 자동 분배 (EarlyZ / GBuffer) 가 없음
    #pragma region RawDrawRequest

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawOPQ& RTB);

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawTP& RTB);

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawSDW& RTB);

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawSC& RTB);

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawPick& RTB);

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawDebug& RTB);

    RTB_DrawRequest MakeDrawRequest(const RTB_DrawDebugMask& RTB);


    // Make~Request: 기본 제공 drawProp 은 알아서 그 용도 drawProp 으로 변환, 직접 만든 drawProp 이면 그 용도 drawProp 을 넘길 것

    // 드로우 요청에서 그림자 요청 만들기
    RTB_DrawSDW MakeShadowRequest(const RTB_DrawOPQ& RTB, DrawPropID shadowDrawProp = 0);

    RTB_DrawSDW MakeShadowRequest(const RTB_DrawTP& RTB, DrawPropID shadowDrawProp = 0);


    // 드로우 요청에서 피킹 요청 만들기 (pickDataId = 그 물체의 DataBox_RenderPickId)
    RTB_DrawPick MakePickRequest(const RTB_DrawOPQ& RTB, DataBoxID pickDataId, DrawPropID pickDrawProp = 0);

    RTB_DrawPick MakePickRequest(const RTB_DrawTP& RTB, DataBoxID pickDataId, DrawPropID pickDrawProp = 0);


    // 드로우 요청에서 디버그 요청 만들기: 그 물체의 메쉬를 와이어프레임으로 한 번 더 (colorId = 색을 담은 DataBox_RenderDebugColor)
    // 직접 만든 drawProp 용: Default_Debug_Wire / Default_Debug_Wire_Skinned
    RTB_DrawDebug MakeDebugRequest(const RTB_DrawOPQ& RTB, DataBoxID colorId, DrawPropID debugDrawProp = 0);

    RTB_DrawDebug MakeDebugRequest(const RTB_DrawTP& RTB, DataBoxID colorId, DrawPropID debugDrawProp = 0);

    // 박스 선 요청: 예약 선 박스 (한 변 1, 중심 원점) 를 generalId 의 월드 행렬로 놓음
    RTB_DrawDebug MakeDebugBoxRequest(DataBoxID generalId, DataBoxID colorId);


    // 드로우 요청에서 디버그 마스크 요청 만들기: 그 물체에 외곽선을 두름 (colorId = 외곽선 색을 담은 DataBox_RenderDebugColor)
    // 직접 만든 drawProp 용: Default_Debug_Fill / Default_Debug_Fill_Skinned, 알파 클립이면 Default_Debug_Fill_Clip / Default_Debug_Fill_Skinned_Clip
    RTB_DrawDebugMask MakeDebugMaskRequest(const RTB_DrawOPQ& RTB, DataBoxID colorId, DrawPropID fillDrawProp = 0);

    RTB_DrawDebugMask MakeDebugMaskRequest(const RTB_DrawTP& RTB, DataBoxID colorId, DrawPropID fillDrawProp = 0);


    void SendRTB(const RTB_DrawRequest& RTB, RTB_ActionDraw& action);

    // 섀도우 요청은 섀도우 액션에만 (다른 종류 액션이면 리포트하고 버림)
    void SendRTB(const RTB_DrawSDW& RTB, RTB_ActionDraw& action);


    // 요청의 dataBoxIds[slot] 이 가리킬 데이터 타입 세팅 (그 액션의 요청 전부에 적용)
    void SetActionDataType(RTB_ActionDraw& action, uint8_t slot, DataBoxTID tid);
    void SetActionDataType(RTB_ActionEdit& action, uint8_t slot, DataBoxTID tid);
    void SetActionDataType(RTB_ActionCompute& action, uint8_t slot, DataBoxTID tid);

    // 액션 출력을 레이아웃에 자동 맞춤, 추가 칸은 한번 더 직접 넣기
    // 텍스처 / 블렌드 / 클리어 설정은 그대로, None 은 레이아웃 값만 바꿈 (Draw 이외 용)
    void SetActionOutputLayout(RTB_ActionDraw& action, Action_OutputLayout layout);

    #pragma endregion


    #pragma region MakeDrawRequest

    // 익히 말하는... 머터리얼
    // 간편 사용 용도, 빌트인 3종 (Opaque / Translucent / Screen) 이 쓰는 속성만 받음
    // 세부 조정은 CreateDrawProp / CreateTexProp 직접 하세요
    struct DrawOption
    {
        DrawProp_CullType cullType = DrawProp_CullType_Back;
        DrawProp_BlendType blendType = DrawProp_BlendType_None;     // Opaque 요청은 None / AlphaClip 만, Translucent 요청은 AlphaClip 불가 (None 이면 Alpha 로)
        bool alphaClipOrTranslucent = false;                        // Opaque 요청에서 켜면 blendType 을 AlphaClip 으로 (컷오프는 DataBox_Render3DGeneral.alphaCutoff)

        VertexType vertexType = VertexType_Static;
        ShaderID VSId = 0;      // 0 이면 기본 제공 셰이더
        ShaderID PSId = 0;      // 동일

        TexID diffuseTexId = RESERVED_TEX_NONE_DIFFUSE_ID;
        TexID normalTexId = RESERVED_TEX_NONE_NORMAL_ID;
        TexID ORMTexId = RESERVED_TEX_NONE_ORM_ID;
        TexID emissionTexId = RESERVED_TEX_NONE_EMISSION_ID;
        TexID flexibleTexId[TEXPROP_SLOT_COUNT - 4] = {0};
    };

    // 그림자는 기본 제공 VS 로 그리는 Static / Skinned 정점만 (섀도우는 뒷면 컬링 고정)
    // 그 외 사용은 리포트, 섀도우 요청의 drawProp 을 직접 채울 것
    // 피킹 요청 (pickRtb) 도 같은 조건, pickDataId 는 받은 뒤 직접 채우기
    bool MakeDrawRequestAndProps(
        DrawOption option, 
        const char* drawPropName, const char* texPropName, 
        RTB_DrawOPQ& rtb,
        MeshID meshId = 0U, DataBoxID generalId = 0U, DataBoxID optionalId = 0U,
        RTB_DrawSDW* shadowRtb = nullptr, RTB_DrawPick* pickRtb = nullptr
    );

    bool MakeDrawRequestAndProps(
        DrawOption option, 
        const char* drawPropName, const char* texPropName, 
        RTB_DrawTP& rtb,
        MeshID meshId = 0U, DataBoxID generalId = 0U, DataBoxID optionalId = 0U,
        RTB_DrawSDW* shadowRtb = nullptr, RTB_DrawPick* pickRtb = nullptr
    );

    bool MakeDrawRequestAndProps(
        DrawOption option, 
        const char* drawPropName, 
        RTB_DrawSC& rtb,
        TexID texId, DataBoxID screenId = 0U
    );

    #pragma endregion


    #pragma region ClearRequests

    // 드로우 요청 비우기 (요청 목록은 서비스가 비우는 계약)
    // 빌트인 파이프라인: SendRTB 로 넣은 요청 종류별로
    void ClearOpaqueDrawRequests(uint8_t layer = 0U);

    void ClearTranslucentDrawRequests(uint8_t layer = 0U);

    void ClearScreenDrawRequests(uint8_t layer = 0U);

    void ClearShadowDrawRequests(uint8_t layer = 0U);       // 섀도우 액션 전부

    void ClearPickDrawRequests(uint8_t layer = 0U);

    void ClearDebugDrawRequests(uint8_t layer = 0U);

    void ClearDebugMaskDrawRequests(uint8_t layer = 0U);

    // 액션을 직접 지정 (SendRTB(요청, 액션) 으로 넣은 것)
    void ClearDrawRequests(RTB_ActionDraw& action);


    // (미구현) 커스텀 파이프라인용: 액션 id 로 지정
    void ClearDrawRequests(ActionID action, uint8_t layer = 0U);


    // 리드백 요청 비우기 (드로우 요청과 같은 계약, 안 비우면 매 프레임 다시 읽음)
    void ClearReadbackRequests();

    #pragma endregion


    // 리소스 이름 바꾸기
    // 없는 이름이거나, 새 이름이 이미 있거나, 예약 리소스면 실패
    #pragma region RenameResource

    bool RenameMesh(std::wstring_view oldName, std::wstring_view newName);

    bool RenameTexture(std::wstring_view oldName, std::wstring_view newName);

    bool RenameComputeBuffer(std::wstring_view oldName, std::wstring_view newName);

    bool RenameDrawProp(std::string_view oldName, std::string_view newName);

    bool RenameTexProp(std::string_view oldName, std::string_view newName);

    #pragma endregion

    #pragma endregion
    


#pragma region Template

template <>
void DataHub::SendRTB<DataHub::RTB_UpdateResources>(const RTB_UpdateResources& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_ReadbackTexture>(const RTB_ReadbackTexture& RTB, uint8_t layer);


template <>
void DataHub::SendRTB<DataHub::RTB_SetCondition>(const RTB_SetCondition& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetCamera>(const RTB_SetCamera& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetGlobalLight>(const RTB_SetGlobalLight& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetTime>(const RTB_SetTime& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetLight>(const RTB_SetLight& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetShadowPreset>(const RTB_SetShadowPreset& RTB, uint8_t layer);


template <>
void DataHub::SendRTB<DataHub::RTB_SetTonemap>(const RTB_SetTonemap& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetFXAA>(const RTB_SetFXAA& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetFXAAQuality>(const RTB_SetFXAAQuality& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetSharpen>(const RTB_SetSharpen& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetDoF>(const RTB_SetDoF& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetGodray>(const RTB_SetGodray& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetRadialBlur>(const RTB_SetRadialBlur& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetGlitch>(const RTB_SetGlitch& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetLens>(const RTB_SetLens& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetFinish>(const RTB_SetFinish& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetSSAO>(const RTB_SetSSAO& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetAOBlur>(const RTB_SetAOBlur& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetFog>(const RTB_SetFog& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetVolumeFog>(const RTB_SetVolumeFog& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetBloom>(const RTB_SetBloom& RTB, uint8_t layer);


template <>
void DataHub::SendRTB<DataHub::RTB_SetShadowCascade>(const RTB_SetShadowCascade& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetShadowLocal>(const RTB_SetShadowLocal& RTB, uint8_t layer);


template <>
void DataHub::SendRTB<DataHub::RTB_SetActionPick>(const RTB_SetActionPick& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetDebugHighlight>(const RTB_SetDebugHighlight& RTB, uint8_t layer);


template <>
void DataHub::SendRTB<DataHub::RTB_SetParticle>(const RTB_SetParticle& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetParticleBurst>(const RTB_SetParticleBurst& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_SetSkinning>(const RTB_SetSkinning& RTB, uint8_t layer);


template <>
void DataHub::SendRTB<DataHub::RTB_DrawOPQ>(const RTB_DrawOPQ& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_DrawTP>(const RTB_DrawTP& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_DrawSC>(const RTB_DrawSC& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_DrawPick>(const RTB_DrawPick& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_DrawDebug>(const RTB_DrawDebug& RTB, uint8_t layer);

template <>
void DataHub::SendRTB<DataHub::RTB_DrawDebugMask>(const RTB_DrawDebugMask& RTB, uint8_t layer);

#pragma endregion

}
