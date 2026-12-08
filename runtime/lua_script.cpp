#include "lua_script.hpp"
#include <lua.hpp>
#include <cstdlib>
#include <memory>
#include <limits>
#include <utility>

namespace il {
namespace {
constexpr std::size_t memoryLimit=2*1024*1024;
constexpr int instructionLimit=100000, hookInterval=1000;
struct Budget {std::size_t used=0;int instructions=0;};
void* allocate(void* data,void* pointer,std::size_t oldSize,std::size_t newSize){
    auto& b=*static_cast<Budget*>(data);
    if(!pointer)oldSize=0; // Lua uses osize as a type tag for new objects.
    if(!newSize){std::free(pointer);b.used-=oldSize;return nullptr;}
    if(newSize>oldSize && newSize-oldSize>memoryLimit-b.used)return nullptr;
    auto* result=std::realloc(pointer,newSize);
    if(result)b.used=b.used-oldSize+newSize;
    return result;
}
struct Context {
    GameState* state;
    EventId event;
    std::array<bool,4>* local;
    Budget* budget;
};
Context& context(lua_State* vm){
    return **static_cast<Context**>(lua_getextraspace(vm));
}
void hook(lua_State* vm,lua_Debug*){
    auto& b=*context(vm).budget;
    b.instructions+=hookInterval;
    if(b.instructions>=instructionLimit)luaL_error(vm,"instruction budget exceeded");
}
int indexArg(lua_State* vm,int max){
    const auto index=luaL_checkinteger(vm,1);
    if(index<1 || index>max)luaL_argerror(vm,1,"index outside supported range");
    return static_cast<int>(index);
}
int getSwitch(lua_State* vm){lua_pushboolean(vm,context(vm).state->switches[indexArg(vm,maxGameValues)]);return 1;}
int setSwitch(lua_State* vm){const auto i=indexArg(vm,maxGameValues);luaL_checktype(vm,2,LUA_TBOOLEAN);context(vm).state->switches[i]=lua_toboolean(vm,2)!=0;return 0;}
int getVariable(lua_State* vm){lua_pushinteger(vm,context(vm).state->variables[indexArg(vm,maxGameValues)]);return 1;}
int setVariable(lua_State* vm){
    const auto i=indexArg(vm,maxGameValues);const auto value=luaL_checkinteger(vm,2);
    if(value < -maxGameNumber || value>maxGameNumber)return luaL_argerror(vm,2,"value outside supported range");
    context(vm).state->variables[i]=static_cast<int>(value);return 0;
}
int getLocal(lua_State* vm){lua_pushboolean(vm,(*context(vm).local)[indexArg(vm,4)-1]);return 1;}
int setLocal(lua_State* vm){const auto i=indexArg(vm,4);luaL_checktype(vm,2,LUA_TBOOLEAN);(*context(vm).local)[i-1]=lua_toboolean(vm,2)!=0;return 0;}
int eventId(lua_State* vm){lua_pushinteger(vm,context(vm).event);return 1;}
int initialize(lua_State* vm){
    // No base, package, io, os, debug, coroutine or dynamic loading functions.
    luaL_requiref(vm,LUA_MATHLIBNAME,luaopen_math,1);lua_pop(vm,1);
    luaL_requiref(vm,LUA_TABLIBNAME,luaopen_table,1);lua_pop(vm,1);
    luaL_requiref(vm,LUA_STRLIBNAME,luaopen_string,1);lua_pop(vm,1);
    // Bound native-library work too: remove potentially expensive C functions.
    lua_getglobal(vm,"string");
    for(const char* name:{"rep","find","match","gmatch","gsub","format","dump","pack","unpack","packsize"}){lua_pushnil(vm);lua_setfield(vm,-2,name);}
    lua_pop(vm,1);
    lua_getglobal(vm,"table");
    for(const char* name:{"sort","concat","move","unpack"}){lua_pushnil(vm);lua_setfield(vm,-2,name);}
    lua_pop(vm,1);
    const luaL_Reg api[]={{"get_switch",getSwitch},{"set_switch",setSwitch},{"get_variable",getVariable},
        {"set_variable",setVariable},{"get_self_switch",getLocal},{"set_self_switch",setLocal},{"event_id",eventId},{nullptr,nullptr}};
    luaL_newlib(vm,api);lua_setglobal(vm,"game");
    return 0;
}
std::string diagnostic(lua_State* vm){
    const char* error=lua_tostring(vm,-1);
    return error?std::string(error):"Unknown Lua failure";
}
}
std::string runLuaScript(std::string_view source,GameState& state,EventId event){
    if(source.empty() || source.size()>maxScriptBytes)return "Invalid script size";
    auto staged=state;
    // Prepare the local record outside Lua C callbacks (no C++ allocation in callbacks).
    auto& local=staged.selfSwitches[event];
    Budget budget;
    Context ctx{&staged,event,&local,&budget};
#if LUA_VERSION_NUM >= 505
    std::unique_ptr<lua_State,decltype(&lua_close)> vm(lua_newstate(allocate,&budget,luaL_makeseed(nullptr)),lua_close);
#else
    std::unique_ptr<lua_State,decltype(&lua_close)> vm(lua_newstate(allocate,&budget),lua_close);
#endif
    if(!vm)return "Cannot initialize Lua";
    auto* L=vm.get();
    *static_cast<Context**>(lua_getextraspace(L))=&ctx;
    lua_pushcfunction(L,initialize);
    if(lua_pcall(L,0,0,0)!=LUA_OK)return diagnostic(L);
    if(luaL_loadbufferx(L,source.data(),source.size(),"event","t")!=LUA_OK)return diagnostic(L);
    lua_sethook(L,hook,LUA_MASKCOUNT,hookInterval);
    if(lua_pcall(L,0,0,0)!=LUA_OK)return diagnostic(L);
    if(!state.selfSwitches.count(event) && !local[0] && !local[1] && !local[2] && !local[3])staged.selfSwitches.erase(event);
    state=std::move(staged);
    return {};
}
bool testLuaScripts(){
    GameState state;
    if(!runLuaScript("game.set_variable(1, 40+2); game.set_switch(2,true); game.set_self_switch(1,true)",state,9).empty())return false;
    if(state.variables[1]!=42 || !state.switches[2] || !state.selfSwitch(9,1) || state.selfSwitch(8,1))return false;
    if(runLuaScript("game.set_variable(1,5); os.execute('echo bad')",state,9).empty() || state.variables[1]!=42)return false;
    if(runLuaScript("while true do end",state,9).empty())return false;
    if(runLuaScript("local t={} for i=1,100000 do t[i]=i end",state,9).empty())return false;
    if(runLuaScript("game.set_variable(0,5)",state,9).empty())return false;
    if(runLuaScript("game.set_variable(1, 1.5)",state,9).empty())return false;
    if(runLuaScript("return io.open('test')",state,9).empty())return false;
    if(runLuaScript("local x=package.path",state,9).empty())return false;
    return state.variables[1]==42;
}
}
