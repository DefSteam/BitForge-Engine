# BitForge Engine

**BitForge Engine** is Bitmark Systems' engine and editor foundation, derived from [Wicked Engine](https://github.com/turanszkij/WickedEngine) by Turánszki János. The fork retains upstream APIs, namespaces, file formats, and notices where compatibility requires them. Bitmark Systems publishes this fork; it does not claim authorship of the upstream code or ownership of Wicked Engine trademarks.

The source retains the upstream MIT license in [`LICENSE.txt`](LICENSE.txt) and third-party notices in [`third_party_software.txt`](third_party_software.txt). Keep those notices with source distributions.

## Features and documentation

- [Feature overview](features.txt)
- [Architecture and scripting-readiness notes](Content/Documentation/BitForge-Foundation.md)
- [BitForge Scripting implementation and samples](Content/Documentation/BitForge-Scripting.md)
- [Native module registration workflow](Samples/BitForgeScripting/README.md#register-project-c-modules)
- [Editor manual](Content/Documentation/WickedEditor-Manual.pdf) (upstream documentation)
- [C++ API documentation](Content/Documentation/WickedEngine-Documentation.md) (upstream API names are retained)
- [Existing Lua API documentation](Content/Documentation/ScriptingAPI-Documentation.md)

The engine retains its renderer, Vulkan and DirectX 12 backends, Metal path, ECS, Jolt physics, job system, animation, terrain, audio, importers, resource manager, editor, and Lua support. BitForge Scripting is integrated into the engine build and editor; the documentation and sample project describe its current working slice and remaining language features. The Editor uses Wicked Engine's native `wi::gui` controls and does not build, link, or use VeyraUI. The retained `Editor/VeyraRuntime` source snapshot is inert and is not part of the Editor binary; the separate root `VeyraUI/` reference directory is also not an Editor dependency.

## Linux build and run

Linux is the validated priority platform. The default CMake configuration uses SDL3, Vulkan, static engine linking, and builds the editor and focused tests. SDL2 remains available as a fallback. Do not infer Windows, Apple, or console support from the retained upstream project files; those paths were not validated as part of this fork preparation.

Prerequisites are CMake 3.19 or newer, a C++20-capable GCC or Clang toolchain, Ninja or Make, SDL3 development files, Vulkan headers/loader, and a working Vulkan driver. SDL2 development files are needed when selecting the fallback. OpenImageDenoise is optional. Dependencies are not downloaded by CMake.

The Linux validation used GCC 16.2.1, CMake 3.31.6, SDL 3.4.18 or SDL 2.32.74, and Vulkan 1.4.350. See the [validation record](Content/Documentation/BitForge-Foundation.md) for test results and the observed NVIDIA/X11 shutdown issue. The SDL3 editor completed the scene smoke test and exited successfully with `SDL_VIDEODRIVER=wayland` on the test host.

```bash
cmake -S . -B Build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build Build --target BitForgeEditorTarget --parallel
./Build/Editor/BitForgeEditor
```

`BitForgeEngine` is a public build target; `BitForgeEngine::BitForgeEngine` and the legacy `WickedEngine` name are CMake link aliases. `Editor` remains the executable target and builds the `BitForgeEditor` binary; `BitForgeEditorTarget` is its public build target.

### Build configurations and options

- `Debug`: symbols and optional debug sanitizers.
- `RelWithDebInfo`: Development configuration with optimizations and symbols.
- `Release`: optimized distribution configuration with compiler-default stack protections retained.
- `-DWICKED_USE_SDL3=OFF`: use the SDL2 Linux fallback.
- `-DWICKED_EDITOR=OFF`: omit the editor.
- `-DWICKED_TESTS=OFF`: omit tests.
- `-DWICKED_DYNAMIC_LIBRARY=ON`: build the engine shared instead of static.
- `WICKED_PIC`: controls position independent code and defaults to on for a new shared-library build tree.
- `-DWICKED_ENABLE_IPO=ON`: enable supported LTO/IPO in non-Debug builds.
- `-DWICKED_EMBED_SHADERS=ON`: embed compiled shaders.
- `-DWICKED_ENABLE_RTTI=ON`: enable RTTI for legacy engine targets.
- On Unix, `WICKED_ENABLE_ASAN`, `WICKED_ENABLE_UBSAN`, `WICKED_ENABLE_TSAN`, and `WICKED_ENABLE_SAN_ALWAYS` control sanitizer builds; ASan and TSan cannot be enabled together.

Build and run focused tests with:

```bash
cmake --build Build --target GameplayFoundationTest CustomShaderLifecycleTest --parallel
ctest --test-dir Build --output-on-failure
```

For the retained Visual Studio and Xcode projects, use their existing platform-specific solutions and project files. They retain upstream names for compatibility and have not been validated for this fork.

## Examples



#### Initialization (C++):

<img align="right" src="https://github.com/turanszkij/wickedengine-gifs/raw/main/clouds.gif" width="320px"/>

```cpp
// Include engine headers:
#include "WickedEngine.h"

// Create the BitForge Engine application:
wi::Application application;

// Assign window that you will render to:
application.SetWindow(hWnd);

// Run the application:
while(true) {
   application.Run(); 
}
```

#### Basics (C++):
```cpp
application.Initialize(); // application will start initializing at this point (asynchronously). If you start calling engine functionality immediately before application.Run() gets called, then you must first initialize the application yourself.

wi::RenderPath3D myGame; // Declare a game screen component, aka "RenderPath" (you could also override its Update(), Render() etc. functions). 
application.ActivatePath(&myGame); // Register your game to the application. It will call Start() once, then Update(), Render(), etc. from now on every frame...

wi::scene::LoadModel("myModel.wiscene"); // Simply load a model into the current global scene
wi::scene::GetScene(); // Get the current global scene

wi::scene::Scene scene2; // create a separate scene
wi::scene::LoadModel(scene2, "myModel2.wiscene"); // Load model into a separate scene
wi::scene::GetScene().Merge(scene2); // Combine separate scene with global scene

myGame.setFXAAEnabled(true); // You can enable post process effects this way...

wi::RenderPath2D myMenuScreen; // This is an other render path, but now a simple 2D one. It can only render 2D graphics by default (like a menu for example)
application.ActivatePath(&myMenuScreen, 0.8f); // activate the menu after a 0.8 second fade out, the previous path (myGame) will be stopped

wi::Sprite mySprite("image.png"); // There are many utilities, such as a "sprite" helper class
myMenuScreen.AddSprite(&mySprite); // The 2D render path is ready to handle sprite and font rendering for you

wi::audio::Sound mySound;
wi::audio::CreateSound("explosion.wav", &mySound); // Loads a sound file
wi::audio::SoundInstance mySoundInstance;
wi::audio::CreateSoundInstance(&mySound, &mySoundInstance); // Instances the sound file, it can be played now
wi::audio::Play(&mySoundInstance); // Play the sound instance
wi::audio::SetVolume(0.6, &mySoundInstance); // Set the volume of this soundinstance
wi::audio::SetVolume(0.2); // Set the master volume

if (wi::input::Press(wi::input::KEYBOARD_BUTTON_SPACE)) { wi::audio::Stop(&mySoundInstance); } // You can check if a button is pressed or not (this only triggers once)
if (wi::input::Down(wi::input::KEYBOARD_BUTTON_SPACE)) { wi::audio::Play(&mySoundInstance); } // You can check if a button is pushed down or not (this triggers repeatedly)
```

#### Scripting (LUA):
```lua
-- Set a rendering path for the application
path = RenderPath3D;
application.SetActivePath(path);    -- "application" is created automatically by wi::Application

-- Load a model entity into the global scene:
entity = LoadModel("myModel.wiscene");

-- Load a model entity into a separate scene:
scene2 = Scene()
entity2 = LoadModel(scene2, "myModel2.wiscene");

-- Combine the separate scene with the global scene:
scene.Merge(scene2);

-- Get the current global scene:
scene = GetScene();

-- Move model to the right using the entity-component system:
transform = scene.Component_GetTransform(entity);
transform.Translate(Vector(2, 0, 0));

-- Print native class information to the backlog:
getprops(application);	-- prints the application methods
getprops(scene);	-- prints the Scene class methods
getprops(path);	-- prints the deferred render path methods

-- Play a sound:
sound = Sound()
audio.CreateSound("explosion.wav", sound)
soundinstance = SoundInstance()
audio.CreateSoundInstance(sound, soundinstance)  -- several instances can be created from one file
audio.Play(soundinstance)
audio.SetVolume(0.6, soundinstance)  -- sets the volume of this soundinstance
audio.SetVolume(0.2)  -- sets the master volume

-- Check for input:
if(input.Press(KEYBOARD_BUTTON_LEFT)) then
   audio.Play(soundinstance); -- this will play the sound if you press the left arrow on the keyboard
end
```

<img align="right" src="https://github.com/turanszkij/wickedengine-gifs/raw/main/inverse_kinematics.gif" width="320px"/>

<i>(You can enter lua scripts into the backlog (HOME button), or the startup.lua script which is always executed on application startup if it is found near the app, or load a script via dofile("script.lua") command)</i>

For more code samples and advanced use cases, please see the example projects, like the Template_Windows, Tests, or Editor project. This fork retains sample models and scripts in the Content/models and Content/scripts folders. Check them out to learn about more features.

### Scripting API:

<img align="right" src="https://github.com/turanszkij/wickedengine-gifs/raw/main/grass.gif" width="320px"/>

You can use a lot of of engine features through Lua scripting. The included applications, like the Editor,
contain a scripting input method toggled by the "Home" key. A text screen will be presented where the user can type in LUA commands.
For further details, check the scripting API documentation: [Lua scripting API](Content/Documentation/ScriptingAPI-Documentation.md)

### Model import/export:
The native model format is the <b>WISCENE</b> format. BitForge Engine and compatible Wicked Engine applications can open this format efficiently.

<img align="right" src="https://github.com/turanszkij/wickedengine-gifs/raw/main/character_lookat.gif" width="320px"/>

In addition, the Editor supports importing some common model formats: 
- <b>OBJ</b>
- <b>FBX</b>
- <b>GLTF, GLB</b>
- <b>VRM, VRMA</b>
- <b>PLY</b>

You can import models into BitForge Editor and save them as <b>WISCENE</b> for BitForge Engine and compatible Wicked Engine applications.<br/>

<img align="right" src="https://github.com/turanszkij/wickedengine-gifs/raw/main/snowstorm.gif" width="320px"/>

### Graphics API:
The default renderer is `DirectX 12` on Windows, `Vulkan` on Linux and `Metal` on Apple systems.
You can specify command line arguments (without any prefix) to switch between render devices or other settings. Currently the list of options:
<table>
  <tr>
	<th>Argument</th>
	<th>Description</th>
  </tr>
  <tr>
	<td>vulkan</td>
	<td>Use the Vulkan rendering device on Windows</td>
  </tr>
  <tr>
	<td>debugdevice</td>
	<td>Use debug layer for graphics API validation. Performance will be degraded, but graphics warnings and errors will be written to the "Output" window</td>
  </tr>
  <tr>
	<td>gpuvalidation</td>
	<td>Use GPU Based Validation for graphics. This must be used together with the debugdevice argument. Currently DX12 only.</td>
  </tr>
  <tr>
	<td>gpu_verbose</td>
	<td>Enable verbose GPU validation mode.</td>
  </tr>
  <tr>
	<td>igpu</td>
	<td>Prefer integrated GPU selection for graphics. By default, dedicated GPU selection will be preferred.</td>
  </tr>
  <tr>
	<td>amdgpu</td>
	<td>Prefer AMD GPU selection for graphics.</td>
  </tr>
  <tr>
	<td>nvidiagpu</td>
	<td>Prefer Nvidia GPU selection for graphics.</td>
  </tr>
  <tr>
	<td>intelgpu</td>
	<td>Prefer Intel GPU selection for graphics.</td>
  </tr>
  <tr>
	<td>alwaysactive</td>
	<td>The application will not be paused when the window is in the background.</td>
  </tr>
</table>


<img align="right" src="https://github.com/turanszkij/wickedengine-gifs/raw/main/talking.gif" width="320px"/>
<br/>

### Projects using the original Wicked Engine
- <a href="https://turanszkij.itch.io/wicked-shooter">Wicked Shooter</a>: FPS sample game in Wicked Engine
- <a href="https://turanszkij.itch.io/wicked-adventure">Wicked Adventure</a>: Adventure RPG sample game in Wicked Engine
- <a href="https://turanszkij.itch.io/grass-zen">Grass Zen</a>: A relaxing game made with Wicked Engine where you control the wind
- <a href="https://www.game-guru.com/max">Game Guru MAX</a>: Easy to use game creator
- <a href="https://www.youtube.com/watch?v=0SxXmnSQ6Q4">Flytrap</a>: Demoscene production by qop
- <a href="https://youtu.be/mbmNU5QVM8A?si=9sDMS1LrMsz03f5r">doddering</a>: Demoscene production by qop
- Your project: add your project to this readme and open a pull request

<br/>

### Troubleshooting
If you are having trouble getting the applications to run, make sure that you satisfy the following conditions:
- If you built the application with Visual Studio, run it from the Visual Studio environment, where the executable working directory is set up to be the Project directory (not the build directory where the exe will be found)
- If you want to run an application without Visual Studio, either copy the executable from the BUILD directory to the correct project directory, or set the working directory appropriately. You can also check the Working directory setting in Visual Studio to find out the right working directory of every project. 

<img align="right" src="https://github.com/turanszkij/wickedengine-gifs/raw/main/weather.gif" width="320px"/>

- If you experience crashes, you can try these to find out the problem:
	- make sure your environment is up to date, with latest graphics drivers and operating system updates.
	- see if there is a log.txt in the working directory of the application (most likely near the application exe)
	- request help on [Discord](https://discord.gg/CFjRYmE) or via a [Github issue](https://github.com/DefSteam/BitForge-Engine/issues)
	- build the engine in Debug mode and try to run it, see where it crashes
	- run the engine with the `debugdevice` command argument and post the text from your console output window when the crash happens
		- for very advanced users, using `gpuvalidation` with `debugdevice` will print additional graphics debug information
