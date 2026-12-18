#include "core/task_queue.h"

#include <atomic>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
class Callback final : public ITaskContext
{
public:
	Callback(void* owner, std::function<void()> run) : owner(owner), run(std::move(run)) {}
	void* GetOwner() override { return owner; }
	void OnCompleted() override { run(); }

private:
	void* owner;
	std::function<void()> run;
};

void Check(bool passed, const char* message)
{
	if (!passed)
		throw std::runtime_error(message);
}

void FrameLimit()
{
	TaskQueue queue;
	std::vector<int> calls;
	queue.Push(nullptr);
	for (int i = 0; i < 12; ++i)
		queue.Push(std::make_unique<Callback>(nullptr, [&, i] { calls.push_back(i); }));

	queue.CompleteFrame(0);
	Check(calls.empty(), "Zero budget dispatched a callback");
	queue.CompleteFrame(10);
	Check(calls.size() == 10, "Frame exceeded or missed its budget");
	queue.CompleteFrame(10);
	queue.CompleteFrame(10);
	Check(calls.size() == 12, "Lost or repeated callbacks");
	for (int i = 0; i < 12; ++i)
		Check(calls[i] == i, "Frame callbacks out of order");
}

void OwnerCallbacks()
{
	TaskQueue queue;
	int client, server;
	std::string calls;
	auto record = [&](void* owner, char id) {
		queue.Push(std::make_unique<Callback>(owner, [&, id] { calls += id; }));
	};
	record(nullptr, 'H');
	queue.Push(std::make_unique<Callback>(&client, [&] {
		calls += 'A';
		record(&client, 'C');
		queue.CompleteForOwner(&server);
	}));
	record(&server, 'S');
	record(&client, 'B');
	record(nullptr, 'I');

	queue.CompleteForOwner(&client);
	Check(calls == "ASBC", "Nested close lost, duplicated or reordered owner callbacks");
	queue.CompleteForOwner(&client);
	queue.CompleteFrame(10);
	Check(calls == "ASBCHI", "Unrelated tasks lost their original order");
}

void SleepingServer()
{
	TaskQueue queue;
	int server, other;
	std::string calls;
	queue.Push(std::make_unique<Callback>(&other, [&] { calls += 'X'; }));
	for (int i = 0; i < 12; ++i) {
		queue.Push(std::make_unique<Callback>(&server, [&, i] {
			calls += static_cast<char>('a' + i);
			Check(queue.DispatchPending(&server) == 0, "recursive dispatch");
		}));
	}
	Check(queue.DispatchPending(nullptr) == 0, "missing owner");
	Check(queue.DispatchPending(&server) == 10 && calls == "abcdefghij", "pulse budget or order");
	Check(queue.DispatchPending(&server) == 2 && calls == "abcdefghijkl", "second pulse");
	Check(queue.DispatchPending(&server) == 0, "duplicate delivery");
	queue.CompleteFrame(1);
	Check(calls == "abcdefghijklX", "unrelated callback");
}

void ConcurrentProducers()
{
	TaskQueue queue;
	std::atomic<int> finished{0};
	int next[2] = {};
	auto produce = [&](int producer) {
		for (int i = 0; i < 256; ++i) {
			queue.Push(std::make_unique<Callback>(nullptr, [&, producer, i] {
				Check(next[producer]++ == i, "Producer callbacks lost FIFO order");
			}));
		}
		++finished;
	};
	std::thread first(produce, 0);
	std::thread second(produce, 1);
	while (finished.load() < 2) {
		queue.CompleteFrame(10);
		std::this_thread::yield();
	}
	first.join();
	second.join();
	queue.CompleteFrame(512);
	Check(next[0] == 256 && next[1] == 256, "Missing producer callbacks");
}

void PendingDestruction()
{
	int calls = 0;
	auto lifetime = std::make_shared<int>(0);
	std::weak_ptr<int> watch = lifetime;
	{
		TaskQueue queue;
		queue.Push(std::make_unique<Callback>(nullptr, [&, lifetime] { ++calls; }));
		lifetime.reset();
		Check(!watch.expired(), "Pending task released too early");
	}
	Check(watch.expired() && calls == 0, "Pending task leaked or ran on destruction");
}
} // namespace

int main(int argc, char** argv)
{
	if (argc != 2)
		return 2;
	const std::string scenario = argv[1];
	try {
		if (scenario == "frame_limit") FrameLimit();
		else if (scenario == "owner_callbacks") { OwnerCallbacks(); SleepingServer(); }
		else if (scenario == "concurrent_producers") ConcurrentProducers();
		else if (scenario == "pending_destruction") PendingDestruction();
		else return 2;
	} catch (const std::exception& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
