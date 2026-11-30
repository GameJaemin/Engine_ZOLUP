#pragma once

#include "BabyDollApplication.h"
#include "CheckpointWriter.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <future>
#include <thread>
#include <vector>

inline void RunCheckpointWriterTests(const std::filesystem::path& directory, const std::function<void(bool, const char*)>& check)
{
	const std::filesystem::path file = directory / "checkpoint-async.json";
	std::promise<void> entered;
	std::future<void> started = entered.get_future();
	std::promise<void> release;
	const std::shared_future<void> gate = release.get_future().share();
	std::vector<int> writes;
	bool clearedBeforeNewSave = false;
	bool ranOffMainThread = true;
	const std::thread::id mainThread = std::this_thread::get_id();
	CheckpointWriter writer([&](const std::filesystem::path& path, const PrototypeCheckpoint& snapshot)
	{
		ranOffMainThread = ranOffMainThread && std::this_thread::get_id() != mainThread;
		if (writes.empty())
		{
			entered.set_value();
			gate.wait();
		}
		const int marker = static_cast<int>(snapshot.playerPosition.x);
		if (marker == 5) { clearedBeforeNewSave = !std::filesystem::exists(path); }
		writes.push_back(marker);
		return WritePrototypeCheckpoint(path, snapshot);
	});
	PrototypeCheckpoint snapshot;
	snapshot.valid = true;
	snapshot.playerPosition.x = 1.0f;
	const std::chrono::steady_clock::time_point begin = std::chrono::steady_clock::now();
	const bool accepted = writer.Save(file, snapshot);
	const double enqueueMilliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
	check(accepted, "checkpoint snapshot is accepted by the background writer");
	const bool workerBlocked = started.wait_for(std::chrono::seconds(3)) == std::future_status::ready;
	check(workerBlocked && !writer.Poll(), "game thread keeps running while checkpoint disk operation is deliberately blocked");
	snapshot.playerPosition.x = 2.0f;
	writer.Save(file, snapshot);
	snapshot.playerPosition.x = 3.0f;
	writer.Save(file, snapshot);
	writer.Clear(file);
	snapshot.playerPosition.x = 5.0f;
	writer.Save(file, snapshot);
	snapshot.playerPosition.x = 99.0f;
	release.set_value();
	writer.Shutdown();
	check(ranOffMainThread && writes == std::vector<int>{1, 3, 5}, "checkpoint writer copies snapshots and merges only consecutive pending saves");
	check(clearedBeforeNewSave, "new-run deletion stays ordered between old and new checkpoint writes");
	const std::optional<CheckpointWriteResult> result = writer.Poll();
	PrototypeCheckpoint loaded;
	check(result && result->success && !result->cleared && ReadPrototypeCheckpoint(file, loaded) && loaded.playerPosition.x == 5.0f, "shutdown drains writes and reports only the latest completed checkpoint");
	check(!writer.Save(file, snapshot), "closed checkpoint writer rejects new requests");
	CheckpointWriter clearing;
	clearing.Save(file, snapshot);
	clearing.Clear(file);
	clearing.Shutdown();
	check(!std::filesystem::exists(file), "new-play reset cannot resurrect an in-flight old checkpoint");
	CheckpointWriter failing([](const std::filesystem::path&, const PrototypeCheckpoint&) { return false; });
	failing.Save(file, snapshot);
	failing.Shutdown();
	const std::optional<CheckpointWriteResult> failure = failing.Poll();
	check(failure && !failure->success, "background disk failures reach the game thread");
	std::printf("Checkpoint enqueue: %.3f ms; durable write: %.3f ms\n", enqueueMilliseconds, result ? result->milliseconds : -1.0);
}
