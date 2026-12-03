#pragma once
#include "extension.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

// Only the ID lookup and forward manager use the function object. Delivery is
// observed at the SDK forward boundary, before entering the SourcePawn VM.
class TestPluginFunction final : public IPluginFunction
{
public:
	int PushCell(cell_t cell) override { std::abort(); }
	int PushCellByRef(cell_t* cell, int flags) override { std::abort(); }
	int PushFloat(float number) override { std::abort(); }
	int PushFloatByRef(float* number, int flags) override { std::abort(); }
	int PushArray(cell_t* inarray, unsigned int cells, int flags) override { std::abort(); }
	int PushString(const char* string) override { std::abort(); }
	int PushStringEx(char* buffer, size_t length, int sz_flags, int cp_flags) override { std::abort(); }
	void Cancel() override { std::abort(); }
	int Execute(cell_t* result) override { std::abort(); }
	IPluginContext* GetParentContext() override { std::abort(); }
	bool IsRunnable() override { std::abort(); }
	funcid_t GetFunctionID() override { std::abort(); }
	IPluginRuntime* GetParentRuntime() override { std::abort(); }
	bool Invoke(cell_t* rval) override { std::abort(); }
	const char* DebugName() override { std::abort(); }
#if SMINTERFACE_EXTENSIONAPI_VERSION >= 11
	int PushInt64(int64_t value) override { std::abort(); }
	bool Invoke(const sp::CallArgs& args, cell_t* rval) override { std::abort(); }
#else
	int CallFunction(const cell_t* params, unsigned int num_params, cell_t* result) override { std::abort(); }
	int Execute2(IPluginContext* ctx, cell_t* result) override { std::abort(); }
	int CallFunction2(IPluginContext* ctx, const cell_t* params, unsigned int num_params, cell_t* result) override { std::abort(); }
#endif
};

class TestSourceMod final : public ISourceMod
{
public:
	std::filesystem::path gamePath;
	std::string lastError;
	GAME_FRAME_HOOK frame = nullptr;

	size_t BuildPath(PathType type, char* buffer, size_t size, const char* format, ...) override {
		if (type != Path_Game || std::string(format) != "%s")
			std::abort();
		va_list args;
		va_start(args, format);
		auto path = gamePath / va_arg(args, const char*);
		va_end(args);
		return std::snprintf(buffer, size, "%s", path.c_str());
	}
	void LogError(IExtension*, const char* format, ...) override {
		char message[512];
		va_list args;
		va_start(args, format);
		std::vsnprintf(message, sizeof(message), format, args);
		va_end(args);
		lastError = message;
	}
	void AddGameFrameHook(GAME_FRAME_HOOK hook) override { frame = hook; }
	void RemoveGameFrameHook(GAME_FRAME_HOOK hook) override {
		if (!hook || hook != frame)
			std::abort();
		frame = nullptr;
	}
	const char *GetGamePath() const override { std::abort(); }
	const char *GetSourceModPath() const override { std::abort(); }
	void LogMessage(IExtension *pExt, const char *format, ...) override { std::abort(); }
	size_t FormatString(char *buffer, size_t maxlength, SourcePawn::IPluginContext *pContext, const cell_t *params, unsigned int param) override { std::abort(); }
	void *CreateDataPack() override { std::abort(); }
	void FreeDataPack(void *pack) override { std::abort(); }
	HandleType_t GetDataPackHandleType(bool readonly) override { std::abort(); }
	KeyValues *ReadKeyValuesHandle(Handle_t hndl, HandleError *err, bool root) override { std::abort(); }
	const char *GetGameFolderName() const override { std::abort(); }
	SourcePawn::ISourcePawnEngine *GetScriptingEngine() override { std::abort(); }
	SourcePawn::IVirtualMachine *GetScriptingVM() override { std::abort(); }
	time_t GetAdjustedTime() override { std::abort(); }
	unsigned int SetGlobalTarget(unsigned int index) override { std::abort(); }
	unsigned int GetGlobalTarget() const override { std::abort(); }
	size_t Format(char *buffer, size_t maxlength, const char *fmt, ...) override { std::abort(); }
	size_t FormatArgs(char *buffer, size_t maxlength, const char *fmt, va_list ap) override { std::abort(); }
	void AddFrameAction(FRAMEACTION fn, void *data) override { std::abort(); }
	const char *GetCoreConfigValue(const char *key) override { std::abort(); }
	int GetPluginId() override { std::abort(); }
	int GetShApiVersion() override { std::abort(); }
	bool IsMapRunning() override { std::abort(); }
	void *FromPseudoAddress(uint32_t pseudoAddr) override { std::abort(); }
	uint32_t ToPseudoAddress(void *addr) override { std::abort(); }
};

class TestShares final : public IShareSys
{
public:
	std::vector<const sp_nativeinfo_t*> tables;
	std::string library;
	std::vector<unsigned int> requestedVersions;

	bool RequestInterface(const char* name, unsigned int version, IExtension*, SMInterface** out) override {
		if (std::string(name) != "IJsonManager")
			std::abort();
		requestedVersions.push_back(version);
		*out = nullptr;
		return false;
	}
	void AddNatives(IExtension*, const sp_nativeinfo_t* table) override { tables.push_back(table); }
	void RegisterLibrary(IExtension*, const char* name) override { library = name; }
	bool AddInterface(IExtension *myself, SMInterface *iface) override { std::abort(); }
	IdentityType_t CreateIdentType(const char *name) override { std::abort(); }
	IdentityType_t FindIdentType(const char *name) override { std::abort(); }
	IdentityToken_t *CreateIdentity(IdentityType_t type, void *ptr) override { std::abort(); }
	void DestroyIdentType(IdentityType_t type) override { std::abort(); }
	void DestroyIdentity(IdentityToken_t *identity) override { std::abort(); }
	void AddDependency(IExtension *myself, const char *filename, bool require, bool autoload) override { std::abort(); }
	void OverrideNatives(IExtension *myself, const sp_nativeinfo_t *natives) override { std::abort(); }
	void AddCapabilityProvider(IExtension *myself, IFeatureProvider *provider, const char *name) override { std::abort(); }
	void DropCapabilityProvider(IExtension *myself, IFeatureProvider *provider, const char *name) override { std::abort(); }
	FeatureStatus TestFeature(SourcePawn::IPluginRuntime *rt, FeatureType type, const char *name) override { std::abort(); }
};
