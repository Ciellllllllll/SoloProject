#include "app/App.h"

#include <SDL3/SDL.h>
// SDL_main.h が、Windows の WinMain から main() を呼ぶ入口を用意する
#include <SDL3/SDL_main.h>

// エントリーポイント。SDL を初期化してから、ゲームのメインループを実行する。
int main(int, char *[]) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    // App を SDL_Quit() より先に破棄するため、ブロックで囲む
    int ExitCode = 0;
    {
        app::App Application;
        ExitCode = Application.run();
    }

    SDL_Quit();
    return ExitCode;
}
