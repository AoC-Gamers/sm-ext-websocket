#pragma once
#include "sdk_services.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

// The SDKs expose different context interfaces. Fail immediately if a test
// invokes a VM service outside the string and error operations it implements.
class UnusedContextServices : public IPluginContext
{
public:
	bool IsDebugging() override { std::abort(); }
	int GetPubvarByIndex(uint32_t, sp_pubvar_t**) override { std::abort(); }
	int FindPubvarByName(const char*, uint32_t*) override { std::abort(); }
	int GetPubvarAddrs(uint32_t, cell_t*, cell_t**) override { std::abort(); }
	uint32_t GetPubVarsNum() override { std::abort(); }
	int LocalToPhysAddr(cell_t, cell_t**) override { std::abort(); }
	cell_t ThrowNativeErrorEx(int, const char*, ...) override { std::abort(); }
	IPluginFunction* GetFunctionByName(const char*) override { std::abort(); }
	cell_t* GetNullRef(SP_NULL_TYPE) override { std::abort(); }
	int LocalToStringNULL(cell_t, char**) override { std::abort(); }
	bool IsInExec() override { std::abort(); }
	IPluginRuntime* GetRuntime() override { std::abort(); }
	int GetLastNativeError() override { std::abort(); }
	void ReportErrorVA(const char*, va_list) override { std::abort(); }
	void ReportFatalError(const char*, ...) override { std::abort(); }
	void ReportFatalErrorVA(const char*, va_list) override { std::abort(); }
	void ReportErrorNumber(int) override { std::abort(); }
	cell_t BlamePluginError(IPluginFunction*, const char*, ...) override { std::abort(); }
	IFrameIterator* CreateFrameIterator() override { std::abort(); }
	void DestroyFrameIterator(IFrameIterator*) override { std::abort(); }
	bool HeapAlloc2dArray(unsigned int, unsigned int, cell_t*, const cell_t*) override { std::abort(); }
	void EnterHeapScope() override { std::abort(); }
	void LeaveHeapScope() override { std::abort(); }
	cell_t GetNullFunctionValue() override { std::abort(); }
	bool IsNullFunctionId(funcid_t) override { std::abort(); }
	bool GetFunctionByIdOrNull(funcid_t, IPluginFunction**) override { std::abort(); }
	IPluginFunction* GetFunctionByIdOrError(funcid_t) override { std::abort(); }
#if SMINTERFACE_EXTENSIONAPI_VERSION >= 11
	bool IsPaused() override { std::abort(); }
	size_t GetMemUsage() override { std::abort(); }
	const char* GetFilename() override { std::abort(); }
	bool UsesDirectArrays() override { std::abort(); }
	sp::BaseRuntime* GetBaseRuntime() override { std::abort(); }
	ISourcePawnEnvironment* GetEnvironment() override { std::abort(); }
#else
	IVirtualMachine* GetVirtualMachine() override { std::abort(); }
	sp_context_t* GetContext() override { std::abort(); }
	int SetDebugBreak(void*, void*) override { std::abort(); }
	IPluginDebugInfo* GetDebugInfo() override { std::abort(); }
	int HeapAlloc(unsigned int, cell_t*, cell_t**) override { std::abort(); }
	int HeapPop(cell_t) override { std::abort(); }
	int HeapRelease(cell_t) override { std::abort(); }
	int FindNativeByName(const char*, uint32_t*) override { std::abort(); }
	int GetNativeByIndex(uint32_t, sp_native_t**) override { std::abort(); }
	uint32_t GetNativesNum() override { std::abort(); }
	int FindPublicByName(const char*, uint32_t*) override { std::abort(); }
	int GetPublicByIndex(uint32_t, sp_public_t**) override { std::abort(); }
	uint32_t GetPublicsNum() override { std::abort(); }
	int PushCell(cell_t) override { std::abort(); }
	int PushCellArray(cell_t*, cell_t**, cell_t[], unsigned int) override { std::abort(); }
	int PushString(cell_t*, char**, const char*) override { std::abort(); }
	int PushCellsFromArray(cell_t[], unsigned int) override { std::abort(); }
	int BindNatives(const sp_nativeinfo_t*, unsigned int, int) override { std::abort(); }
	int BindNative(const sp_nativeinfo_t*) override { std::abort(); }
	int BindNativeToAny(SPVM_NATIVE_FUNC) override { std::abort(); }
	int Execute(uint32_t, cell_t*) override { std::abort(); }
	int BindNativeToIndex(uint32_t, SPVM_NATIVE_FUNC) override { std::abort(); }
	int Execute2(IPluginFunction*, const cell_t*, unsigned int, cell_t*) override { std::abort(); }
	cell_t* GetLocalParams() override { std::abort(); }
	void SetKey(int, void*) override { std::abort(); }
	void ClearLastNativeError() override { std::abort(); }
	ISourcePawnEngine2* APIv2() override { std::abort(); }
#endif
};

class NativeContext final : public UnusedContextServices
{
public:
	cell_t String(std::string text) {
		const cell_t address = strings.size() + 1;
		strings.emplace(address, std::move(text));
		return address;
	}
	const std::string& At(cell_t address) const { return strings.at(address); }

	cell_t Call(const std::string& name, std::initializer_list<cell_t> args) {
		std::vector<cell_t> params{static_cast<cell_t>(args.size())};
		params.insert(params.end(), args);
		for (const auto table : {ws_natives, ws_natives_server, http_natives}) {
			for (auto native = table; native->name; ++native) {
				if (name == native->name)
					return native->func(this, params.data());
			}
		}
		throw std::runtime_error("Missing native " + name);
	}

	int LocalToString(cell_t address, char** out) override {
		*out = strings.at(address).data();
		return SP_ERROR_NONE;
	}
	int StringToLocal(cell_t address, size_t capacity, const char* source) override {
		if (capacity)
			strings.at(address).assign(source, std::min(capacity - 1, std::strlen(source)));
		return SP_ERROR_NONE;
	}
	int StringToLocalUTF8(cell_t address, size_t capacity, const char* source, size_t* written) override {
		// Header fixtures passed to this API contain ASCII.
		StringToLocal(address, capacity, source);
		if (written)
			*written = capacity ? At(address).size() : 0;
		return SP_ERROR_NONE;
	}

	static constexpr funcid_t callbackId = 1;
	IPluginFunction* GetFunctionById(funcid_t id) override { return id == callbackId ? &callback : nullptr; }
	cell_t ThrowNativeError(const char* fmt, ...) override {
		va_list args;
		va_start(args, fmt);
		ReportErrorVA(fmt, args);
		va_end(args);
		return 0;
	}
	void ReportError(const char* fmt, ...) override {
		va_list args;
		va_start(args, fmt);
		ReportErrorVA(fmt, args);
		va_end(args);
	}
	void ReportErrorVA(const char* fmt, va_list args) override {
		char message[512];
		std::vsnprintf(message, sizeof(message), fmt, args);
		error = message;
	}
	std::string error;

	bool GetKey(int key, void** out) override {
		if (key != 1)
			std::abort();
		*out = nullptr;
		return true;
	}
#if SMINTERFACE_EXTENSIONAPI_VERSION < 11
	IdentityToken_t* GetIdentity() override { return nullptr; }
#endif
private:
	TestPluginFunction callback;
	std::map<cell_t, std::string> strings;
};
