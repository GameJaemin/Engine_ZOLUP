#include "BabyDollApplication.h"
#include "ContentSceneState.h"
#include "CheckpointIO.h"
#include "CheckpointWriter.h"
#include "HandInventoryComponent.h"
#include "TraversalComponent.h"
#include "PlayerMoveComponent.h"
#include "Paths.h"
#include "Core/Log.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

void BabyDollApplication::ClearCheckpointFile()
{
	if(contentScene && contentScene->testing)return;
	std::filesystem::path path;
	if (checkpointWriter && Paths::GetAbsolutePath(CheckpointPath(),path)) { checkpointWriter->Clear(path); }
}

void BabyDollApplication::SaveCheckpoint(bool writeDisk)
{
	if (player->GetMode()!=PlayerMode::Moving) { return; }
	checkpoint.contentRevision=contentScene?contentScene->contentRevision:"";
	// 세이브 포인트 이름은 CommitScenarioCheckpoint가 이어하기 저장 뒤에 채운다.
	checkpoint.label.clear();
	checkpoint.facingYaw=player->GetYaw();
	checkpoint.playerPosition=player->GetPosition(); checkpoint.monsterPosition=brain->GetPosition(); checkpoint.valid=true;
	checkpoint.progress=progress; checkpoint.hands=inventory->Capture(); if (exitDoor) { checkpoint.door=exitDoor->state; } checkpoint.playerLastFoot=player->GetLastFoot();
	checkpoint.monster=brain->Capture(); checkpoint.heart=heart->Capture(); checkpoint.soundSequence=hearing->GetSequence();
	checkpoint.tables.clear();for(const HideTableComponent* table:tables)checkpoint.tables.push_back(table->Capture()); checkpoint.props=physicsProps.Capture(*world);
	checkpoint.gameplay=CaptureContentGameplay();
	if(levelScenario)checkpoint.scenarioState=levelScenario->Encode();
	// 온라인 판의 체크포인트는 두 PC 메모리에만 둔다. 각자의 로컬 저장을 덮어쓰지 않는다.
	if(!writeDisk||online)return;
	std::filesystem::path path;
	if (checkpointWriter && Paths::GetAbsolutePath(CheckpointPath(),path) && checkpointWriter->Save(path,checkpoint)) { savedRunCleared=false; toast="진행을 저장하는 중이다"; toastTime=2.0f; }
	else { Log::Write(LogLevel::Error,"BabyDoll","Checkpoint is kept in memory; disk write failed"); }
}

bool BabyDollApplication::LoadCheckpoint(const std::string& file)
{
	std::filesystem::path path; PrototypeCheckpoint candidate;
	if (!Paths::GetAbsolutePath(file,path)||!ReadPrototypeCheckpoint(path,candidate)) { return false; }
	if (contentScene && candidate.contentRevision!=contentScene->contentRevision)return false;
	GameplaySpace restoredSpace=space;
    if(contentScene)
    {
        if(candidate.gameplay.size()!=contentScene->gameplay.size())return false;
        for(const auto& binding:contentScene->gameplay)
        {
            const auto state=std::find_if(candidate.gameplay.begin(),candidate.gameplay.end(),[&](const auto& row){return row.id==binding.item.id;});if(state==candidate.gameplay.end())return false;
            if(binding.door&&binding.obstacle<restoredSpace.obstacles.size())restoredSpace.obstacles[binding.obstacle].enabled=state->door.opening<0.999f;
            if(binding.table>=0&&binding.obstacle<restoredSpace.obstacles.size())restoredSpace.obstacles[binding.obstacle].enabled=!state->hiding.broken;
        }
    }
    if (candidate.tables.size()!=tables.size()||candidate.props.size()!=physicsProps.GetCount() || !restoredSpace.IsFree(candidate.playerPosition,config.playerRadius,config.playerHeight)
		||!restoredSpace.GroundHeight(candidate.playerPosition,candidate.playerPosition.y)||candidate.heart.bpm<config.heartRest||candidate.heart.bpm>config.heartMaximum) { return false; }
	checkpoint=std::move(candidate); if(contentScene&&!checkpoint.checkpointID.empty())contentScene->activatedCheckpoints.insert(checkpoint.checkpointID); RestoreCheckpoint(); return true;
}

const char* BabyDollApplication::MoveToDevCheckpoint(const std::string& file)
{
	if (!levelScenario || !contentScene || OnlineActive())
	{
		return "현재 세션에서는 체크포인트 위치로 이동할 수 없습니다.";
	}
	if (player->GetMode() != PlayerMode::Moving || traversal->IsActive() || respawnWaiting ||
		levelTransition.Active() || levelScenario->ride > 0)
	{
		return "플레이어를 자유롭게 움직일 수 있을 때 다시 시도하세요.";
	}

	std::filesystem::path path;
	PrototypeCheckpoint saved;
	if (!Paths::GetAbsolutePath(file, path) || !ReadPrototypeCheckpoint(path, saved))
	{
		return "체크포인트 파일을 읽을 수 없습니다.";
	}
	if (saved.contentRevision != contentScene->contentRevision)
	{
		return "현재 맵 버전에서 저장된 체크포인트가 아닙니다.";
	}

	physicsProps.SyncSpace(*world, space);
	const Vector3& position = saved.playerPosition;
	if (!space.IsFree(position, config.playerRadius, config.playerHeight))
	{
		return "체크포인트 도착점이 막혀 있어 이동할 수 없습니다.";
	}
	const auto ground = space.GroundHeight(position, position.y);
	if (!ground || std::abs(*ground - position.y) > 1.0f)
	{
		return "체크포인트 도착점에 발을 디딜 바닥이 없습니다.";
	}

	ApplyPlayerPlacement(position, saved.facingYaw);
	return nullptr;
}

std::string BabyDollApplication::DevCheckpointFolder() const
{
	return "Binaries/BabyDollSave/save-points-" + contentScene->contentRevision;
}

void BabyDollApplication::SaveDevCheckpoint()
{
	if (!devCheckpointWriter || !contentScene || online || checkpoint.label.empty()) { return; }
	// 파일 이름은 이름(label)의 FNV-1a 해시다. 같은 이름의 지점은 같은 파일을 덮어쓴다.
	std::uint64_t hash = 1469598103934665603ull;
	for (const unsigned char c : checkpoint.label) { hash = (hash ^ c) * 1099511628211ull; }
	char name[32];
	std::snprintf(name, sizeof(name), "/%016llx.json", static_cast<unsigned long long>(hash));
	std::filesystem::path path;
	// 목록은 파일 쓰기가 끝난 뒤(Update의 Poll) 다시 읽는다.
	if (Paths::GetAbsolutePath(DevCheckpointFolder() + name, path)) { devCheckpointWriter->Save(path, checkpoint); }
}

void BabyDollApplication::RefreshDevCheckpoints()
{
	devCheckpointsDirty = false;
	devCheckpoints.clear();
	std::filesystem::path folder;
	std::error_code error;
	if (!contentScene || !Paths::GetAbsolutePath(DevCheckpointFolder(), folder) || !std::filesystem::is_directory(folder, error)) { return; }
	// 지난 순서대로 보이도록 마지막으로 쓴 시각으로 정렬한다.
	std::vector<std::pair<std::filesystem::file_time_type, DevCheckpointSlot>> found;
	for (const auto& entry : std::filesystem::directory_iterator(folder, error))
	{
		PrototypeCheckpoint saved;
		if (entry.path().extension() != ".json" || !ReadPrototypeCheckpoint(entry.path(), saved) || saved.label.empty()) { continue; }
		found.push_back({ entry.last_write_time(error), { saved.label, DevCheckpointFolder() + "/" + entry.path().filename().string() } });
	}
	std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
	for (auto& [time, slot] : found) { devCheckpoints.push_back(std::move(slot)); }
}
