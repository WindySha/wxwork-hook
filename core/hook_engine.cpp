#include "hook_engine.h"

#include <MinHook.h>

namespace vwork {

bool HookEngine::Init()  { return MH_Initialize() == MH_OK; }
void HookEngine::Uninit(){ MH_Uninitialize(); }

bool HookEngine::Create(void* target, void* detour, void** original) {
    return MH_CreateHook(target, detour, original) == MH_OK;
}
bool HookEngine::Enable(void* target)  { return MH_EnableHook(target)  == MH_OK; }
bool HookEngine::Disable(void* target) { return MH_DisableHook(target) == MH_OK; }
bool HookEngine::Remove(void* target)  { return MH_RemoveHook(target)  == MH_OK; }

} // namespace vwork
