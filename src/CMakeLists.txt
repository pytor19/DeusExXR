set(DEUSEX_WARNINGS
  -Wall -Wextra -Wpedantic -Walloca -Wcast-align -Wcast-qual
  -Wconversion -Wdouble-promotion -Werror -Wformat=2
  -Wimplicit-fallthrough -Winit-self -Wnon-virtual-dtor
  -Wold-style-cast -Woverloaded-virtual
  -Wredundant-decls -Wshadow -Wsign-conversion -Wsuggest-override
  -Wswitch-enum -Wundef -Wuninitialized -Wunused
)

if(MSVC)
  set(DEUSEX_WARNINGS /W3 /permissive- /Zc:preprocessor /Zc:__cplusplus /bigobj /FI${CMAKE_SOURCE_DIR}/cmake/msvc/compat.h)
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
  list(APPEND DEUSEX_WARNINGS -Wno-restrict)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  list(APPEND DEUSEX_WARNINGS -Wno-double-promotion -Wno-unneeded-internal-declaration -Wno-unused-but-set-variable)
endif()

# Sanitizers
set(SANITIZER "none" CACHE STRING "Sanitizer to build with: none, asan, tsan")
set_property(CACHE SANITIZER PROPERTY STRINGS none asan tsan)

if(SANITIZER STREQUAL "asan")
  set(SANITIZER_FLAGS -fsanitize=address,undefined -fno-sanitize=vptr)
elseif(SANITIZER STREQUAL "tsan")
  set(SANITIZER_FLAGS -fsanitize=thread,undefined -fno-sanitize=vptr)
elseif(SANITIZER STREQUAL "none")
  set(SANITIZER_FLAGS "")
else()
  message(FATAL_ERROR "SANITIZER must be one of: none, asan, tsan (got '${SANITIZER}')")
endif()

file(GLOB DX_ENGINE_SOURCES CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_SOURCE_DIR}/core/*.cc
  ${CMAKE_CURRENT_SOURCE_DIR}/engine/*.cc
  ${CMAKE_CURRENT_SOURCE_DIR}/audio/*.cc
  ${CMAKE_CURRENT_SOURCE_DIR}/extension/*.cc
  ${CMAKE_CURRENT_SOURCE_DIR}/deusex/*.cc
)
add_library(dx-engine STATIC ${DX_ENGINE_SOURCES})
target_include_directories(dx-engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(dx-engine PUBLIC miniaudio SDL2::SDL2-static)
if(WIN32)
  target_link_libraries(dx-engine PUBLIC ws2_32)
endif()

file(GLOB DX_RENDER_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/render/*.cc)
add_library(dx-render STATIC ${DX_RENDER_SOURCES})
target_include_directories(dx-render PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(dx-render PUBLIC dx-engine glad stb_image)

file(GLOB DX_GAME_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/game/*.cc)
# In builds without the headset version, vr_none.cc takes the place of all other vr_ files.
if(ANDROID OR DEUSEXXR_PCVR)
  list(FILTER DX_GAME_SOURCES EXCLUDE REGEX "/vr_none[.]cc$")
else()
  list(FILTER DX_GAME_SOURCES EXCLUDE REGEX "/game/vr_")
  list(APPEND DX_GAME_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/game/vr_none.cc)
endif()
if(ANDROID)
  find_package(OpenXR REQUIRED CONFIG)
  file(GLOB DX_VR_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/vr/*.cc ${CMAKE_CURRENT_SOURCE_DIR}/vr/android/*.cc)
  add_library(deusex SHARED ${DX_GAME_SOURCES} ${DX_VR_SOURCES})
  set_target_properties(deusex PROPERTIES OUTPUT_NAME "main")
  target_compile_definitions(deusex PRIVATE OPENDEX_HAS_VR=1 DEUSEXXR_VERSION="${DEUSEXXR_VERSION}")
  target_link_libraries(deusex PRIVATE dx-render SDL2::SDL2-static OpenXR::openxr_loader EGL GLESv3 android log atomic)
elseif(DEUSEXXR_PCVR)
  file(GLOB DX_VR_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/vr/*.cc ${CMAKE_CURRENT_SOURCE_DIR}/vr/windows/*.cc)
  add_executable(deusex WIN32 ${DX_GAME_SOURCES} ${DX_VR_SOURCES}
    ${CMAKE_SOURCE_DIR}/cmake/msvc/deusexxr.rc ${CMAKE_SOURCE_DIR}/cmake/msvc/deusexxr.manifest)
  set_target_properties(deusex PROPERTIES OUTPUT_NAME "DeusExXR")
  target_compile_definitions(deusex PRIVATE OPENDEX_HAS_VR=1 DEUSEXXR_VERSION="${DEUSEXXR_VERSION}")
  target_compile_definitions(dx-engine PRIVATE OPENDEX_USER_FOLDER="DeusExXR")
  target_include_directories(deusex SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/vendor/openxr/include)
  target_link_libraries(deusex PRIVATE dx-render SDL2::SDL2-static SDL2::SDL2main opengl32 d3d11 dxgi d3dcompiler bcrypt ole32 advapi32 winhttp
    ${CMAKE_SOURCE_DIR}/vendor/openxr/lib/x64/openxr_loader.lib)
  target_link_options(deusex PRIVATE /STACK:16777216)
  # Everything the game needs lands next to it, ready to run or to pack.
  add_custom_command(TARGET deusex POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/vendor/openxr/lib/x64/openxr_loader.dll $<TARGET_FILE_DIR:deusex>
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/android/app/src/main/assets/dxcontroller $<TARGET_FILE_DIR:deusex>/dxcontroller
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/android/app/src/main/assets/licenses $<TARGET_FILE_DIR:deusex>/licenses
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/DeusExXR-PCVR-Installer/files $<TARGET_FILE_DIR:deusex>)
else()
  add_executable(deusex ${DX_GAME_SOURCES})
  target_link_libraries(deusex PRIVATE dx-render SDL2::SDL2-static SDL2::SDL2main)
endif()
if(DX_NETWORKING)
  file(GLOB DX_NET_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/net/*.cc)
  add_library(dx-net STATIC ${DX_NET_SOURCES})
  target_include_directories(dx-net PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(dx-net PUBLIC dx-engine PRIVATE GameNetworkingSockets::static)
  target_link_libraries(deusex PRIVATE dx-net)
  target_compile_definitions(deusex PRIVATE DX_NETWORKING)
endif()
if(EMSCRIPTEN)
  set(DX_WEB_EXCLUDE *.dll *.exe IpDrv.* IpServer.* D3DDrv.int Galaxy.int GlideDrv.int MeTaLDrv.int
    OpenGlDrv.int OpenGlDrv.ini SGLDrv.int SoftDrv.int WinDrv.int Window.int Setup.int Startup.int)
  list(TRANSFORM DX_WEB_EXCLUDE PREPEND "SHELL:--exclude-file */")
  target_compile_definitions(deusex PRIVATE DEUSEX_GAME_DATA="/game")
  set_target_properties(deusex PROPERTIES OUTPUT_NAME "index" SUFFIX ".html")
  set(DX_WEB_SHELL ${CMAKE_SOURCE_DIR}/cmake/emscripten/shell.html)
  set_property(TARGET deusex APPEND PROPERTY LINK_DEPENDS ${DX_WEB_SHELL})
  target_link_options(deusex PRIVATE
    -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=256MB -sMAXIMUM_MEMORY=4GB -sSTACK_SIZE=16MB
    -sEXPORTED_RUNTIME_METHODS=FS -lidbfs.js
    -sLZ4=1 --use-preload-cache
    --shell-file ${DX_WEB_SHELL}
    "SHELL:--preload-file ${DEUSEX_GAME_DATA}/System@/game/System"
    ${DX_WEB_EXCLUDE}
    "SHELL:--preload-file ${DEUSEX_GAME_DATA}/Maps@/game/Maps"
    "SHELL:--preload-file ${DEUSEX_GAME_DATA}/Music@/game/Music"
    "SHELL:--preload-file ${DEUSEX_GAME_DATA}/Sounds@/game/Sounds"
    "SHELL:--preload-file ${DEUSEX_GAME_DATA}/Textures@/game/Textures"
  )
else()
  target_compile_definitions(deusex PRIVATE DEUSEX_GAME_DATA="${DEUSEX_GAME_DATA}")
endif()

set(DX_TARGETS dx-engine dx-render deusex)
if(DX_NETWORKING)
  list(APPEND DX_TARGETS dx-net)
endif()

file(GLOB DX_COMPILER_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/compiler/*.cc)
add_library(dx-compiler STATIC ${DX_COMPILER_SOURCES})
target_include_directories(dx-compiler PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(dx-compiler PUBLIC dx-engine)
list(APPEND DX_TARGETS dx-compiler)

if(NOT EMSCRIPTEN AND NOT ANDROID AND NOT (DEUSEXXR_PCVR AND SKIP_UT))
  file(GLOB DX_UCC_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ucc/*.cc)
  add_executable(ucc ${DX_UCC_SOURCES})
  target_link_libraries(ucc PRIVATE dx-compiler SDL2::SDL2-static)
  target_compile_definitions(ucc PRIVATE DEUSEX_GAME_DATA="${DEUSEX_GAME_DATA}")
  if(NOT MSVC)
    target_link_options(ucc PRIVATE -static-libstdc++ -static-libgcc)
  endif()
  list(APPEND DX_TARGETS ucc)
endif()

if(NOT ANDROID AND NOT DEUSEXXR_PCVR)
  file(GLOB DX_EDITOR_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/editor/*.cc)
  if(DX_EDITOR_SOURCES)
    add_executable(deused ${DX_EDITOR_SOURCES})
    target_link_libraries(deused PRIVATE dx-render dx-compiler imgui imguizmo SDL2::SDL2-static SDL2::SDL2main)
    target_include_directories(deused SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/vendor/icons)
    target_compile_definitions(deused PRIVATE DEUSEX_GAME_DATA="${DEUSEX_GAME_DATA}")
    target_link_options(deused PRIVATE -static-libstdc++ -static-libgcc)
    list(APPEND DX_TARGETS deused)
  endif()
endif()

option(OPENDE_PGO_GEN "Record what runs most often" OFF)
set(OPENDE_PGO_USE "" CACHE FILEPATH "A recording to tune the program with")

foreach(tgt ${DX_TARGETS})
  target_compile_options(${tgt} PRIVATE ${DEUSEX_WARNINGS})
  if(OPENDE_PGO_GEN AND tgt MATCHES "^(dx-engine|dx-render|deusex)$")
    target_compile_options(${tgt} PRIVATE -fprofile-generate)
    target_compile_definitions(${tgt} PRIVATE OPENDE_PGO_GEN=1)
  elseif(OPENDE_PGO_USE AND tgt MATCHES "^(dx-engine|dx-render|deusex)$")
    target_compile_options(${tgt} PRIVATE -fprofile-use=${OPENDE_PGO_USE} -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date -Wno-backend-plugin)
  endif()

  if(SANITIZER_FLAGS)
    target_compile_options(${tgt} PRIVATE ${SANITIZER_FLAGS} -fno-omit-frame-pointer -g)
    target_link_options(${tgt} PRIVATE ${SANITIZER_FLAGS})
  endif()

  target_compile_options(${tgt} PRIVATE
    $<$<AND:$<CONFIG:Debug>,$<NOT:$<BOOL:${MSVC}>>>:-D_GLIBCXX_ASSERTIONS>
  )
endforeach()

if(OPENDE_PGO_GEN)
  target_link_options(deusex PRIVATE -fprofile-generate)
elseif(OPENDE_PGO_USE)
  target_link_options(deusex PRIVATE -fprofile-use=${OPENDE_PGO_USE})
endif()

if(NOT EMSCRIPTEN AND NOT ANDROID AND NOT MSVC)
  target_link_options(deusex PRIVATE -static-libstdc++ -static-libgcc)
endif()
