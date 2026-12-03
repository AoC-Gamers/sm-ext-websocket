// Minimal implementations of the SourceMod services used by WebSocket callbacks.
// Unexpected SDK calls fail the test instead of silently returning a default.
#pragma once
#include "websocket/ws_client.h"
#include "websocket/ws_server.h"
#include "http/http_request.h"
#include <cstdarg>

#include <cstdlib>
#include <functional>
#include <map>
#include <stdexcept>
#include <variant>
#include <vector>

using Arguments = std::vector<std::variant<cell_t, std::string, std::vector<cell_t>>>;

class RecordingForward final : public IChangeableForward
{
public:
	std::vector<Arguments> calls;
	std::vector<ParamType> signature;
	bool bound = true;
	std::function<void(const Arguments&)> onExecute;
	unsigned int GetFunctionCount() override { return bound ? 1 : 0; }
	int PushCell(cell_t cell) override { arguments.emplace_back(cell); return 0; }
	int PushString(const char* text) override { arguments.emplace_back(text); return 0; }
	int Execute(cell_t*, IForwardFilter*) override {
		calls.emplace_back();
		calls.back().swap(arguments);
		if (onExecute)
			onExecute(calls.back());
		return 0;
	}

	const char* GetForwardName() override { return "loopback"; }
	ExecType GetExecType() override { return ET_Ignore; }
	int PushArray(cell_t* data, unsigned int size, int) override {
		arguments.emplace_back(std::vector<cell_t>(data, data + size));
		return 0;
	}
	int PushCellByRef(cell_t*, int) override { std::abort(); }
	int PushFloat(float) override { std::abort(); }
	int PushFloatByRef(float*, int) override { std::abort(); }
	int PushStringEx(char*, size_t, int, int) override { std::abort(); }
	void Cancel() override { std::abort(); }
	bool RemoveFunction(IPluginFunction*) override { std::abort(); }
	unsigned int RemoveFunctionsOfPlugin(IPlugin*) override { std::abort(); }
	bool AddFunction(IPluginFunction* fn) override {
		bound = fn != nullptr;
		return bound;
	}
	bool AddFunction(IPluginContext*, funcid_t) override { std::abort(); }
	bool RemoveFunction(IPluginContext*, funcid_t) override { std::abort(); }
#if SMINTERFACE_EXTENSIONAPI_VERSION >= 11
	int PushInt64(int64_t) override { std::abort(); }
	int Execute(const sp::CallArgs&, cell_t*, IForwardFilter*) override { std::abort(); }
#endif
private:
	Arguments arguments;
};

class TestExtension final : public IExtension
{
public:
	IdentityToken_t* GetIdentity() override { return nullptr; }
	bool IsLoaded() override { std::abort(); }
	IExtensionInterface* GetAPI() override { std::abort(); }
	const char* GetFilename() override { std::abort(); }
	ITERATOR* FindFirstDependency(IExtension**, SMInterface**) override { std::abort(); }
	bool FindNextDependency(ITERATOR*, IExtension**, SMInterface**) override { std::abort(); }
	void FreeDependencyIterator(ITERATOR*) override { std::abort(); }
	bool IsRunning(char*, size_t) override { std::abort(); }
	bool IsExternal() override { std::abort(); }
};

class TestForwards final : public IForwardManager
{
public:
	std::map<IForward*, std::unique_ptr<RecordingForward>> owned;
	void ReleaseForward(IForward* forward) override { owned.erase(forward); }
	IForward* CreateForward(const char*, ExecType, unsigned int, const ParamType*, ...) override { std::abort(); }
	IChangeableForward* CreateForwardEx(const char*, ExecType type, int count, const ParamType* types, ...) override {
		if (type != ET_Ignore || types)
			std::abort();
		auto forward = std::make_unique<RecordingForward>();
		forward->bound = false;
		va_list args;
		va_start(args, types);
		for (int i = 0; i < count; ++i)
			forward->signature.push_back(static_cast<ParamType>(va_arg(args, int)));
		va_end(args);
		auto* result = forward.get();
		owned.emplace(result, std::move(forward));
		return result;
	}
	IForward* FindForward(const char*, IChangeableForward**) override { std::abort(); }
};

class TestHandles final : public IHandleSys
{
public:
	std::vector<Handle_t> released;
	std::map<HandleType_t, IHandleTypeDispatch*> types;
	WebSocketClient& Client(Handle_t handle) const { return RequireObject<WebSocketClient>(handle, g_htWsClient); }
	WebSocketServer& Server(Handle_t handle) const { return RequireObject<WebSocketServer>(handle, g_htWsServer); }
	HttpRequest& Request(Handle_t handle) const { return RequireObject<HttpRequest>(handle, g_htHttp); }

	Handle_t CreateHandleEx(HandleType_t type, void* object, const HandleSecurity*, const HandleAccess*, HandleError* error) override {
		if (!object || !types.count(type))
			throw std::runtime_error("Unexpected handle type or object");
		const auto handle = ++next;
		objects.emplace(handle, std::make_pair(type, object));
		*error = HandleError_None;
		return handle;
	}
	HandleError ReadHandle(Handle_t handle, HandleType_t type, const HandleSecurity*, void** out) override {
		*out = Object(handle, type);
		return *out ? HandleError_None : HandleError_Type;
	}
	HandleError FreeHandle(Handle_t handle, const HandleSecurity*) override {
		auto entry = objects.extract(handle);
		if (!entry)
			throw std::runtime_error("Unknown handle");
		const auto [type, object] = entry.mapped();
		types.at(type)->OnHandleDestroy(type, object);
		released.push_back(handle);
		return HandleError_None;
	}

	HandleType_t CreateType(const char*, IHandleTypeDispatch* dispatch, HandleType_t, const TypeAccess*,
	                        const HandleAccess*, IdentityToken_t*, HandleError*) override {
		const auto type = ++nextType;
		types.emplace(type, dispatch);
		return type;
	}
	bool RemoveType(HandleType_t type, IdentityToken_t*) override {
		if (!objects.empty())
			throw std::runtime_error("Leaked test handles at unload");
		return types.erase(type) == 1;
	}
	bool FindHandleType(const char*, HandleType_t*) override { std::abort(); }
	Handle_t CreateHandle(HandleType_t, void*, IdentityToken_t*, IdentityToken_t*, HandleError*) override { std::abort(); }
	HandleError CloneHandle(Handle_t, Handle_t*, IdentityToken_t*, const HandleSecurity*) override { std::abort(); }
	bool InitAccessDefaults(TypeAccess*, HandleAccess* access) override { *access = {}; return true; }
	Handle_t FastCloneHandle(Handle_t) override { std::abort(); }
	bool TypeCheck(HandleType_t, HandleType_t) override { std::abort(); }

private:
	Handle_t next = 100;
	HandleType_t nextType = 0;
	std::map<Handle_t, std::pair<HandleType_t, void*>> objects;
	template <typename T>
	T& RequireObject(Handle_t handle, HandleType_t type) const {
		auto* object = static_cast<T*>(Object(handle, type));
		if (!object)
			throw std::runtime_error("Unknown handle or wrong object type");
		return *object;
	}

	void* Object(Handle_t handle, HandleType_t type) const {
		auto it = objects.find(handle);
		return it != objects.end() && it->second.first == type ? it->second.second : nullptr;
	}
};

// Match plugin handle lifetime, including cleanup on a failed assertion.
class OwnedHandle
{
public:
	explicit OwnedHandle(cell_t handle) : value(handle) {
		if (!value)
			throw std::runtime_error("Could not create extension handle");
	}
	~OwnedHandle() { handlesys->FreeHandle(value, nullptr); }
	OwnedHandle(const OwnedHandle&) = delete;
	OwnedHandle& operator=(const OwnedHandle&) = delete;
	const cell_t value;
};
