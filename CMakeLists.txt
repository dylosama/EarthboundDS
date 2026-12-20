cmake_minimum_required(VERSION 3.16)
project(ebthor C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

file(GLOB LAKESNES CONFIGURE_DEPENDS third_party/lakesnes/*.c)
add_library(lakesnes STATIC ${LAKESNES})
target_include_directories(lakesnes PUBLIC third_party/lakesnes)
target_compile_options(lakesnes PRIVATE -w)

# RetroAchievements (rcheevos, MIT): the runtime, the web API and ROM hashing (cartridge
# games only: no disc, zip or encrypted formats).
file(GLOB RCHEEVOS CONFIGURE_DEPENDS third_party/rcheevos/src/rapi/*.c third_party/rcheevos/src/rcheevos/*.c)
list(APPEND RCHEEVOS
  third_party/rcheevos/src/rc_client.c third_party/rcheevos/src/rc_compat.c
  third_party/rcheevos/src/rc_util.c third_party/rcheevos/src/rc_version.c
  third_party/rcheevos/src/rhash/hash.c third_party/rcheevos/src/rhash/hash_rom.c
  third_party/rcheevos/src/rhash/md5.c)
add_library(rcheevos STATIC ${RCHEEVOS})
target_include_directories(rcheevos PUBLIC third_party/rcheevos/include)
target_compile_definitions(rcheevos PUBLIC RC_DISABLE_LUA RC_HASH_NO_DISC RC_HASH_NO_ZIP RC_HASH_NO_ENCRYPTED)
target_compile_options(rcheevos PRIVATE -w)

file(GLOB ENGINE CONFIGURE_DEPENDS src/engine/*.cpp)
add_library(ebengine STATIC ${ENGINE})
target_include_directories(ebengine PUBLIC src/engine)
target_link_libraries(ebengine PUBLIC lakesnes rcheevos)

# Dev tools also build for Android (EBT_TOOLS=ON) so they can run on the device over adb.
option(EBT_TOOLS "Build the dev tools on Android" OFF)
if(NOT ANDROID OR EBT_TOOLS)
  add_executable(headless tools/headless.cpp)
  target_include_directories(headless PRIVATE third_party/stb)
  target_link_libraries(headless ebengine z)

  add_executable(trace tools/trace.cpp)
  target_link_libraries(trace ebengine)

  find_package(SDL2 QUIET)
  if(SDL2_FOUND)
    add_executable(ebthor src/platform/sdl_main.cpp)
    target_link_libraries(ebthor ebengine SDL2::SDL2)
    find_package(OpenGL QUIET)
    if(OpenGL_FOUND)
      target_compile_definitions(ebthor PRIVATE EBT_HAS_GL=1)
      target_link_libraries(ebthor OpenGL::GL)
    endif()
  else()
    message(STATUS "SDL2 not found: skipping the desktop frontend")
  endif()
endif()
