#pragma once

#include <windows.h>

#include <SDL3/SDL_log.h>

namespace gfx {
// HRESULTが失敗したならログに出す
inline bool checkResult(HRESULT Result, const char *What) {
    if (FAILED(Result)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s failed: hr=0x%08X", What,
                     static_cast<unsigned int>(Result));
        return false;
    }
    return true;
}
} // namespace gfx
