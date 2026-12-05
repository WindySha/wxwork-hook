#pragma once
#include <cstdint>

namespace vwork {

// MinHook 的极简封装。生命周期：Init() 一次 → Create/Enable 若干 → Uninit()。
class HookEngine {
public:
    static bool Init();
    static void Uninit();

    // 在 target 处安装 inline hook，detour 替换之，original 返回原函数跳板。
    // 返回是否成功。
    static bool Create(void* target, void* detour, void** original);
    static bool Enable(void* target);     // target=nullptr → 全部启用
    static bool Disable(void* target);    // target=nullptr → 全部禁用
    static bool Remove(void* target);

    // 便捷模板：按类型安全地拿回原函数指针。
    template <typename Fn>
    static bool Create(void* target, Fn detour, Fn* original) {
        return Create(target, reinterpret_cast<void*>(detour),
                      reinterpret_cast<void**>(original));
    }
};

} // namespace vwork
