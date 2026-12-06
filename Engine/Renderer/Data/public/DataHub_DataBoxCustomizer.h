#pragma once

#include "DataHub.h"

#include <memory>
#include <cstddef>
#include <concepts>


namespace Hakko::DataHub
{

    enum DataBoxUploadMode
    {
        DataBoxUploadMode_Constant,
        DataBoxUploadMode_Structured,
        DataBoxUploadMode_None,
    };
    // Structured: 64KB 를 넘는 박스용, 셰이더는 박스 한 칸을 원소 배열로 읽음 (범위 검사 없음)
    // 드로우 데이터 칸 k: DRAW_BUFFER(k) (에딧 확장 칸은 ACTION_EXT_BUFFER(k))
    // 컴퓨트 액션의 액션 데이터: ACTION_DATA_SB
    // 미구현: 드로우 / 에딧 액션의 액션 데이터, 레이어 데이터 (리포트 후 무시됨)

    struct IDtBProvider
    {
        virtual ~IDtBProvider() = default;

        size_t sizeofType = 0;
        void* data = nullptr;
        uint32_t size = 0;
        std::vector<DataBoxID> blankedIdList;
        DataBoxUploadMode uploadMode = DataBoxUploadMode_Constant;

        void* GetData(size_t i) { return static_cast<std::byte*>(data) + i * sizeofType; }

        virtual void ClearData() = 0;
    };
    
    
    template <std::derived_from<DataBox_Custom> CustomDataBox>
    struct DataBoxProvider : public IDtBProvider
    {
        std::vector<CustomDataBox> dataBoxList;

        DataBoxProvider() { sizeofType = sizeof(CustomDataBox); }

        void ClearData() override
        {
            dataBoxList = {};
            blankedIdList = {};
            data = nullptr;
            size = 0;
        }
    };
    

    class DataBoxCustomizer
    {
    private:
        static inline DataBoxTID next_tid = DataBoxType_CustomizableBegin;
        static inline std::vector<std::unique_ptr<IDtBProvider>> providerList;

    public:    
        template <std::derived_from<DataBox_Custom> CustomDataBox>
        static DataBoxTID GetTypeId();

        template <std::derived_from<DataBox_Custom> CustomDataBox>
        static void RegisterCustomDataBox(DataBoxUploadMode uploadMode = DataBoxUploadMode_Constant);

        template <std::derived_from<DataBox_Custom> CustomDataBox>
        static DataBoxID AddDataBox(CustomDataBox&& dataBox);

        template <std::derived_from<DataBox_Custom> CustomDataBox>
        static void RemoveDataBox(DataBoxID dataId);

        static void RemoveDataBox(DataBoxTID tid, DataBoxID dataId);

        template <std::derived_from<DataBox_Custom> CustomDataBox>
        static bool UpdateDataBox(DataBoxID dataId, const CustomDataBox& dataBox);

        // 값 수정용: 받은 리스트의 원소 값은 바로 고쳐 써도 됩니다
        // 길이는 여기서 바꾸지 마세요 (추가 / 삭제는 AddDataBox / RemoveDataBox 로, 프로바이더가 길이와 주소를 따로 들고 있음)
        template <std::derived_from<DataBox_Custom> CustomDataBox>
        static std::vector<CustomDataBox>& GetDataBoxList();

        
        static void ClearAll();


        static IDtBProvider* GetProvider(DataBoxTID tid);
        static DataBoxTID GetProviderCount();
    };
    
}


namespace Hakko::DataHub
{

#pragma region BuiltInTypeId

template <>
inline DataBoxTID DataBoxCustomizer::GetTypeId<DataBox_Render3DGeneral>()
{
    return DataBoxType_DtB_3DGeneral;
}

template <>
inline DataBoxTID DataBoxCustomizer::GetTypeId<DataBox_Render3DOptional>()
{
    return DataBoxType_DtB_3DOptional;
}

template <>
inline DataBoxTID DataBoxCustomizer::GetTypeId<DataBox_Render2DScreen>()
{
    return DataBoxType_DtB_2DScreen;
}

template <>
inline DataBoxTID DataBoxCustomizer::GetTypeId<DataBox_Render2DScreenInstance>()
{
    return DataBoxType_DtB_2DScreenInstance;
}

template <>
inline DataBoxTID DataBoxCustomizer::GetTypeId<DataBox_RenderShadowView>()
{
    return DataBoxType_DtB_ShadowView;
}

template <>
inline DataBoxTID DataBoxCustomizer::GetTypeId<DataBox_RenderEditCustom>()
{
    return DataBoxType_DtB_EditCustom;
}

template <>
inline DataBoxTID DataBoxCustomizer::GetTypeId<DataBox_RenderPickId>()
{
    return DataBoxType_DtB_PickId;
}

template <>
inline DataBoxTID DataBoxCustomizer::GetTypeId<DataBox_RenderDebugColor>()
{
    return DataBoxType_DtB_DebugColor;
}

#pragma endregion


template <std::derived_from<DataBox_Custom> CustomDataBox>
DataBoxTID DataBoxCustomizer::GetTypeId()
{
    static const DataBoxTID tid = next_tid++;
    return tid;
}

template <std::derived_from<DataBox_Custom> CustomDataBox>
void DataBoxCustomizer::RegisterCustomDataBox(DataBoxUploadMode uploadMode)
{
    DataBoxTID tid = GetTypeId<CustomDataBox>();

    if (providerList.size() > tid && providerList[tid] != nullptr)
    {
        DataHub::Internal::PushHubReport(HubReport_Internal, L"[Hub] 데이터박스 이미 등록된 타입");

        if (providerList[tid]->size == 0)
            AddDataBox<CustomDataBox>(CustomDataBox());

        return;
    }
    
    if (providerList.size() <= tid)
        providerList.resize(tid + 1);
    providerList[tid] = std::make_unique<DataBoxProvider<CustomDataBox>>();

    DataBoxProvider<CustomDataBox>* provider = static_cast<DataBoxProvider<CustomDataBox>*>(providerList[tid].get());
    provider->sizeofType = sizeof(CustomDataBox);
    provider->data = provider->dataBoxList.data();
    provider->size = 0;
    provider->uploadMode = uploadMode;

    // 0번은 항상 빈 데이터 (전부 0), 서비스가 넣는 데이터는 1번부터
    AddDataBox<CustomDataBox>(CustomDataBox());
}

template <std::derived_from<DataBox_Custom> CustomDataBox>
DataBoxID DataBoxCustomizer::AddDataBox(CustomDataBox&& dataBox)
{
    DataBoxTID tid = GetTypeId<CustomDataBox>();

    if (providerList.size() <= tid || providerList[tid] == nullptr)
    {
        DataHub::Internal::PushHubReport(HubReport_Contract, L"[Hub] 데이터박스 타입 미등록 (Init 시점에 등록 필요)");
        return 0;
    }

    DataBoxProvider<CustomDataBox>* provider = static_cast<DataBoxProvider<CustomDataBox>*>(providerList[tid].get());
    std::vector<CustomDataBox>& list = provider->dataBoxList;
    std::vector<DataBoxID>& blk = provider->blankedIdList;

    DataBoxID dataId;

    if (blk.size() > 0)
    {
        dataId = blk.back();
        list[dataId] = std::forward<CustomDataBox>(dataBox);
        blk.pop_back();
    }
    else
    {
        dataId = list.size();
        list.push_back(std::forward<CustomDataBox>(dataBox));
    }

    provider->data = provider->dataBoxList.data();
    provider->size = provider->dataBoxList.size();

    return dataId;
}

template <std::derived_from<DataBox_Custom> CustomDataBox>
void DataBoxCustomizer::RemoveDataBox(DataBoxID dataId)
{
    RemoveDataBox(GetTypeId<CustomDataBox>(), dataId);
}

inline void DataBoxCustomizer::RemoveDataBox(DataBoxTID tid, DataBoxID dataId)
{
    if (providerList.size() <= tid || providerList[tid] == nullptr)
    {
        DataHub::Internal::PushHubReport(HubReport_Contract, L"[Hub] 데이터박스 타입 미등록 (Init 시점에 등록 필요)");
        return;
    }

    if (dataId == 0 || dataId >= providerList[tid]->size)
        return;

    providerList[tid]->blankedIdList.push_back(dataId);
}

template <std::derived_from<DataBox_Custom> CustomDataBox>
bool DataBoxCustomizer::UpdateDataBox(DataBoxID dataId, const CustomDataBox& dataBox)
{
    DataBoxTID tid = GetTypeId<CustomDataBox>();

    if (providerList.size() <= tid || providerList[tid] == nullptr)
    {
        DataHub::Internal::PushHubReport(HubReport_Contract, L"[Hub] 데이터박스 타입 미등록 (Init 시점에 등록 필요)");
        return false;
    }

    DataBoxProvider<CustomDataBox>* provider = static_cast<DataBoxProvider<CustomDataBox>*>(providerList[tid].get());

    if (dataId == 0 || dataId >= provider->dataBoxList.size())
    {
        DataHub::Internal::PushHubReport(HubReport_Contract, L"[Hub] UpdateDataBox: 데이터 id 범위 밖 또는 예약 0번 (무시됨)");
        return false;
    }

    provider->dataBoxList[dataId] = dataBox;

    return true;
}

template <std::derived_from<DataBox_Custom> CustomDataBox>
std::vector<CustomDataBox>& DataBoxCustomizer::GetDataBoxList()
{
    DataBoxTID tid = GetTypeId<CustomDataBox>();

    if (providerList.size() <= tid || providerList[tid] == nullptr)
    {
        DataHub::Internal::PushHubReport(HubReport_Contract, L"[Hub] 데이터박스 타입 미등록 (Init 시점에 등록 필요)");
        static std::vector<CustomDataBox> unregistered;
        unregistered.clear();
        return unregistered;
    }
    
    DataBoxProvider<CustomDataBox>* provider = static_cast<DataBoxProvider<CustomDataBox>*>(providerList[tid].get());
    return provider->dataBoxList;
}

inline void DataBoxCustomizer::ClearAll()
{
    for (size_t i = 0; i < providerList.size(); i++)
    {
        if (providerList[i] != nullptr)
            providerList[i]->ClearData();
    }
}


inline IDtBProvider* DataBoxCustomizer::GetProvider(DataBoxTID tid)
{
    if (providerList.size() <= tid)
        return nullptr;

    return providerList[tid].get();
}

inline DataBoxTID DataBoxCustomizer::GetProviderCount()
{
    return (DataBoxTID)providerList.size();
}

#pragma region DataBoxControl

// 데이터박스 추가 / 삭제: Light / ShadowPreset 은 전용 리스트 (특수화), 그 외는 커스터마이저
template <std::derived_from<DataBox> T>
DataBoxID AddDataBox(const T& dataBox)
{
    static_assert(std::derived_from<T, DataBox_Custom>, "Condition / Light 는 전용 경로, 그 외는 DataBox_Custom 상속 필요");
    return DataBoxCustomizer::AddDataBox<T>(T(dataBox));
}

template <>
DataBoxID AddDataBox<DtB_Light>(const DtB_Light& dataBox);

template <>
DataBoxID AddDataBox<DtB_ShadowPreset>(const DtB_ShadowPreset& dataBox);

void RemoveDataBox(DataBoxTID tid, DataBoxID id);

// 데이터박스 값 바꾸기: 한 칸을 통째로 덮어씀 (일부 필드만 / 여러 칸을 고칠 땐 GetDataBoxList 로 직접)
template <std::derived_from<DataBox> T>
bool UpdateDataBox(DataBoxID id, const T& dataBox)
{
    static_assert(std::derived_from<T, DataBox_Custom>, "Condition / Light 는 전용 경로, 그 외는 DataBox_Custom 상속 필요");
    return DataBoxCustomizer::UpdateDataBox<T>(id, dataBox);
}

template <>
bool UpdateDataBox<DtB_Light>(DataBoxID id, const DtB_Light& dataBox);

template <>
bool UpdateDataBox<DtB_ShadowPreset>(DataBoxID id, const DtB_ShadowPreset& dataBox);

#pragma endregion


}
