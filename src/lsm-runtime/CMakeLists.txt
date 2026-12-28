if(WIN32)
add_library(lsm-appman STATIC
    src/app_registry.cpp
    src/guest_bridge.cpp
    src/shell_integration.cpp
    src/provisioner.cpp
    src/install_progress.cpp
    src/runtime_host.cpp
    src/window_streamer.cpp
    src/setup_assistant.cpp
    src/runtime_storage.cpp
    src/setup_options_windows.cpp
    src/app_installer.cpp
    src/webdav_server.cpp
    src/updater.cpp
    src/smbios.cpp
    src/disk_import.cpp
    src/vm_import.cpp
    src/vm_install.cpp
    src/setup_options_sip.cpp
    src/fresh_install_linux.cpp
    src/shared_folders_linux.cpp
    src/guest_session_policy_linux.cpp
    src/guest_app_sync_linux.cpp
)
target_include_directories(lsm-appman PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(lsm-appman PUBLIC
    lsm-core
    lsm-compositor
    lsm-services
    ws2_32
    ole32
    shell32
    advapi32
    psapi
    winhttp
    bcrypt
)

add_executable(lsm src/lsm_cli.cpp)
target_link_libraries(lsm PRIVATE
    lsm-core
    lsm-compositor
    lsm-services
    lsm-appman
)

add_executable(lsmd src/lsmd.cpp)
target_link_libraries(lsmd PRIVATE
    lsm-core
    lsm-compositor
    lsm-services
    lsm-appman
    ws2_32
    setupapi
)

add_executable(LsmManager WIN32 src/lsm_manager_launcher.cpp src/runtime_password.cpp)
target_include_directories(LsmManager PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
# WebView2 SDK acquisition: the SDK is not vendored in this repository
# (third_party/webview2 does not exist). By default the pinned NuGet
# package is downloaded at configure time and verified by SHA-256;
# pass -DLSM_WEBVIEW2_DIR=<extracted SDK> for an offline build.
# The pinned version matches THIRD_PARTY_NOTICES.md.
set(LSM_WEBVIEW2_VERSION "1.0.4370.26")
set(LSM_WEBVIEW2_DIR "" CACHE PATH
    "Extracted Microsoft.Web.WebView2 SDK (empty: download the pinned NuGet package)")
if(NOT LSM_WEBVIEW2_DIR)
    include(FetchContent)
    FetchContent_Declare(lsm_webview2_sdk
        URL "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/${LSM_WEBVIEW2_VERSION}/microsoft.web.webview2.${LSM_WEBVIEW2_VERSION}.nupkg"
        URL_HASH "SHA256=1c0dacac84b70109b3fd42f90c53a0ba942abc3a87590d7a4e0ccd86e4a06cf4"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(lsm_webview2_sdk)
    set(LSM_WEBVIEW2_DIR "${lsm_webview2_sdk_SOURCE_DIR}")
endif()
if(CMAKE_GENERATOR_PLATFORM MATCHES "ARM64" OR CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64")
    set(LSM_WEBVIEW2_ARCH "arm64")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(LSM_WEBVIEW2_ARCH "x64")
else()
    set(LSM_WEBVIEW2_ARCH "x86")
endif()
foreach(required
        "${LSM_WEBVIEW2_DIR}/build/native/include/WebView2.h"
        "${LSM_WEBVIEW2_DIR}/build/native/${LSM_WEBVIEW2_ARCH}/WebView2LoaderStatic.lib")
    if(NOT EXISTS "${required}")
        message(FATAL_ERROR
            "WebView2 SDK incomplete: ${required} not found. "
            "Delete the build directory to re-download Microsoft.Web.WebView2 "
            "${LSM_WEBVIEW2_VERSION}, or pass -DLSM_WEBVIEW2_DIR=<extracted SDK>.")
    endif()
endforeach()
target_include_directories(LsmManager PRIVATE
    "${LSM_WEBVIEW2_DIR}/build/native/include"
)
target_link_libraries(LsmManager PRIVATE
    lsm-core
    "${LSM_WEBVIEW2_DIR}/build/native/${LSM_WEBVIEW2_ARCH}/WebView2LoaderStatic.lib"
    dwmapi
    ole32
    ws2_32
    shell32
    advapi32
)

# Target of every Mac app's Start menu / Desktop shortcut (GUI subsystem: no console flash).
add_executable(lsmlaunch WIN32 src/lsm_app_launcher.cpp)
target_include_directories(lsmlaunch PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../lsm-core/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(lsmlaunch PRIVATE ws2_32 shell32)

# App icon: compiled with rc.exe directly (the Ninja RC rule passes "-I dir", which this rc rejects).
set(LSM_RES "${CMAKE_CURRENT_BINARY_DIR}/lsm.res")
add_custom_command(OUTPUT "${LSM_RES}"
    COMMAND "${CMAKE_RC_COMPILER}" /nologo /fo "${LSM_RES}" "${CMAKE_CURRENT_SOURCE_DIR}/lsm.rc"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/lsm.rc" "${CMAKE_SOURCE_DIR}/assets/brand/lsm.ico"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
add_custom_target(lsm_icon_res DEPENDS "${LSM_RES}")
foreach(t lsm lsmd LsmManager lsmlaunch)
    add_dependencies(${t} lsm_icon_res)
    target_link_options(${t} PRIVATE "${LSM_RES}")
endforeach()

# UTF-8 active code page (parity item 217): the four shipped
# executables carry lsm.manifest so narrow argv, environment,
# filesystem and CreateProcessA strings are UTF-8 like the
# Manager/daemon JSON bodies and root.txt already are, instead of
# the system ANSI code page. The Qt Manager app is Linux-only and
# the unit-test executables are not shipped, so neither gets it;
# Windows CI proves the embedding by inspecting a non-ACP path.
foreach(t lsm lsmd LsmManager lsmlaunch)
    target_sources(${t} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/lsm.manifest")
endforeach()

else()
add_library(lsm-appman STATIC
    src/app_registry.cpp
    src/guest_bridge_linux.cpp
    src/shell_integration_linux.cpp
    src/provisioner_linux.cpp
    src/install_progress.cpp
    src/fresh_install_linux.cpp
    src/setup_assistant.cpp
    src/setup_options_linux.cpp
    src/setup_options_sip.cpp
    src/smbios.cpp
    src/tcc_grant_linux.cpp
    src/disk_import.cpp
    src/vm_import.cpp
    src/vm_install.cpp
    src/guest_session_policy_linux.cpp
    src/guest_app_sync_linux.cpp
    src/webdav_server_linux.cpp
    src/shared_folders_linux.cpp
    src/updater_linux.cpp
)
target_include_directories(lsm-appman PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(lsm-appman PUBLIC lsm-core lsm-compositor lsm-services pthread)

add_executable(lsm src/lsm_cli_linux.cpp)
target_link_libraries(lsm PRIVATE lsm-core lsm-compositor lsm-services lsm-appman)

add_executable(lsmd src/lsmd_linux.cpp)
target_link_libraries(lsmd PRIVATE lsm-core lsm-compositor lsm-services lsm-appman)

add_executable(lsmlaunch src/lsm_cli_linux.cpp)
target_link_libraries(lsmlaunch PRIVATE lsm-core lsm-compositor lsm-services lsm-appman)
endif()
