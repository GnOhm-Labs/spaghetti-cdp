# MSYS2 UCRT64:  CC=clang CXX=clang++ cmake -S . -B build -G Ninja && ninja -C build
# The CDP programs are expected in bin/ (see README.md).
cmake_minimum_required(VERSION 3.16)
project(cdp_render CXX)
set(CMAKE_CXX_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(VST3_SDK "L:/SoftNorns/deps-win/vst3sdk" CACHE PATH "github.com/steinbergmedia/vst3sdk")
set(P ${VST3_SDK}/public.sdk/source)
set(B ${VST3_SDK}/base/source)
set(I ${VST3_SDK}/pluginterfaces/base)

add_library(sdk OBJECT
  ${I}/coreiids.cpp ${I}/funknown.cpp ${I}/ustring.cpp ${I}/conststringtable.cpp
  ${B}/baseiids.cpp ${B}/fbuffer.cpp ${B}/fdebug.cpp ${B}/fobject.cpp ${B}/fstreamer.cpp ${B}/fstring.cpp
  ${B}/updatehandler.cpp ${VST3_SDK}/base/thread/source/flock.cpp
  ${P}/common/commoniids.cpp ${P}/common/pluginview.cpp ${P}/common/memorystream.cpp
  ${P}/vst/vstinitiids.cpp ${P}/vst/vstsinglecomponenteffect.cpp
  ${P}/vst/vstcomponentbase.cpp ${P}/vst/vstbus.cpp ${P}/vst/vstparameters.cpp
  ${P}/main/pluginfactory.cpp ${P}/main/moduleinit.cpp)
target_include_directories(sdk PUBLIC ${VST3_SDK})
target_compile_definitions(sdk PUBLIC RELEASE=1 NDEBUG _WIN32_WINNT=0x0A00)

set(LIBS gdiplus ole32 comdlg32 shell32 uuid winhttp)
set(VST3_OUT "L:/VST3-Test" CACHE PATH "the one folder the DAW scans for test plugins")
set(BUNDLE "${VST3_OUT}/Spaghetti CDP.vst3/Contents")

add_library(plugin MODULE src/plugin.cpp ${P}/main/dllmain.cpp)
target_link_libraries(plugin PRIVATE sdk ${LIBS})
# all of the runtime inside: the DAW has no MSYS2 on its path
target_link_options(plugin PRIVATE -static)
set_target_properties(plugin PROPERTIES PREFIX "" SUFFIX ".vst3" OUTPUT_NAME "Spaghetti CDP"
  LIBRARY_OUTPUT_DIRECTORY "${BUNDLE}/x86_64-win")
add_custom_command(TARGET plugin POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/bin" "${BUNDLE}/Resources/cdp"
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/cdp8/LICENSE" "${BUNDLE}/Resources/LICENSE-CDP8.txt"
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/LICENSE-CDP.sc.txt" "${BUNDLE}/Resources/LICENSE-CDP.sc.txt"
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/LICENSE.txt" "${BUNDLE}/Resources/LICENSE.txt"
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/LICENSE-VST3.txt" "${BUNDLE}/Resources/LICENSE-VST3.txt"
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/LICENSE-runtime.txt" "${BUNDLE}/Resources/LICENSE-runtime.txt"
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/Manual.pdf" "${BUNDLE}/Resources/Manual.pdf")

add_executable(plugin-test test/plugin_test.cpp ${P}/vst/hosting/eventlist.cpp)
target_link_libraries(plugin-test PRIVATE sdk ${LIBS})
target_link_options(plugin-test PRIVATE -static)

add_executable(procs-test test/procs_test.cpp)
target_link_options(procs-test PRIVATE -static)

# loads other makers' VST3 effects, in a process of its own so that they cannot take the DAW down
set(H ${P}/vst/hosting)
add_executable(vsthost src/vsthost.cpp ${H}/module.cpp ${H}/module_win32.cpp ${H}/hostclasses.cpp
  ${H}/pluginterfacesupport.cpp ${H}/parameterchanges.cpp ${P}/common/commonstringconvert.cpp ${P}/vst/utility/stringconvert.cpp)
target_link_libraries(vsthost PRIVATE sdk ${LIBS})
target_link_options(vsthost PRIVATE -static -municode)
set_target_properties(vsthost PROPERTIES OUTPUT_NAME "cdp-vsthost" RUNTIME_OUTPUT_DIRECTORY "${BUNDLE}/Resources/host")

# a small effect of our own, so that the tests run no one else's plugin
add_library(testfx MODULE test/testfx.cpp ${P}/main/dllmain.cpp)
target_link_libraries(testfx PRIVATE sdk ${LIBS})
target_link_options(testfx PRIVATE -static)
set_target_properties(testfx PROPERTIES PREFIX "" SUFFIX ".vst3" OUTPUT_NAME "CDPTestFx"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/testfx")
add_dependencies(plugin-test vsthost testfx)
target_compile_definitions(plugin-test PRIVATE HOST_EXE="$<TARGET_FILE:vsthost>" FX_DIR="${CMAKE_BINARY_DIR}/testfx"
  SELF_VST="${VST3_OUT}/Spaghetti CDP.vst3")

# the program that runs without a DAW
set(APP "${CMAKE_SOURCE_DIR}/standalone")
enable_language(RC)
add_executable(standalone WIN32 src/standalone.cpp res/standalone.rc)
target_link_libraries(standalone PRIVATE sdk ${LIBS} winmm)
target_link_options(standalone PRIVATE -static -municode)
set_target_properties(standalone PROPERTIES OUTPUT_NAME "Spaghetti CDP" RUNTIME_OUTPUT_DIRECTORY "${APP}")
add_dependencies(standalone vsthost)
add_custom_command(TARGET standalone POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/bin" "${APP}/Resources/cdp"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${BUNDLE}/Resources/host" "${APP}/Resources/host"
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/Manual.pdf" "${APP}/Resources/Manual.pdf"
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/cdp8/LICENSE" "${APP}/LICENSE-CDP8.txt"
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/LICENSE.txt" "${CMAKE_SOURCE_DIR}/LICENSE-CDP.sc.txt"
    "${CMAKE_SOURCE_DIR}/LICENSE-VST3.txt"
    "${CMAKE_SOURCE_DIR}/LICENSE-runtime.txt" "${APP}")

add_executable(standalone-test test/standalone_test.cpp)
target_link_libraries(standalone-test PRIVATE sdk ${LIBS} winmm)
target_link_options(standalone-test PRIVATE -static -municode)
set_target_properties(standalone-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${APP}")

# the manual's pictures, drawn on demand: ninja -C build manual-shots
add_executable(manual-shots EXCLUDE_FROM_ALL test/manual_shots.cpp ${P}/vst/hosting/eventlist.cpp)
target_link_libraries(manual-shots PRIVATE sdk ${LIBS})
target_link_options(manual-shots PRIVATE -static)
