#pragma once

#include "CheckpointIO.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

using CheckpointSaveOperation = std::function<bool(const std::filesystem::path&, const PrototypeCheckpoint&)>;

struct CheckpointWriteRequest
{
	std::filesystem::path path;
	// nullptr는 삭제 요청이다. 작업 스레드는 World나 게임 컴포넌트를 참조하지 않는다.
	std::shared_ptr<const PrototypeCheckpoint> snapshot;
	std::uint64_t revision = 0;
};

struct CheckpointWriteResult
{
	bool success = false;
	bool cleared = false;
	double milliseconds = 0.0;
};

/** 단일 작업 스레드에서 저장/삭제 순서를 보장한다. 게임 스레드는 스냅샷 복사와 결과 확인만 수행한다. */
class CheckpointWriter
{
public:
	explicit CheckpointWriter(CheckpointSaveOperation operation = WritePrototypeCheckpoint);
	~CheckpointWriter();
	CheckpointWriter(const CheckpointWriter&) = delete;
	CheckpointWriter& operator=(const CheckpointWriter&) = delete;

	/** 실행 중인 쓰기는 유지하고, 연속된 대기 저장 요청은 최신 스냅샷으로 합친다. 종료 후에는 false다. */
	bool Save(const std::filesystem::path& path, const PrototypeCheckpoint& snapshot);
	/** 이전 저장이 끝난 다음 삭제한다. 뒤의 저장 요청으로 삭제를 덮어쓰지 않는다. */
	bool Clear(const std::filesystem::path& path);
	/** 최신 요청의 결과만 반환한다. 이전 플레이의 저장 완료 알림이 새 플레이에 나타나지 않는다. */
	std::optional<CheckpointWriteResult> Poll();
	/** 종료할 때만 호출한다. 남은 저장/삭제를 완료하고 작업 스레드를 정리한다. */
	void Shutdown();

private:
	bool Submit(CheckpointWriteRequest request);
	void Run();

private:
	CheckpointSaveOperation saveOperation;
	std::mutex mutex;
	std::condition_variable wake;
	std::deque<CheckpointWriteRequest> pending;
	std::optional<CheckpointWriteResult> completed;
	std::uint64_t latestRevision = 0;
	bool stopping = false;
	std::thread worker;
};
