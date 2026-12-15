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

void BabyDollApplication::ClearCheckpointFile()
{
	if(contentScene && contentScene->testing)return;
	std::filesystem::path path;
	if (checkpointWriter && Paths::GetAbsolutePath(CheckpointPath(),path)) { checkpointWriter->Clear(path); }
}

void BabyDollApplication::SaveCheckpoint(bool writeDisk)
{
	if (player->GetMode()!=PlayerMode::Moving) { return; }
	checkpoint.contentRevision=contentScene?ContentFingerprint(contentScene->document):"";
	checkpoint.facingYaw=player->GetYaw();
	checkpoint.playerPosition=player->GetPosition(); checkpoint.monsterPosition=brain->GetPosition(); checkpoint.valid=true;
	checkpoint.progress=progress; checkpoint.hands=inventory->Capture(); if (exitDoor) { checkpoint.door=exitDoor->state; } checkpoint.playerLastFoot=player->GetLastFoot();
	checkpoint.monster=brain->Capture(); checkpoint.heart=heart->Capture(); checkpoint.soundSequence=hearing->GetSequence();
	checkpoint.tables.clear();for(const HideTableComponent* table:tables)checkpoint.tables.push_back(table->Capture()); checkpoint.props=physicsProps.Capture(*world);
	checkpoint.gameplay=CaptureContentGameplay();
	if(levelScenario)
	{
		// Lights shattered by a scripted event (lightsout|, the TRG01_08 glass
		// step in the special exhibition) stay dark for this run, but a restart
		// from the checkpoint begins with them lit again. The event that broke
		// them is already done (its trigger fired), so they do not go out again.
		LevelScenario saved=*levelScenario;
		std::erase_if(saved.flags,[](const auto& flag){return flag.first.starts_with("lightsout:");});
		checkpoint.scenarioState=saved.Encode();
	}
	// 온라인 판의 체크포인트는 두 PC 메모리에만 둔다. 각자의 로컬 저장을 덮어쓰지 않는다.
	if(!writeDisk||online)return;
	std::filesystem::path path;
	if (checkpointWriter && Paths::GetAbsolutePath(CheckpointPath(),path) && checkpointWriter->Save(path,checkpoint)) { toast="진행을 저장하는 중이다"; toastTime=2.0f; }
	else { Log::Write(LogLevel::Error,"BabyDoll","Checkpoint is kept in memory; disk write failed"); }
}

bool BabyDollApplication::LoadCheckpoint()
{
	std::filesystem::path path; PrototypeCheckpoint candidate;
	if (!Paths::GetAbsolutePath(CheckpointPath(),path)||!ReadPrototypeCheckpoint(path,candidate)) { return false; }
	if (contentScene && candidate.contentRevision!=ContentFingerprint(contentScene->document))return false;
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
