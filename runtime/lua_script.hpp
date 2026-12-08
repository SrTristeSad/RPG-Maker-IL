#pragma once
#include "events.hpp"
namespace il {
// Fresh isolated Lua state per command. State changes commit only on success.
std::string runLuaScript(std::string_view source,GameState& state,EventId event);
bool testLuaScripts();
}
