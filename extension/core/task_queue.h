#pragma once

#include <deque>
#include <memory>
#include <mutex>

class ITaskContext
{
public:
	virtual ~ITaskContext() = default;
	virtual void OnCompleted() = 0;
	virtual void* GetOwner() { return nullptr; }
};

// Network threads enqueue tasks. Only the game thread dispatches callbacks.
class TaskQueue
{
public:
	void Push(std::unique_ptr<ITaskContext> task);
	void CompleteFrame(unsigned int limit);
	void CompleteForOwner(void* owner);
	unsigned int DispatchPending(void* owner);

private:
	bool CompleteOneForOwner(void* owner);
	bool dispatching = false;
	std::mutex mutex;
	std::deque<std::unique_ptr<ITaskContext>> pending;
};

extern TaskQueue g_TaskQueue;
