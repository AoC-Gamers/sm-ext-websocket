// Minimal implementations of the SourceMod services used by WebSocket callbacks.
// Unexpected SDK calls fail the test instead of silently returning a default.
#pragma once
#include "websocket/ws_client.h"

#include <cstdlib>
#include <functional>
#include <map>
#include <stdexcept>
#include <variant>
#include <vector>

using Arguments = std::vector<std::variant<cell_t, std::string>>;

class RecordingForward final : public IChangeableForward
{
public:
	std::vector<Arguments> calls;
	std::function<void(const Arguments&)> onExecute;
	unsigned int GetFunctionCount() override { return 1; }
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
	int PushArray(cell_t*, unsigned int, int) override { std::abort(); }
	int PushCellByRef(cell_t*, int) override { std::abort(); }
	int PushFloat(float) override { std::abort(); }
	int PushFloatByRef(float*, int) override { std::abort(); }
	int PushStringEx(char*, size_t, int, int) override { std::abort(); }
	void Cancel() override { std::abort(); }
	bool RemoveFunction(IPluginFunction*) override { std::abort(); }
	unsigned int RemoveFunctionsOfPlugin(IPlugin*) override { std::abort(); }
	bool AddFunction(IPluginFunction*) override { std::abort(); }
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
	void ReleaseForward(IForward*) override {} // Recording forwards belong to the fixture.
	IForward* CreateForward(const char*, ExecType, unsigned int, const ParamType*, ...) override { std::abort(); }
	IChangeableForward* CreateForwardEx(const char*, ExecType, int, const ParamType*, ...) override { std::abort(); }
	IForward* FindForward(const char*, IChangeableForward**) override { std::abort(); }
};

class ClientHandles final : public IHandleSys
{
public:
	std::vector<Handle_t> released;
	WebSocketClient& Get(Handle_t handle) const { return *clients.at(handle); }

	Handle_t CreateHandleEx(HandleType_t type, void* object, const HandleSecurity*,
	                        const HandleAccess*, HandleError* error) override {
		if (type != g_htWsClient || !object)
			throw std::runtime_error("Invalid temporary WebSocket client");
		const auto handle = ++next;
		clients.emplace(handle, static_cast<WebSocketClient*>(object));
		*error = HandleError_None;
		return handle;
	}

	HandleError FreeHandle(Handle_t handle, const HandleSecurity*) override {
		auto client = clients.at(handle);
		clients.erase(handle);
		delete client;
		released.push_back(handle);
		return HandleError_None;
	}

	HandleType_t CreateType(const char*, IHandleTypeDispatch*, HandleType_t, const TypeAccess*,
	                        const HandleAccess*, IdentityToken_t*, HandleError*) override { std::abort(); }
	bool RemoveType(HandleType_t, IdentityToken_t*) override { std::abort(); }
	bool FindHandleType(const char*, HandleType_t*) override { std::abort(); }
	Handle_t CreateHandle(HandleType_t, void*, IdentityToken_t*, IdentityToken_t*, HandleError*) override { std::abort(); }
	HandleError CloneHandle(Handle_t, Handle_t*, IdentityToken_t*, const HandleSecurity*) override { std::abort(); }
	HandleError ReadHandle(Handle_t, HandleType_t, const HandleSecurity*, void**) override { std::abort(); }
	bool InitAccessDefaults(TypeAccess*, HandleAccess*) override { std::abort(); }
	Handle_t FastCloneHandle(Handle_t) override { std::abort(); }
	bool TypeCheck(HandleType_t, HandleType_t) override { std::abort(); }

private:
	Handle_t next = 100;
	std::map<Handle_t, WebSocketClient*> clients;
};
