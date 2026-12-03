#include "extension.h"
#include <cstdlib>
#include <type_traits>
#include <variant>

// Each upstream header describes a different virtual method table. Keep its
// opaque values inside the corresponding adapter for the entire operation.
namespace json_v3 {
#include "public/IJsonManager.h"
constexpr unsigned version = SMINTERFACE_JSONMANAGER_VERSION;
}
#undef SMINTERFACE_JSONMANAGER_VERSION
namespace json_v4 {
#include "public/json_v4/IJsonManager.h"
constexpr unsigned version = SMINTERFACE_JSONMANAGER_VERSION;
}

namespace {
constexpr char missingProvider[] = "JSON operations require sm-ext-json with IJsonManager v3 or v4";

template <typename Provider>
bool Serialize(Provider* provider, IPluginContext* context, Handle_t handle, uint32_t flags, std::string& output)
{
	auto* value = provider->GetValueFromHandle(context, handle);
	if (!value)
		return false; // The provider reports invalid handles to the calling plugin.

	char* text = provider->WriteToStringPtr(value, flags);
	if (!text) {
		context->ReportError("Failed to serialize JSON");
		return false;
	}
	output.assign(text);
	if constexpr (std::is_same_v<Provider, json_v4::IJsonManager>)
		provider->ReleaseString(text);
	else
		std::free(text);
	return true;
}

template <typename Provider>
Handle_t Parse(Provider* provider, const char* text, const HandleSecurity& security)
{
	char error[JSON_ERROR_BUFFER_SIZE] = {};
	auto* value = provider->ParseJSON(text, false, false, 0, error, sizeof(error));
	if (!value) {
		smutils->LogError(myself, "Could not parse JSON message: %s", error);
		return BAD_HANDLE;
	}

	HandleError err;
	Handle_t handle = handlesys->CreateHandleEx(provider->GetJsonHandleType(), value, &security, nullptr, &err);
	if (!handle) {
		if constexpr (std::is_same_v<Provider, json_v4::IJsonManager>)
			provider->ReleaseJsonValue(value);
		else
			provider->Release(value);
		smutils->LogError(myself, "Could not create JSON handle (error %d)", err);
	}
	return handle;
}
} // namespace

SourceMod::SMInterface* WebsocketExtension::GetJsonProvider()
{
	if (!jsonProvider) {
		// Request each version explicitly. Check the actual version in the
		// caller before casting: SourceMod may return a newer provider.
		requestingJsonProvider = true;
		if (!sharesys->RequestInterface(SMINTERFACE_JSONMANAGER_NAME, json_v4::version, myself, &jsonProvider))
			sharesys->RequestInterface(SMINTERFACE_JSONMANAGER_NAME, json_v3::version, myself, &jsonProvider);
		requestingJsonProvider = false;
	}
	return jsonProvider;
}

bool WebsocketExtension::QueryInterfaceDrop(SourceMod::SMInterface* provider)
{
	// SourceMod asks during RequestInterface, before it fills jsonProvider.
	return requestingJsonProvider || provider == jsonProvider;
}

void WebsocketExtension::NotifyInterfaceDrop(SourceMod::SMInterface* provider)
{
	if (provider == jsonProvider)
		jsonProvider = nullptr;
}

void WebsocketExtension::SDK_OnDependenciesDropped()
{
	jsonProvider = nullptr;
}

bool WebsocketExtension::WriteJson(IPluginContext* context, Handle_t handle, uint32_t flags, std::string& output)
{
	auto* provider = GetJsonProvider();
	if (provider) {
		switch (provider->GetInterfaceVersion()) {
			case json_v3::version:
				return Serialize(static_cast<json_v3::IJsonManager*>(provider), context, handle, flags, output);
			case json_v4::version:
				return Serialize(static_cast<json_v4::IJsonManager*>(provider), context, handle, flags, output);
		}
	}
	context->ReportError("%s", missingProvider);
	return false;
}

Handle_t WebsocketExtension::ParseJson(const char* text, const HandleSecurity& security)
{
	auto* provider = GetJsonProvider();
	if (provider) {
		switch (provider->GetInterfaceVersion()) {
			case json_v3::version: return Parse(static_cast<json_v3::IJsonManager*>(provider), text, security);
			case json_v4::version: return Parse(static_cast<json_v4::IJsonManager*>(provider), text, security);
		}
	}
	smutils->LogError(myself, "%s", missingProvider);
	return BAD_HANDLE;
}
