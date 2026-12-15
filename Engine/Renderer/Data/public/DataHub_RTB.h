#pragma once

#include "RenderOption.h"
#include "DataHub_Types.h"

// RenderTransferBox: 렌더러로 보내는 데이터 전송 규약 입니다 (드로우 리퀘스트 / 액션 / 레이어)
// Canvas(RT) - Layer(Pipeline) - Action(Pass) - DrawRequest(Data) 순 포함구조


namespace Hakko::DataHub
{

    #pragma region RenderTransferBox

    struct RenderTransferBox
    {
    protected:
        RenderTransferBox() = default;
    };
    typedef RenderTransferBox RTB;


    #pragma region DrawRequest

    #define DRAWREQ_DATABOX_MAX 5
    #define RENDER_OPAQUE_INSTANCE_COUNT_SLOT 4     // 불투명 / 섀도우 요청의 인스턴스 수가 지나가는 데이터 칸 (타입 없는 칸으로 둘 것)

    struct RenderTransferBox_DrawRequest : public RTB
    {
        RenderID renderId;      // RenderIDProvider 확장 클래스를 이용하세요
        MeshID meshId;          // renderId 안의 메쉬 비트는 정렬용, 조회는 여기서
        SubMeshID subMeshId;

        DataBoxID dataBoxIds[DRAWREQ_DATABOX_MAX];
    };
    typedef RenderTransferBox_DrawRequest RTB_DrawRequest;
    

    #pragma region BuiltInRequests

    struct RenderTransferBox_DrawRequestShadow : public RTB
    {
        // 알파(1) psoBody(16) 텍스처조합(16) 메쉬(16) 뎁스(8) 잉여(7)
        bool alphaClip;
        DrawPropID drawProp;
        TexPropID texProp;
        MeshID meshId;
        uint8_t depth;
        uint8_t iid;

        SubMeshID subMeshId;
        DataBoxID generalId;
        DataBoxID optionalId;
        uint32_t instanceCount; // 0 = 그냥 한번 그리기
    };
    typedef RenderTransferBox_DrawRequestShadow RTB_DrawRequestShadow, RTB_DrawSDW;


    struct RenderTransferBox_DrawRequestOpaque : public RTB
    {
        // 알파(1) 레이어(7) psoBody(16) 텍스처조합(16) 메쉬(16) 뎁스(8)
        bool alphaClip;
        uint8_t layer;
        DrawPropID drawProp;
        TexPropID texProp;
        MeshID meshId;
        uint8_t depth;

        SubMeshID subMeshId;
        DataBoxID generalId;
        DataBoxID optionalId;
        uint32_t instanceCount; // 0 = 그냥 한번 그리기
    };
    typedef RenderTransferBox_DrawRequestOpaque RTB_DrawRequestOpaque, RTB_DrawOPQ;

    
    struct RenderTransferBox_DrawRequestTranslucent : public RTB
    {
        // 뎁스(16) psoBody(16) 텍스처조합(16) 인스턴스 수(16)
        uint16_t depth;
        DrawPropID drawProp;
        TexPropID texProp;
        uint16_t instanceCount; // 0 = 그냥 한번 그리기

        MeshID meshId;
        SubMeshID subMeshId;
        DataBoxID generalId;
        DataBoxID optionalId;
        CSBufferID bufferId;    // 컴퓨트 버퍼 (파티클 등) 0 = 없음
    };
    typedef RenderTransferBox_DrawRequestTranslucent RTB_DrawRequestTranslucent, RTB_DrawTP;

    
    struct RenderTransferBox_DrawRequestScreen : public RTB
    {
        // 레이어(32) psoBody(16) 텍스처(16)
        uint32_t layer;         // 작은 값이 아래
        DrawPropID drawProp;
        TexID texture;

        MeshID meshId;          // 0 = 예약 사각형
        SubMeshID subMeshId;
        DataBoxID screenId;
        DataBoxID instanceId;   // DataBox_Render2DScreenInstance, 0 = 없음
        uint32_t instanceCount; // 0 = 그냥 한번 그리기
    };
    typedef RenderTransferBox_DrawRequestScreen RTB_DrawRequestScreen, RTB_DrawSC;


    struct RenderTransferBox_DrawRequestPick : public RTB
    {
        // 알파(1) 레이어(7, 안 씀) psoBody(16) 텍스처조합(16) 메쉬(16) 뎁스(8): 불투명 요청과 같은 배치
        bool alphaClip;
        DrawPropID drawProp;    // 피킹용 drawProp (Default_Pick 계열)
        TexPropID texProp;
        MeshID meshId;
        uint8_t depth;

        SubMeshID subMeshId;
        DataBoxID generalId;
        DataBoxID optionalId;
        DataBoxID pickDataId;   // 그 물체의 DataBox_RenderPickId
    };
    typedef RenderTransferBox_DrawRequestPick RTB_DrawRequestPick, RTB_DrawPick;


    struct RenderTransferBox_DrawRequestDebug : public RTB
    {
        // 알파(1, 안 씀) 레이어(7, 안 씀) psoBody(16) 텍스처조합(16) 메쉬(16) 뎁스(8): 불투명 요청과 같은 배치
        DrawPropID drawProp;    // 디버그용 drawProp (Default_Debug 계열)
        TexPropID texProp;      // 기본 제공 디버그 셰이더는 안 읽음 (직접 만든 셰이더용)
        MeshID meshId;
        uint8_t depth;

        SubMeshID subMeshId;
        DataBoxID generalId;
        DataBoxID optionalId;
        DataBoxID colorId;      // 그 요청의 색 (DataBox_RenderDebugColor)
    };
    typedef RenderTransferBox_DrawRequestDebug RTB_DrawRequestDebug, RTB_DrawDebug;


    struct RenderTransferBox_DrawRequestDebugMask : public RTB
    {
        // 알파(1) 레이어(7, 안 씀) psoBody(16) 텍스처조합(16) 메쉬(16) 뎁스(8): 불투명 요청과 같은 배치
        bool alphaClip;
        DrawPropID drawProp;    // 마스크용 drawProp (Default_Debug_Fill 계열)
        TexPropID texProp;      // 기본 제공 채우기는 Clip 계열만 읽음 (0번 칸 알파)
        MeshID meshId;
        uint8_t depth;

        SubMeshID subMeshId;
        DataBoxID generalId;
        DataBoxID optionalId;
        DataBoxID colorId;      // 그 물체의 외곽선 색 (DataBox_RenderDebugColor)
    };
    typedef RenderTransferBox_DrawRequestDebugMask RTB_DrawRequestDebugMask, RTB_DrawDebugMask;

    #pragma endregion

    #pragma endregion



    #pragma region ResourceCommand

    // 비트 조합 가능 (예: RTBCMD_Upload | RTBCMD_Release_Prop)
    enum RTBCMD_UpdateResource : uint32_t
    {
        RTBCMD_Upload_Resource  = 1 << 0,       // 메쉬 / 텍스처 / 컴퓨트 버퍼 / 링크 / 셰이더
        RTBCMD_Upload_Prop      = 1 << 1,       // drawProp / texProp
        RTBCMD_Update_Resource  = 1 << 2,
        RTBCMD_Update_Prop      = 1 << 3,
        RTBCMD_Release_Resource = 1 << 4,
        RTBCMD_Release_Prop     = 1 << 5,
        RTBCMD_Update_Dynamic   = 1 << 6,       // 동적 리소스의 내용 덮어쓰기 (UpdateDynamicMesh / UpdateDynamicTexture / UpdateDynamicComputeBuffer)

        RTBCMD_Upload  = RTBCMD_Upload_Resource  | RTBCMD_Upload_Prop,
        RTBCMD_Update  = RTBCMD_Update_Resource  | RTBCMD_Update_Prop | RTBCMD_Update_Dynamic,
        RTBCMD_Release = RTBCMD_Release_Resource | RTBCMD_Release_Prop,
    };

    struct RenderTransferBox_UpdateResources : public RTB
    {
        uint32_t command;       // RTBCMD_UpdateResource 조합
    };
    typedef RenderTransferBox_UpdateResources RTB_UpdateResources;


    extern uint32_t flag_updateResources;

    #pragma endregion



    #pragma region ReadbackCommand

    #define RENDER_READBACK_MAX 8

    // 텍스처 한 장을 통째로 CPU 로 복사해달라는 요청, 결과는 몇 프레임 뒤 STB_ReadbackTexture 로 (DataHub_STB.h)
    // 한 프레임에 RENDER_READBACK_MAX 건까지, 2D 한 장의 밉 0 만. DS / 큐브 / 배열 텍스처는 미구현 (리포트 후 무시)
    struct RenderTransferBox_ReadbackTexture : public RTB
    {
        TexID texId;
    };
    typedef RenderTransferBox_ReadbackTexture RTB_ReadbackTexture;


    extern std::vector<RTB_ReadbackTexture> ReadbackRequestList;

    #pragma endregion



    #pragma region Action

    struct Action_Viewport
    {
        float originX;
        float originY;
        float width;
        float height;
        float minZ = 0.0f;
        float maxZ = 1.0f;
    };

    struct Action_Rect
    {
        int32_t originX;
        int32_t originY;
        int32_t width;
        int32_t height;
    };


    #pragma region IOSignature

    // 선행 액션에서 받은 임시 출력 자원의 사용방식
    enum Action_InputType
    {
        Action_InputType_NoConvert = 0,      // 그대로 이어그리기
        Action_InputType_Convert = 0x01,     // 읽기용 변환 (복사 우선)
        Action_InputType_Copy = 0x02,        // 읽기용 복사
        Action_InputType_Detach = 0x04,      // 임시 자원 폐기 (변환, 복사 우선) 후 새 자원으로
        
        Action_InputType_ClearSR = 0x08,     // 이전 임시 SR 폐기

        Action_Input_OrderOnly = Action_InputType_Detach | Action_InputType_ClearSR,     // 순서만 지정 (아무것도 안 받음)

        Action_Input_DrawDefault = Action_InputType_NoConvert,
        Action_Input_EditDefault = Action_InputType_Convert,
        Action_Input_ComputeDefault = Action_Input_OrderOnly,
    };


    #define RENDER_TARGET_MAX 8

    struct Action_Input
    {
        std::array<Action_InputType, RENDER_TARGET_MAX> RTInputType;
        Action_InputType DSInputType;
    };


    enum Action_Output_BlendOption
    {
        Action_Output_BlendOption_ByBlendType,

        Action_Output_BlendOption_ForceNone,
        Action_Output_BlendOption_ForceAlpha,
        Action_Output_BlendOption_ForceAddtive,
        Action_Output_BlendOption_ForceMultiply,
    };

    enum Action_Output_DepthOption
    {
        Action_Output_DepthOption_ByDepthUsage,

        Action_Output_DepthOption_ForceDepthRead,
    };

    // 출력 칸 텍스처 클리어할지 여부. 범위는 액션이 viewport / rect 를 직접 줬으면 그 영역, 아니면 텍스처 전체
    enum Action_Output_LoadOption
    {
        Action_Output_LoadOption_Auto,      // 이번 프레임에 처음 쓰는 액션에서만 클리어 (임시 리소스 / 텍스처 공통)

        Action_Output_LoadOption_Load,      // 그냥 놔둠
        Action_Output_LoadOption_Clear,
    };

    // 출력 레이아웃(ActionDraw 용도): PS가 어느 칸에 뭘 쓰는지, 셰이더 변형 컴파일용
    enum Action_OutputLayout
    {
        OutputLayout_None = 0,      // 매크로/검증 없이 원본 PS 그대로 (Edit / Compute / PP 경로)
        OutputLayout_DepthOnly,     // DS 만, PS 없음 (blendType = AlphaClip 인 drawProp 만 clip 용 PS 가 붙음)
        OutputLayout_Color,         // RT0 = 최종 색 (포워드 / 스크린 / 디버그)
        OutputLayout_ColorId,       // RT0 = 색, RT1 = id (UI / 피킹)
        OutputLayout_GBuffer,       // RT0 알베도, RT1 노멀, RT2 ORM (a = 그림자 프리셋 칸 번호), RT3 이미션 (나머지 a 예약)
        OutputLayout_Id,            // RT0 = id (정수 포맷 텍스처, 피킹)
        OutputLayout_DebugMask,     // RT7 = 하이라이트 마스크 (rgb = 색, a = 덮임, 디버그)

        OutputLayout_Count,
    };

    inline uint8_t OutputLayoutTargetMask(Action_OutputLayout layout)
    {
        switch (layout)
        {
        case OutputLayout_Color:    return 0b0001;
        case OutputLayout_ColorId:  return 0b0011;
        case OutputLayout_GBuffer:  return 0b1111;
        case OutputLayout_Id:       return 0b0001;
        case OutputLayout_DebugMask:    return 0b10000000;
        default:                    return 0;
        }
    }

    // 액션에서 사용할 출력 정보
    struct Action_Output
    {
        std::array<bool, RENDER_TARGET_MAX> useRT = {0};
        std::array<TexID, RENDER_TARGET_MAX> RTTex = {0};     // 0이면 임시 리소스 사용, InputType 적용
        std::array<Action_Output_BlendOption, RENDER_TARGET_MAX> blendOpt = {(Action_Output_BlendOption)0};
        std::array<Action_Output_LoadOption, RENDER_TARGET_MAX> loadOpt = {(Action_Output_LoadOption)0};

        bool useDS = 0;
        TexID DSTex = 0;
        Action_Output_DepthOption depthOpt = {(Action_Output_DepthOption)0};
        Action_Output_LoadOption dsLoadOpt = {(Action_Output_LoadOption)0};

        Action_OutputLayout outputLayout = OutputLayout_None;   // PS 변형 생성용 키 (상기 정보와 일치해야 함)
    };

    #define RENDER_ACTION_NODE_MAX 8    

    struct RenderTransferBox_Action : public RTB
    {
    public:
        std::array<Action_Input, RENDER_ACTION_NODE_MAX> inputs;
        Action_Output output;

        Action_Viewport viewport;
        Action_Rect rect;

        DataBoxTID actionDataBoxTypeId;
        DataBoxID actionDataBoxId;

    protected:
        RenderTransferBox_Action(Action_InputType defaultInput)
        {
            for (auto& node : inputs)
            {
                node.RTInputType.fill(defaultInput);
                node.DSInputType = defaultInput;
            }
            viewport = {};  rect = {};
            actionDataBoxTypeId = 0;    actionDataBoxId = 0;
        }
    };
    typedef RenderTransferBox_Action RTB_Action;    

    typedef uint32_t ActionID;

    #pragma endregion


    #pragma region ActionVariant

    struct RenderTransferBox_ActionDraw : public RTB_Action
    {
        RenderIDType renderIdType;
        std::array<DataBoxTID, DRAWREQ_DATABOX_MAX> dataBoxTypeIds;
        std::vector<RTB_DrawRequest> drawReqList;

        RenderTransferBox_ActionDraw() : RenderTransferBox_Action(Action_Input_DrawDefault)
        {
            output.useRT[0] = true;
            output.useDS = true;
            output.outputLayout = OutputLayout_Color;
            renderIdType = RenderIdType_None;
            dataBoxTypeIds.fill(0);
        }
    };
    typedef RenderTransferBox_ActionDraw RTB_ActionDraw;


    struct RenderTransferBox_ActionEdit : public RTB_Action
    {
        DrawPropID drawProp;
        TexPropID texProp;

        std::array<DataBoxTID, DRAWREQ_DATABOX_MAX> extDataBoxTypeIds;
        std::array<DataBoxID, DRAWREQ_DATABOX_MAX> extDataBoxIds;

        RenderTransferBox_ActionEdit() : RenderTransferBox_Action(Action_Input_EditDefault)
        {
            drawProp = 0;   texProp = 0;
            extDataBoxTypeIds.fill(0);  extDataBoxIds.fill(0);

            // 액션 데이터 기본값 = DataBox_RenderEditCustom 의 0번 (전부 0)
            actionDataBoxTypeId = DataBoxType_DtB_EditCustom;
        }
    };
    typedef RenderTransferBox_ActionEdit RTB_ActionEdit;
    

    enum ActionCompute_Binding_Type
    {
        ActionCompute_Binding_Type_None,
        ActionCompute_Binding_Type_Buffer,
        ActionCompute_Binding_Type_Texture,
    };

    struct ActionCompute_Binding
    {
        ActionCompute_Binding_Type type;
        uint16_t resId;
    };

    #define COMPUTE_BINDING_MAX 4

    struct RenderTransferBox_ActionCompute : public RTB_Action
    {
        ShaderID csId;
        uint32_t dispatchX;
        uint32_t dispatchY;
        uint32_t dispatchZ;

        std::array<ActionCompute_Binding, COMPUTE_BINDING_MAX> writes;
        std::array<ActionCompute_Binding, COMPUTE_BINDING_MAX> reads;

        std::array<DataBoxTID, DRAWREQ_DATABOX_MAX> extDataBoxTypeIds;
        std::array<DataBoxID, DRAWREQ_DATABOX_MAX> extDataBoxIds;

        RenderTransferBox_ActionCompute() : RenderTransferBox_Action(Action_Input_ComputeDefault)
        {
            csId = 0;
            dispatchX = dispatchY = dispatchZ = 0;
            writes.fill({});
            reads.fill({});
            extDataBoxTypeIds.fill(0);  extDataBoxIds.fill(0);
        }
    };
    typedef RenderTransferBox_ActionCompute RTB_ActionCompute;


    enum BuiltinActionType
    {
        BuiltinAction_Background = 0,
    };

    struct RenderTransferBox_ActionBuiltin : public RTB_Action
    {
        BuiltinActionType builtinType;

        RenderTransferBox_ActionBuiltin() : RenderTransferBox_Action(Action_Input_DrawDefault)
        {
            output.useRT[0] = true;
            output.useDS = true;
            output.outputLayout = OutputLayout_Color;
            builtinType = BuiltinAction_Background;
        }
    };
    typedef RenderTransferBox_ActionBuiltin RTB_ActionBuiltin;

    #pragma endregion

    #pragma endregion



    #pragma region Layer

    #define RENDER_LAYER_MAX 8
    #define RENDER_LIGHT_MAX 64
    #define RENDER_SHADOW_PRESET_MAX 16     // 레이어당 그림자 프리셋 칸 수 (8 의 배수)

    #define RENDER_BUILTIN_PRECOMPUTE_BASE_MAX 8
    #define RENDER_BUILTIN_PRECOMPUTE_MAX (RENDER_BUILTIN_PRECOMPUTE_BASE_MAX + RENDER_BUILTIN_PRECOMPUTE_BASE_MAX * RENDER_ACTION_NODE_MAX)
    #define RENDER_BUILTIN_FOG_COMPUTE_MAX 2
    #define RENDER_BUILTIN_LOCAL_SDW_MAX (RENDER_SHADOW_PRESET_MAX * (RENDER_SHADOW_PRESET_LOCAL_MAX + 1))
    #define RENDER_BUILTIN_PP_MAX 16

    #define RENDER_BUILTIN_AO_SLOT 4        // AO 결과가 흐르는 RT 칸 (GBuffer 가 안 쓰는 칸, 포워드 / 디퍼드 공통)
    #define RENDER_BUILTIN_DEBUG_MASK_SLOT 7    // 디버그 마스크가 흐르는 RT 칸 (DebugMask -> DebugHighlight, 맨 끝 칸)
    
    struct Layer_BackGround
    {
        TexID bgTexId;
        float color[4];
    };

    struct Layer_IBL
    {
        TexID specularTexId = 0;
        TexID diffuseTexId = 0;
        TexID brdfLutTexId = 0;
    };

    struct Layer_Viewport
    {
        float originX;
        float originY;
        float width;
        float height;
        float minZ = 0.0f;
        float maxZ = 1.0f;
    };


    // 매크로는 RenderOption.h 에 정의되어 있습니다
    #pragma region LayerPipelineVariant

    #if RENDER_PIPELINE_MODE == RENDER_USE_PIPELINE_BUILTIN

    enum Layer_PipelineType
    {
        Layer_PipelineType_Forward,
        Layer_PipelineType_Deferred,
    };


    struct RenderTransferBox_LayerBuiltIn : public RTB
    {
        Layer_PipelineType pipelineType;

        Layer_BackGround backGround;
        Layer_IBL ibl;
        Layer_Viewport viewport;


        RenderCondition condition;
        std::array<DataBoxID, RENDER_LIGHT_MAX> lights;
        std::array<DataBoxID, RENDER_SHADOW_PRESET_MAX> shadowPresets;      // 그림자 프리셋 칸

        TexID globalShadowTexId;    // 아래 섀도우 액션에서 그린거 여기다 끼우세요
        TexID localShadowTexId;
        TexID volumeTexId;          // 3D 텍스처 자율칸 겸 빌트인 포그용

        TexID compositeTexId;       // 레이어 결과를 합성할 텍스처, 0 이면 백버퍼 (RGBA8_SRGB RT 텍스처 2D 한 장, 텍스처 하나에 레이어 하나)

        DataBoxTID layerDataBoxTid;
        DataBoxID layerDataBoxId;


        std::array<RTB_ActionCompute, RENDER_BUILTIN_PRECOMPUTE_MAX> actionPreComputes;     // 스키닝 / 파티클 시뮬

        RTB_ActionDraw actionEarlyZ;                    // 포워드용
        RTB_ActionDraw actionGBuffer;                   // 디퍼드용

        RTB_ActionEdit actionAO;
        RTB_ActionEdit actionAOBlur;

        std::array<RTB_ActionDraw, RENDER_BUILTIN_CSM_MAX> actionGlobalSDWs;        // CSM
        std::array<RTB_ActionDraw, RENDER_BUILTIN_LOCAL_SDW_MAX> actionLocalSDWs;   // 섀도맵 아틀라스 타일별 그리기

        std::array<RTB_ActionCompute, RENDER_BUILTIN_FOG_COMPUTE_MAX> actionFogComputes;    // 볼륨 포그 계산 (섀도우 뒤, 불투명 앞)

        RTB_ActionDraw actionOPQ;                       // 포워드용
        RTB_ActionEdit actionLighting;                  // 디퍼드용 

        RTB_ActionBuiltin actionBackground;             // OPQ 뒤 고정

        RTB_ActionEdit actionFog;                       // 불투명 + 배경 위에 덧그리는 화면 패스 (포그 등), TP 앞

        RTB_ActionDraw actionTP;

        std::array<RTB_ActionEdit, RENDER_BUILTIN_PP_MAX> actionPPs;

        RTB_ActionDraw actionSC;

        RTB_ActionDraw actionDebug;                     // PP 안 먹는 3D 오버레이 (기즈모 / 와이어 등)

        RTB_ActionDraw actionDebugMask;                 // 하이라이트할 물체를 마스크 칸에 단색으로 그림
        RTB_ActionEdit actionDebugHighlight;            // 마스크 가장자리를 화면 위에 덧그림 (외곽선)

        RTB_ActionDraw actionPick;                      // 피킹용 id 그리기 (다른 액션과 주고받는 것 없음)


        RenderTransferBox_LayerBuiltIn();
    };
    typedef RenderTransferBox_LayerBuiltIn RenderTransferBox_Layer;

    inline RenderTransferBox_LayerBuiltIn::RenderTransferBox_LayerBuiltIn() : 
            backGround({0, {1.0f, 1.0f, 1.0f, 1.0f}}), ibl({0, 0, 0}), viewport(),
            condition(), lights(), shadowPresets(),
            layerDataBoxTid(0), layerDataBoxId(0),
            actionLocalSDWs({}), actionPPs({})
    {
        pipelineType = Layer_PipelineType_Forward;

        layerDataBoxTid = 0;
        layerDataBoxId = 0;

        globalShadowTexId = 0;
        localShadowTexId = 0;
        volumeTexId = 0;

        compositeTexId = 0;

        // 컴퓨트 선계산 (스키닝 / 파티클 시뮬)
        // csId 를 넣어야 노드가 생김
        // 칸끼리 같은 깊이, 서로 실행 순서 없음
        // actionPreComputes[i].inputs[k].RTInputType.fill(Action_Input_OrderOnly);     // Compute 기본값 (선행 없음)
        // actionPreComputes[i].inputs[k].DSInputType = Action_Input_OrderOnly;


        // EarlyZ | GBuffer: 줄의 시작, inputs[k] = PreCompute 칸 전부 (순서만 지정, 아무것도 안 받음)
        for (size_t k = 0; k < RENDER_BUILTIN_PRECOMPUTE_BASE_MAX; k++)
        {
            actionEarlyZ.inputs[k].RTInputType.fill(Action_Input_OrderOnly);
            actionEarlyZ.inputs[k].DSInputType = Action_Input_OrderOnly;
        }
        actionEarlyZ.output.outputLayout = OutputLayout_DepthOnly;
        actionEarlyZ.output.useRT[0] = false;
        // actionEarlyZ.output.useDS = true;                // Draw 기본값
        actionEarlyZ.renderIdType = RenderIdType_Opaque;
        actionEarlyZ.dataBoxTypeIds[0] = DataBoxType_DataBox_Render3DGeneral;
        actionEarlyZ.dataBoxTypeIds[1] = DataBoxType_DataBox_Render3DOptional;

        for (size_t k = 0; k < RENDER_BUILTIN_PRECOMPUTE_BASE_MAX; k++)
        {
            actionGBuffer.inputs[k].RTInputType.fill(Action_Input_OrderOnly);
            actionGBuffer.inputs[k].DSInputType = Action_Input_OrderOnly;
        }
        actionGBuffer.output.outputLayout = OutputLayout_GBuffer;
        // actionGBuffer.output.useRT[0] = true;            // Draw 기본값
        // actionGBuffer.output.useDS = true;
        actionGBuffer.output.useRT[1] = true;
        actionGBuffer.output.useRT[2] = true;
        actionGBuffer.output.useRT[3] = true;
        actionGBuffer.renderIdType = RenderIdType_Opaque;
        actionGBuffer.dataBoxTypeIds[0] = DataBoxType_DataBox_Render3DGeneral;
        actionGBuffer.dataBoxTypeIds[1] = DataBoxType_DataBox_Render3DOptional;


        // AO 포스트 프로세싱은 미리 계산
        // G 노드의 DS (디퍼드면 노멀도) 를 읽어서 AO 칸에, drawProp 을 넣어야 노드가 생김
        // DS 는 읽으면서 다음 노드로 넘김
        actionAO.output.useRT[RENDER_BUILTIN_AO_SLOT] = true;
        actionAO.output.useDS = true;
        actionAO.output.depthOpt = Action_Output_DepthOption_ForceDepthRead;

        actionAOBlur.output.useRT[RENDER_BUILTIN_AO_SLOT] = true;
        actionAOBlur.output.useDS = true;
        actionAOBlur.output.depthOpt = Action_Output_DepthOption_ForceDepthRead;


        // 캐스트 섀도우 맵 기록
        // 섀도우는 기본(임시 리소스 경로) 출력 없음! 쓰려면 섀도우맵 (DS 텍스처) 을 직접 넣고, useDS 를 켜세요
        // 액션 데이터 = DataBox_RenderShadowView (그 패스의 라이트 뷰프로젝션)
        for (auto& action : actionGlobalSDWs)
        {
            action.inputs[0].RTInputType.fill(Action_Input_OrderOnly);
            action.inputs[0].DSInputType = Action_Input_OrderOnly;
            action.output.outputLayout = OutputLayout_DepthOnly;
            action.output.useRT[0] = false;
            action.output.useDS = false;
            action.renderIdType = RenderIdType_Shadow;
            action.actionDataBoxTypeId = DataBoxType_DtB_ShadowView;
            action.dataBoxTypeIds[0] = DataBoxType_DataBox_Render3DGeneral;
            action.dataBoxTypeIds[1] = DataBoxType_DataBox_Render3DOptional;
        }

        for (auto& action : actionLocalSDWs)
        {
            action.inputs[0].RTInputType.fill(Action_Input_OrderOnly);
            action.inputs[0].DSInputType = Action_Input_OrderOnly;
            action.output.outputLayout = OutputLayout_DepthOnly;
            action.output.useRT[0] = false;
            action.output.useDS = false;
            action.renderIdType = RenderIdType_Shadow;
            action.actionDataBoxTypeId = DataBoxType_DtB_ShadowView;
            action.dataBoxTypeIds[0] = DataBoxType_DataBox_Render3DGeneral;
            action.dataBoxTypeIds[1] = DataBoxType_DataBox_Render3DOptional;
        }
        

        // 포그 컴퓨트 (볼륨 포그 계산): 섀도우 줄 뒤, 불투명 (OPQ | Lighting) 앞
        // csId 를 넣어야 노드가 생김, 칸 0 다음에 칸 1 이 돎
        // 섀도우맵 / 조명을 읽는 컴퓨트용, 섀도우맵 텍스처는 reads 에 직접 넣을 것
        // actionFogComputes[i].inputs[0].RTInputType.fill(Action_Input_OrderOnly);     // Compute 기본값 (순서만)
        // actionFogComputes[i].inputs[0].DSInputType = Action_Input_OrderOnly;


        // 포워드 불투명 그리기
        // inputs[0] = EarlyZ (순서만 지정, 아무것도 안 받음)
        actionOPQ.inputs[0].RTInputType.fill(Action_Input_OrderOnly);
        actionOPQ.inputs[0].DSInputType = Action_Input_OrderOnly;
        // inputs[1] = AO 체인 끝 (AO 칸 읽기 + DS 이어 그리기, 나머지 칸은 안 받음)
        actionOPQ.inputs[1].RTInputType.fill(Action_Input_OrderOnly);
        actionOPQ.inputs[1].RTInputType[RENDER_BUILTIN_AO_SLOT] = Action_InputType_Convert;
        actionOPQ.inputs[1].DSInputType = Action_InputType_NoConvert;
        // inputs[2] = 섀도우 줄 / 포그 컴퓨트의 끝 (순서만 지정, 아무것도 안 받음)
        actionOPQ.inputs[2].RTInputType.fill(Action_Input_OrderOnly);
        actionOPQ.inputs[2].DSInputType = Action_Input_OrderOnly;
        // actionOPQ.output.outputLayout = OutputLayout_Color;      // Draw 기본값
        // actionOPQ.output.useRT[0] = true;
        // actionOPQ.output.useDS = true;
        actionOPQ.renderIdType = RenderIdType_Opaque;
        actionOPQ.dataBoxTypeIds[0] = DataBoxType_DataBox_Render3DGeneral;
        actionOPQ.dataBoxTypeIds[1] = DataBoxType_DataBox_Render3DOptional;

        // 디퍼드 라이팅 (Edit)
        // inputs[0] = GBuffer (RT 읽기, DS 는 안 받음)
        actionLighting.inputs[0].DSInputType = Action_Input_OrderOnly;
        // inputs[1] = AO 체인 끝 (AO 칸 읽기 + DS 읽으면서 넘김, 나머지 칸은 안 받음)
        actionLighting.inputs[1].RTInputType.fill(Action_Input_OrderOnly);
        actionLighting.inputs[1].RTInputType[RENDER_BUILTIN_AO_SLOT] = Action_InputType_Convert;
        actionLighting.inputs[1].DSInputType = Action_InputType_Convert;
        // inputs[2] = 섀도우 줄 / 포그 컴퓨트의 끝 (순서만 지정, 아무것도 안 받음)
        actionLighting.inputs[2].RTInputType.fill(Action_Input_OrderOnly);
        actionLighting.inputs[2].DSInputType = Action_Input_OrderOnly;
        actionLighting.output.useRT[0] = true;
        actionLighting.output.useDS = true;
        actionLighting.output.depthOpt = Action_Output_DepthOption_ForceDepthRead;


        // 빌트인 배경 그리기
        // AO 는 OPQ | Lighting 까지만 읽음 (뒤로 안 물려줌)
        actionBackground.inputs[0].RTInputType[RENDER_BUILTIN_AO_SLOT] = Action_Input_OrderOnly;


        // 포그 (Edit): Background 와 TP 사이, drawProp 을 넣어야 노드가 생김
        // inputs[0] = Background (RT 는 이어 그리기, AO 칸은 안 받음, DS 는 읽으면서 다음 노드로 넘김)
        actionFog.inputs[0].RTInputType.fill(Action_InputType_NoConvert);
        actionFog.inputs[0].RTInputType[RENDER_BUILTIN_AO_SLOT] = Action_Input_OrderOnly;
        actionFog.inputs[0].DSInputType = Action_InputType_Convert;
        actionFog.output.useRT[0] = true;
        actionFog.output.useDS = true;
        actionFog.output.depthOpt = Action_Output_DepthOption_ForceDepthRead;


        // 반투명 물체 그리기
        actionTP.inputs[0].RTInputType[RENDER_BUILTIN_AO_SLOT] = Action_Input_OrderOnly;
        // actionTP.inputs[0].RTInputType.fill(Action_InputType_NoConvert);  // Draw 기본값
        // actionTP.output.outputLayout = OutputLayout_Color;
        // actionTP.output.useRT[0] = true;
        // actionTP.output.useDS = true;
        actionTP.renderIdType = RenderIdType_Translucent;
        actionTP.dataBoxTypeIds[0] = DataBoxType_DataBox_Render3DGeneral;
        actionTP.dataBoxTypeIds[1] = DataBoxType_DataBox_Render3DOptional;
        actionTP.dataBoxTypeIds[2] = DataBoxType_CSBuffer;      // 요청의 bufferId (안 채운 요청은 0 = 더미 버퍼)


        // 포스트 프로세싱 체인: drawProp 을 넣어야 노드가 생김, 기본 출력은 RT0
        for (auto& action : actionPPs)
        {
            action.inputs[0].DSInputType = Action_Input_OrderOnly;
            action.output.useRT[0] = true;
        }


        // 스크린 공간 그리기
        // actionSC.inputs[0].RTInputType.fill(Action_InputType_NoConvert);  // Draw 기본값
        actionSC.inputs[1].RTInputType.fill(Action_Input_OrderOnly);
        actionSC.renderIdType = RenderIdType_Screen;
        actionSC.dataBoxTypeIds[0] = DataBoxType_DataBox_Render2DScreen;
        actionSC.dataBoxTypeIds[1] = DataBoxType_DataBox_Render2DScreenInstance;    // 요청의 instanceId (안 채운 요청은 0 = 빈 박스), 인스턴스 수는 칸 RENDER_SCREEN_INSTANCE_COUNT_SLOT


        // 디버그 그리기 (PP 안 먹는 3D 오버레이): inputs[0] = SC (RT0 / DS 이어 그리기)
        // 요청의 데이터 칸 2 = DataBox_RenderDebugColor (그 요청의 색)
        // actionDebug.inputs[0].RTInputType.fill(Action_InputType_NoConvert);  // Draw 기본값
        // actionDebug.output.outputLayout = OutputLayout_Color;
        // actionDebug.output.useRT[0] = true;
        // actionDebug.output.useDS = true;
        actionDebug.renderIdType = RenderIdType_Opaque;
        actionDebug.dataBoxTypeIds[0] = DataBoxType_DataBox_Render3DGeneral;
        actionDebug.dataBoxTypeIds[1] = DataBoxType_DataBox_Render3DOptional;
        actionDebug.dataBoxTypeIds[2] = DataBoxType_DataBox_RenderDebugColor;


        // 디버그 마스크 그리기: inputs[0] = Debug (순서만 지정, 아무것도 안 받음), DS 없음 (가려진 물체도 마스크에 그려짐)
        // 피킹처럼 기본 출력 없음! useRT[RENDER_BUILTIN_DEBUG_MASK_SLOT] 을 켜면 임시 리소스에 그림
        // 요청의 데이터 칸 2 = DataBox_RenderDebugColor (그 물체의 외곽선 색), drawProp 은 Default_Debug_Fill 계열
        actionDebugMask.inputs[0].RTInputType.fill(Action_Input_OrderOnly);
        actionDebugMask.inputs[0].DSInputType = Action_Input_OrderOnly;
        actionDebugMask.output.outputLayout = OutputLayout_DebugMask;
        actionDebugMask.output.useRT[0] = false;
        actionDebugMask.output.useDS = false;
        actionDebugMask.output.blendOpt[RENDER_BUILTIN_DEBUG_MASK_SLOT] = Action_Output_BlendOption_ForceNone;
        actionDebugMask.renderIdType = RenderIdType_Opaque;
        actionDebugMask.dataBoxTypeIds[0] = DataBoxType_DataBox_Render3DGeneral;
        actionDebugMask.dataBoxTypeIds[1] = DataBoxType_DataBox_Render3DOptional;
        actionDebugMask.dataBoxTypeIds[2] = DataBoxType_DataBox_RenderDebugColor;


        // 디버그 하이라이트 (Edit): 레이어의 맨 끝, drawProp 을 넣어야 노드가 생김
        // inputs[0] = Debug (RT0 이어 그리기), inputs[1] = DebugMask (마스크 칸만 읽음)
        // 기본 제공 Default_Debug_Highlight drawProp 의 액션 데이터 (DataBox_RenderEditCustom): values[0] 폭 (픽셀) / [1] 진하기 / [2] 안쪽 덮기
        actionDebugHighlight.inputs[0].RTInputType.fill(Action_InputType_NoConvert);
        actionDebugHighlight.inputs[0].DSInputType = Action_Input_OrderOnly;
        actionDebugHighlight.inputs[1].RTInputType.fill(Action_Input_OrderOnly);
        actionDebugHighlight.inputs[1].RTInputType[RENDER_BUILTIN_DEBUG_MASK_SLOT] = Action_InputType_Convert;
        actionDebugHighlight.inputs[1].DSInputType = Action_Input_OrderOnly;
        actionDebugHighlight.output.useRT[0] = true;
        actionDebugHighlight.output.blendOpt[0] = Action_Output_BlendOption_ForceAlpha;


        // 피킹용 id 그리기: inputs[k] = PreCompute 칸 전부 (순서만 지정, 아무것도 안 받음)
        // 섀도우처럼 기본 출력 없음! id 텍스처 (정수 포맷 RT) 와 DS 텍스처를 직접 넣고, useRT[0] / useDS 를 켜세요
        // 요청의 데이터 칸 2 = DataBox_RenderPickId (그 물체의 id)
        for (size_t k = 0; k < RENDER_BUILTIN_PRECOMPUTE_BASE_MAX; k++)
        {
            actionPick.inputs[k].RTInputType.fill(Action_Input_OrderOnly);
            actionPick.inputs[k].DSInputType = Action_Input_OrderOnly;
        }
        actionPick.output.outputLayout = OutputLayout_Id;
        actionPick.output.useRT[0] = false;
        actionPick.output.useDS = false;
        actionPick.output.blendOpt[0] = Action_Output_BlendOption_ForceNone;
        actionPick.renderIdType = RenderIdType_Opaque;
        actionPick.dataBoxTypeIds[0] = DataBoxType_DataBox_Render3DGeneral;
        actionPick.dataBoxTypeIds[1] = DataBoxType_DataBox_Render3DOptional;
        actionPick.dataBoxTypeIds[2] = DataBoxType_DataBox_RenderPickId;
    }
    

    #elif RENDER_PIPELINE_MODE == RENDER_USE_PIPELINE_CUSTOM
    
    struct RenderTransferBox_LayerCustom : public RTB
    {
        Layer_BackGround backGround;
        Layer_IBL ibl;
        Layer_Viewport viewport;

        RenderCondition condition;
        std::array<DataBoxID, RENDER_LIGHT_MAX> lights;
        std::array<DataBoxID, RENDER_SHADOW_PRESET_MAX> shadowPresets;

        TexID globalShadowTexId;
        TexID localShadowTexId;
        TexID volumeTexId;

        TexID compositeTexId;

        DataBoxTID layerDataBoxTid;
        DataBoxID layerDataBoxId;


        std::vector<std::array<ActionID, RENDER_ACTION_NODE_MAX>> actionNodeList;       // 아래 리스트와 일대일대응, 본인의 선행 노드를 가리킴
        std::vector<std::variant<RTB_ActionDraw, RTB_ActionEdit, RTB_ActionCompute, RTB_ActionBuiltin>> actionList;    // 0번 빈칸 (Base)

        RenderTransferBox_LayerCustom() : 
            backGround({0, {1.0f, 1.0f, 1.0f, 1.0f}}), ibl({0, 0, 0}), viewport(),
            condition(), lights(), shadowPresets(), compositeTexId(0),
            layerDataBoxTid(0), layerDataBoxId(0), actionNodeList(1), actionList(1) {}
    };
    typedef RenderTransferBox_LayerCustom RenderTransferBox_Layer;

    #endif

    #pragma endregion


    typedef RenderTransferBox_Layer RTB_Layer;

    extern std::vector<RTB_Layer> LayerList;

    #pragma endregion

    #pragma endregion

}
