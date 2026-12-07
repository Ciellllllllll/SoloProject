| 役割 | ライブラリ・ツール |
| --- | --- |
| 言語・コンパイラ | C++23（MSVC `cl.exe`、`/std:c++latest`） |
| ビルド | [CMake](https://github.com/Kitware/CMake) 3.28+、[Ninja](https://github.com/ninja-build/ninja)、[vcpkg](https://github.com/microsoft/vcpkg)（`x64-windows-static`、CRT も静的） |
| ウィンドウ・入力・`main` | [SDL3](https://github.com/libsdl-org/SDL) |
| 描画 | DirectX 12（`d3d12` / `dxgi`）、[DirectX-Headers](https://github.com/microsoft/DirectX-Headers)（`d3dx12.h`） |
| シェーダー | [DXC](https://github.com/microsoft/DirectXShaderCompiler)（ビルド時に `dxc.exe` で `.cso` へコンパイル。DLL はリンクしない） |
| 数学 | [GLM](https://github.com/g-truc/glm)（`GLM_FORCE_DEPTH_ZERO_TO_ONE`） |
| ECS | [flecs](https://github.com/SanderMertens/flecs) |
| デバッグ UI | [Dear ImGui](https://github.com/ocornut/imgui)（SDL3 + DX12 バックエンド） |
| 物理 | [Jolt](https://github.com/jrouwe/JoltPhysics) |
| 音 | [miniaudio](https://github.com/mackron/miniaudio) |
| テクスチャ / モデル | [stb_image](https://github.com/nothings/stb) / [cgltf](https://github.com/jkuhlmann/cgltf) |
| データ（JSON） | [Glaze](https://github.com/stephenberry/glaze) |
| 計測 | [Tracy](https://github.com/wolfpld/tracy)（CPU）、PIX（GPU キャプチャ）、[Flecs Explorer](https://github.com/flecs-hub/explorer)（Debug のみ） |
| ログ | [`SDL_Log` / `SDL_LogError`](https://github.com/libsdl-org/SDL) |
