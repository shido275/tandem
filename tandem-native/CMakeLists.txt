cmake_minimum_required(VERSION 3.22)
project(Tandem VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
  JUCE
  URL https://github.com/juce-framework/JUCE/archive/refs/tags/8.0.15.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(JUCE)

# ARA SDK 2.3.0 headers and host dispatch library (Apache 2.0), vendored so
# ARA hosting also builds offline. JUCE only enables ARA when the SDK path is
# set before the modules are compiled.
juce_set_ara_sdk_path("${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/ARA_SDK")

# Lua 5.4.7 (MIT) powers the embedded ReaScript engine.
add_library(tandem_lua STATIC
  ThirdParty/lua/src/lapi.c
  ThirdParty/lua/src/lauxlib.c
  ThirdParty/lua/src/lbaselib.c
  ThirdParty/lua/src/lcode.c
  ThirdParty/lua/src/lcorolib.c
  ThirdParty/lua/src/lctype.c
  ThirdParty/lua/src/ldblib.c
  ThirdParty/lua/src/ldebug.c
  ThirdParty/lua/src/ldo.c
  ThirdParty/lua/src/ldump.c
  ThirdParty/lua/src/lfunc.c
  ThirdParty/lua/src/lgc.c
  ThirdParty/lua/src/linit.c
  ThirdParty/lua/src/liolib.c
  ThirdParty/lua/src/llex.c
  ThirdParty/lua/src/lmathlib.c
  ThirdParty/lua/src/lmem.c
  ThirdParty/lua/src/loadlib.c
  ThirdParty/lua/src/lobject.c
  ThirdParty/lua/src/lopcodes.c
  ThirdParty/lua/src/loslib.c
  ThirdParty/lua/src/lparser.c
  ThirdParty/lua/src/lstate.c
  ThirdParty/lua/src/lstring.c
  ThirdParty/lua/src/lstrlib.c
  ThirdParty/lua/src/ltable.c
  ThirdParty/lua/src/ltablib.c
  ThirdParty/lua/src/ltm.c
  ThirdParty/lua/src/lundump.c
  ThirdParty/lua/src/lutf8lib.c
  ThirdParty/lua/src/lvm.c
  ThirdParty/lua/src/lzio.c
)
target_include_directories(tandem_lua PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/lua/src")

if(WIN32)
  target_compile_definitions(tandem_lua PRIVATE LUA_USE_WINDOWS)
else()
  target_compile_definitions(tandem_lua PRIVATE LUA_USE_POSIX LUA_USE_DLOPEN)
endif()

if(MSVC)
  target_compile_options(tandem_lua PRIVATE /w)
else()
  target_compile_options(tandem_lua PRIVATE -w)
endif()

if(UNIX)
  target_link_libraries(tandem_lua PUBLIC ${CMAKE_DL_LIBS})
endif()

juce_add_gui_app(Tandem
  PRODUCT_NAME "Tandem"
  COMPANY_NAME "Tandem Audio"
  BUNDLE_ID "com.tandem.audio"
  VERSION "0.1.0"
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icons/tandem-512.png"
)

juce_generate_juce_header(Tandem)

target_sources(Tandem PRIVATE
  Source/Main.cpp
  Source/Model.h
  Source/Theme.h
  Source/AudioEngine.h
  Source/AudioEngine.cpp
  Source/MainComponent.h
  Source/MainComponent.cpp
  Source/UiKit.h
  Source/TransportBar.cpp
  Source/ArrangementView.cpp
  Source/InspectorPanel.cpp
  Source/MixerPanel.cpp
  Source/AutomationPanel.cpp
  Source/ModulationsPanel.cpp
  Source/SettingsPanel.cpp
  Source/PreferencesComponent.h
  Source/PreferencesComponent.cpp
  Source/ProjectIO.h
  Source/ProjectIO.cpp
  Source/ProjectImport.h
  Source/ProjectImport.cpp
  Source/PianoRollComponent.h
  Source/PianoRollComponent.cpp
  Source/PluginHost.h
  Source/PluginHost.cpp
  Source/ClapPluginFormat.h
  Source/ClapPluginFormat.cpp
  Source/AraPluginInstance.h
  Source/AraPluginInstance.cpp
  Source/ReaScriptEngine.h
  Source/ReaScriptEngine.cpp
  Source/ReaScriptLibrary.h
  Source/ReaScriptLibrary.cpp
  Source/MusicBrainzClient.h
  Source/MusicBrainzClient.cpp
  Source/ProjectDataPanel.cpp
  Source/ScriptsPanel.cpp
)

target_include_directories(Tandem PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/clap/include")

target_compile_definitions(Tandem PRIVATE
  TANDEM_COMMUNITY_SCRIPT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/community-reascripts"
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_MODAL_LOOPS_PERMITTED=1
  JUCE_PLUGINHOST_VST3=1
  JUCE_PLUGINHOST_ARA=1
  JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Tandem,JUCE_PRODUCT_NAME>"
  JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:Tandem,JUCE_VERSION>"
)

# ASIO is a Windows driver model. JUCE ships the ASIO SDK sources and enables
# the driver type when this flag is set, which also shows the ASIO control panel.
if (WIN32)
  target_compile_definitions(Tandem PRIVATE JUCE_ASIO=1)
endif()

if (APPLE)
  target_compile_definitions(Tandem PRIVATE JUCE_PLUGINHOST_AU=1)
endif()

target_link_libraries(Tandem PRIVATE
  tandem_lua
  juce::juce_audio_utils
  juce::juce_audio_processors
  juce::juce_dsp
  PUBLIC
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------------------
# Install rules and packaging (CPack + helper scripts in packaging/)
# ---------------------------------------------------------------------------
include(GNUInstallDirs)

if(WIN32)
  # Keep the executable and the MSVC runtime DLLs together at the install root.
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ".")
endif()
set(CMAKE_INSTALL_SYSTEM_RUNTIME_COMPONENT "Tandem")

include(InstallRequiredSystemLibraries)

# Every Tandem install rule uses the "Tandem" component so CPack can skip
# JUCE's own module and tool install rules, which use "Unspecified".
if(WIN32)
  install(TARGETS Tandem RUNTIME DESTINATION "." COMPONENT Tandem)
  install(FILES packaging/windows/README.txt DESTINATION "." COMPONENT Tandem)
elseif(APPLE)
  install(TARGETS Tandem BUNDLE DESTINATION "." COMPONENT Tandem)
  install(FILES packaging/macos/README.txt DESTINATION "." COMPONENT Tandem)
else()
  install(TARGETS Tandem RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Tandem)
  install(FILES packaging/linux/com.tandem.audio.Tandem.desktop
          DESTINATION "${CMAKE_INSTALL_DATADIR}/applications" COMPONENT Tandem)
  install(FILES packaging/linux/com.tandem.audio.Tandem.metainfo.xml
          DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo" COMPONENT Tandem)
  install(FILES packaging/linux/com.tandem.audio.Tandem.xml
          DESTINATION "${CMAKE_INSTALL_DATADIR}/mime/packages" COMPONENT Tandem)
  install(FILES packaging/icons/tandem.svg
          DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps"
          RENAME com.tandem.audio.Tandem.svg COMPONENT Tandem)
  install(FILES packaging/icons/tandem-128.png
          DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/128x128/apps"
          RENAME com.tandem.audio.Tandem.png COMPONENT Tandem)
  install(FILES packaging/icons/tandem-256.png
          DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps"
          RENAME com.tandem.audio.Tandem.png COMPONENT Tandem)
  install(FILES packaging/icons/tandem-512.png
          DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps"
          RENAME com.tandem.audio.Tandem.png COMPONENT Tandem)
endif()

set(CPACK_PACKAGE_NAME "Tandem")
set(CPACK_PACKAGE_VENDOR "Tandem Audio")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Audio workstation for arranging, recording and mixing")
set(CPACK_PACKAGE_DESCRIPTION "Tandem is a native audio workstation for arranging clips, recording audio, editing piano rolls and mixing tracks.")
set(CPACK_PACKAGE_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
set(CPACK_PACKAGE_VERSION_MINOR ${PROJECT_VERSION_MINOR})
set(CPACK_PACKAGE_VERSION_PATCH ${PROJECT_VERSION_PATCH})
set(CPACK_PACKAGE_CONTACT "Tandem Audio <support@tandem.audio>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://tandem.audio")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Tandem")
set(CPACK_PACKAGE_EXECUTABLES "Tandem;Tandem")
set(CPACK_CREATE_DESKTOP_LINKS "Tandem")
set(CPACK_PACKAGE_CHECKSUM "SHA256")
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};${CMAKE_PROJECT_NAME};Tandem;/")

if(WIN32)
  set(CPACK_GENERATOR "NSIS;ZIP")
  set(CPACK_NSIS_DISPLAY_NAME "Tandem")
  set(CPACK_NSIS_PACKAGE_NAME "Tandem")
  set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
  set(CPACK_NSIS_INSTALLED_ICON_NAME "Tandem.exe")
  set(CPACK_NSIS_MUI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icons/tandem.ico")
  set(CPACK_NSIS_MUI_UNIICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icons/tandem.ico")
  set(CPACK_NSIS_MENU_LINKS "Tandem.exe" "Tandem")
  set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
  set(CPACK_NSIS_MODIFY_PATH OFF)
  set(CPACK_NSIS_URL_INFO_ABOUT "https://tandem.audio")
elseif(APPLE)
  set(CPACK_GENERATOR "DragNDrop;TGZ")
  set(CPACK_DMG_VOLUME_NAME "Tandem ${PROJECT_VERSION}")
  set(CPACK_DMG_FORMAT "UDZO")
  set(CPACK_PACKAGE_ICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icons/tandem.icns")
  set(CPACK_DMG_DISABLE_APPLICATIONS_SYMLINK OFF)
else()
  set(CPACK_GENERATOR "DEB;RPM;TGZ;TXZ;TBZ2;ZIP")
  set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
  set(CPACK_STRIP_FILES ON)

  set(CPACK_DEBIAN_PACKAGE_NAME "tandem")
  set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
  set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
  set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Tandem Audio <support@tandem.audio>")
  set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS OFF)
  set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6 (>= 2.35), libstdc++6, libgcc-s1, libfreetype6, libfontconfig1, libasound2 | libasound2t64")
  set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "libx11-6, libxext6, libxrandr2, libxcursor1, libxinerama1, libxrender1, libxfixes3, libxcomposite1")
  set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
      "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/postinst;${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/postrm")
  set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")

  set(CPACK_RPM_PACKAGE_NAME "tandem")
  set(CPACK_RPM_PACKAGE_SUMMARY "Audio workstation for arranging, recording and mixing")
  set(CPACK_RPM_PACKAGE_DESCRIPTION "${CPACK_PACKAGE_DESCRIPTION}")
  set(CPACK_RPM_PACKAGE_LICENSE "Proprietary")
  set(CPACK_RPM_PACKAGE_GROUP "Applications/Multimedia")
  set(CPACK_RPM_PACKAGE_REQUIRES "freetype, fontconfig, alsa-lib, libstdc++, glibc")
  set(CPACK_RPM_PACKAGE_AUTOREQ OFF)
  set(CPACK_RPM_PACKAGE_AUTOPROV OFF)
  set(CPACK_RPM_FILE_NAME "RPM-DEFAULT")

  add_custom_target(package-appimage
    COMMAND ${CMAKE_COMMAND} -E env "TANDEM_VERSION=${PROJECT_VERSION}"
            bash "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/build-appimage.sh"
                 "${CMAKE_BINARY_DIR}" "${CMAKE_BINARY_DIR}/packages"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)

  add_custom_target(package-snap
    COMMAND ${CMAKE_COMMAND} -E env "TANDEM_VERSION=${PROJECT_VERSION}"
            bash "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/build-snap.sh"
                 "${CMAKE_BINARY_DIR}" "${CMAKE_BINARY_DIR}/packages"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)

  add_custom_target(package-arch
    COMMAND ${CMAKE_COMMAND} -E env "TANDEM_VERSION=${PROJECT_VERSION}"
            bash "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/build-arch.sh"
                 "${CMAKE_BINARY_DIR}" "${CMAKE_BINARY_DIR}/packages"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)

  add_custom_target(package-linux-extra
    DEPENDS package-appimage package-snap package-arch)
endif()

include(CPack)
