#include "task_queue.h"

#include <algorithm>
#include <utility>

void TaskQueue::Push(std::unique_ptr<ITaskContext> task)
{
	if (task) {
		std::lock_guard<std::mutex> lock(mutex);
		pending.push_back(std::move(task));
	}
}

void TaskQueue::CompleteFrame(unsigned int limit)
{
	for (unsigned int i = 0; i < limit; ++i) {
		std::unique_ptr<ITaskContext> task;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if (pending.empty())
				return;
			task = std::move(pending.front());
			pending.pop_front();
		}
		task->OnCompleted();
	}
}

bool TaskQueue::CompleteOneForOwner(void* owner)
{
	std::unique_ptr<ITaskContext> task;
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = std::find_if(pending.begin(), pending.end(), [owner](const auto& item) {
			return item->GetOwner() == owner;
		});
		if (it == pending.end())
			return false;
		task = std::move(*it);
		pending.erase(it);
	}
	// A callback can enqueue work or close another owner on this thread.
	task->OnCompleted();
	return true;
}

void TaskQueue::CompleteForOwner(void* owner)
{
	while (CompleteOneForOwner(owner)) {}
}

unsigned int TaskQueue::DispatchPending(void* owner)
{
	// Main thread only. Never dispatch unrelated callbacks or let a callback
	// recursively exhaust the queue. Shutdown retains its separate full drain.
	if (!owner || dispatching)
		return 0;
	dispatching = true;
	unsigned int count = 0;
	while (count < 10 && CompleteOneForOwner(owner))
		++count;
	dispatching = false;
	return count;
}
