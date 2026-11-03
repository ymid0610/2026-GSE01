# GLFW 3.5.1 (vendored)

Official source: https://github.com/glfw/glfw/releases/tag/3.5.1
Archive: https://github.com/glfw/glfw/archive/refs/tags/3.5.1.zip
Archive SHA-256: e9a80355e8a0c59b15ae8576c2c3aeae792c2b1082ec426dc93bde70d5017fda

- glfw-3.5.1/: complete, unmodified upstream sources, public headers, CMake files, documentation and license.
- glfw-3.5.1-source.zip: original source archive.
- GLFW.vcxproj: project-specific MSBuild adapter, not an upstream GLFW file.
- lib/{Win32,x64}/{Debug,Release}/glfw3.lib: bundled static libraries produced from these sources using MSVC v143.
- build/: ignored intermediate outputs.
- glfw-3.5.1/LICENSE.md: upstream zlib/libpng license, retained with its original copyright notices.

SimpleGame references GLFW.vcxproj and builds the correct platform/configuration automatically.
No FetchContent, NuGet, package manager, submodule, network download or CMake installation is needed.
The matching .lib is rebuilt from source as needed by the local compiler. It is not a DLL import library.
Do not define GLFW_DLL in the application. GLFW_INCLUDE_NONE is used with the existing GLEW loader.
Debug uses /MDd with embedded /Z7 symbols; Release uses /MD. Sources use C11 under MSVC.

The application is still Windows-specific (GDI font rendering, Win32 paths, Winsock monitoring).
This vendor tree supports offline Windows x86/x64 builds; it does not make the complete game a Linux/macOS port.
Visual Studio 2022 Desktop development with C++ and Windows SDK are required.

The existing GLEW import libraries/headers remain under SimpleGame/Dependencies.
Canonical GLEW runtime DLLs are in Dependencies/Win32 and Dependencies/x64 and are copied on every build.
No GLFW DLL and no FreeGLUT runtime are required.