#include "CheckpointWriter.h"

#include "BabyDollApplication.h"

#include <chrono>
#include <system_error>
#include <utility>

CheckpointWriter::CheckpointWriter(CheckpointSaveOperation operation)
	: saveOperation(std::move(operation)), worker(&CheckpointWriter::Run, this)
{
}

CheckpointWriter::~CheckpointWriter()
{
	Shutdown();
}

bool CheckpointWriter::Save(const std::filesystem::path& path, const PrototypeCheckpoint& snapshot)
{
	return Submit({path, std::make_shared<const PrototypeCheckpoint>(snapshot)});
}

bool CheckpointWriter::Clear(const std::filesystem::path& path)
{
	return Submit({path, nullptr});
}

std::optional<CheckpointWriteResult> CheckpointWriter::Poll()
{
	std::lock_guard<std::mutex> lock(mutex);
	std::optional<CheckpointWriteResult> result;
	result.swap(completed);
	return result;
}

void CheckpointWriter::Shutdown()
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		stopping = true;
	}
	wake.notify_one();
	if (worker.joinable()) { worker.join(); }
}

bool CheckpointWriter::Submit(CheckpointWriteRequest request)
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (stopping) { return false; }
		request.revision = ++latestRevision;
		completed.reset();
		if (request.snapshot && !pending.empty() && pending.back().snapshot && pending.back().path == request.path)
		{
			pending.back() = std::move(request);
		}
		else { pending.push_back(std::move(request)); }
	}
	wake.notify_one();
	return true;
}

void CheckpointWriter::Run()
{
	for (;;)
	{
		CheckpointWriteRequest request;
		{
			std::unique_lock<std::mutex> lock(mutex);
			wake.wait(lock, [this] { return stopping || !pending.empty(); });
			if (pending.empty()) { return; }
			request = std::move(pending.front());
			pending.pop_front();
		}
		const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
		CheckpointWriteResult result;
		result.cleared = !request.snapshot;
		if (request.snapshot) { result.success = saveOperation(request.path, *request.snapshot); }
		else
		{
			std::error_code error;
			std::filesystem::remove(request.path, error);
			result.success = !error;
		}
		result.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		{
			std::lock_guard<std::mutex> lock(mutex);
			if (request.revision == latestRevision) { completed = result; }
		}
	}
}
