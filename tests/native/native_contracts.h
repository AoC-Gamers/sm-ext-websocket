#pragma once

#include "plugin_context.h"
#include "websocket_services.h"

void TestTransportSettings(TestHandles& handles, const TestSourceMod& core);
void TestCallbackRegistration(TestHandles& handles, TestForwards& manager, TestSourceMod& core, TestShares& shares);
void TestHttpDelivery(TestHandles& handles, const std::string& url, const std::string& operation);
