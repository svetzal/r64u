cmake_minimum_required(VERSION 3.21)

project(r64u
    VERSION 0.14.0
    DESCRIPTION "Remote access tool for Commodore 64 Ultimate devices"
    LANGUAGES CXX
)

# Generate version header from CMake project version
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/src/version.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/version.h
    @ONLY
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Export compile commands for clang-tidy and IDE integration
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Quality tooling (formatting, static analysis, coverage, sanitizers)
include(cmake/Quality.cmake)

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Network
    Multimedia
    Sql
)

find_package(ZLIB REQUIRED)

set(SOURCES
    src/main.cpp
    src/utils/logging.cpp
    src/mainwindow.cpp
    src/ui/preferencesdialog.cpp
    src/ui/configitemspanel.cpp
    src/ui/connectionstatuswidget.cpp
    src/ui/drivestatuswidget.cpp
    src/ui/pathnavigationwidget.cpp
    src/ui/transferqueuewidget.cpp
    src/ui/filedetailspanel.cpp
    src/ui/videodisplaywidget.cpp
    src/ui/c64screenwidget.cpp
    src/core/c64screencore.cpp
    src/ui/filebrowserwidget.cpp
    src/ui/localfilebrowserwidget.cpp
    src/ui/remotefilebrowserwidget.cpp
    src/ui/remotefilebrowsercontroller.cpp
    src/ui/refreshpolicymanager.cpp
    src/ui/transferprogresswidget.cpp
    src/ui/batchprogresswidget.cpp
    src/ui/transferprogresscontainer.cpp
    src/ui/transferconfirmationdialogs.cpp
    src/ui/explorepanel.cpp
    src/ui/explorepanelcore.cpp
    src/ui/fileactioncontroller.cpp
    src/ui/dialogerrorpresenter.cpp
    src/ui/explorefavoritescontroller.cpp
    src/ui/explorecontextmenucontroller.cpp
    src/ui/explorenavigationcontroller.cpp
    src/ui/navigationviewadapter.cpp
    src/ui/menubarbuilder.cpp
    src/ui/systemtoolbarbuilder.cpp
    src/ui/databasedownloadcontroller.cpp
    src/ui/databasedownloadview.cpp
    src/ui/connectiontesthandler.cpp
    src/ui/devicefinderdialog.cpp
    src/ui/qmessageboxrelocationprompt.cpp
    src/ui/previewcoordinator.cpp
    src/ui/panelcoordinator.cpp
    src/ui/connectionuicontroller.cpp
    src/ui/transferpanel.cpp
    src/ui/viewpanel.cpp
    src/ui/configpanel.cpp
    src/ui/playlistwidget.cpp
    src/ui/theme.cpp
    src/ui/filepreview/c64previewbase.cpp
    src/ui/filepreview/textfilepreview.cpp
    src/ui/filepreview/diskimagepreview.cpp
    src/ui/filepreview/sidfilepreview.cpp
    src/ui/filepreview/defaultfilepreview.cpp
    src/services/irestclient.cpp
    src/services/c64urestclient.cpp
    src/services/iftpclient.cpp
    src/services/c64uftpclient.cpp
    src/services/deviceconnectionmanager.cpp
    src/services/saveddeviceservice.cpp
    src/services/idevicediscoveryservice.cpp
    src/services/devicediscoveryservice.cpp
    src/services/devicerelocationcoordinator.cpp
    src/services/configfileloaderservice.cpp
    src/services/filepreviewservice.cpp
    src/services/transferservice.cpp
    src/services/ierroremitter.cpp
    src/services/errorhandler.cpp
    src/services/errorsourceconnector.cpp
    src/services/errorsourceconnector_streaming.cpp
    src/services/statusmessageservice.cpp
    src/services/istreamcontrolservice.cpp
    src/services/ivideostreamreceiverservice.cpp
    src/services/iaudiostreamreceiverservice.cpp
    src/services/iaudioplaybackservice.cpp
    src/services/streamcontrolservice.cpp
    src/services/streamingservice.cpp
    src/services/udpstreamsocket.cpp
    src/services/videostreamreceiverservice.cpp
    src/services/audiostreamreceiverservice.cpp
    src/services/audioplaybackservice.cpp
    src/services/keyboardinputservice.cpp
    src/core/petsciiconverter.cpp
    src/core/diskimagereader.cpp
    src/core/sidfileparser.cpp
    src/services/favoritesservice.cpp
    src/core/favoritescore.cpp
    src/core/configfiltercore.cpp
    src/core/favoritesuicore.cpp
    src/core/filebrowsercore.cpp
    src/core/dropcore.cpp
    src/core/fileactioncore.cpp
    src/core/filetypecore.cpp
    src/core/diskbootsequencecore.cpp
    src/services/diskbootsequenceservice.cpp
    src/core/filemetadatacore.cpp
    src/core/ftpcore.cpp
    src/core/remotefiletreecore.cpp
    src/ftp/ftpcommandqueue.cpp
    src/ftp/ftptransferstate.cpp
    src/services/ftpresponsehandler.cpp
    src/core/streamadvicecore.cpp
    src/core/devicediscoverycore.cpp
    src/core/c64inputcore.cpp
    src/core/hostkeycore.cpp
    src/core/joystickcore.cpp
    src/core/restresponsecore.cpp
    src/core/audiostreamcore.cpp
    src/core/audiopacketsequencer.cpp
    src/core/audioplayoutbuffer.cpp
    src/core/videostreamcore.cpp
    src/core/videoframeplayout.cpp
    src/core/avicore.cpp
    src/services/videorecordingservice.cpp
    src/services/screenshotservice.cpp
    src/services/localfileoperationsservice.cpp
    src/services/vic2frameconverter.cpp
    src/services/remotefileoperationsservice.cpp
    src/services/playlistservice.cpp
    src/core/playlistcore.cpp
    src/core/transfercore.cpp
    src/core/transferconfirmcore.cpp
    src/core/transferlistingcore.cpp
    src/core/transferdecisioncore.cpp
    src/core/transferftpcore.cpp
    src/services/ilocalfilesystemservice.cpp
    src/services/localfilesystemservice.cpp
    src/services/ifiledownloaderservice.cpp
    src/services/httpfiledownloaderservice.cpp
    src/services/cacheddownloadservice.cpp
    src/core/songlengthsparser.cpp
    src/services/songlengthsdatabaseservice.cpp
    src/core/hvscparser.cpp
    src/services/hvscmetadataservice.cpp
    src/services/gamebase64service.cpp
    src/services/servicefactory.cpp
    src/services/configurationservice.cpp
    src/services/deviceactionservice.cpp
    src/ui/systemcommandcontroller.cpp
    src/services/streamingdiagnosticsservice.cpp
    src/ui/streamingdiagnosticswidget.cpp
    src/models/remotefilemodel.cpp
    src/models/localfileproxymodel.cpp
    src/models/transferqueue.cpp
    src/services/transfermanager.cpp
    src/services/transferwiring.cpp
    src/services/singlefileenqueuehandler.cpp
    src/services/transferhandlerbase.cpp
    src/services/transferdeletehandler.cpp
    src/services/transferdispatchhandler.cpp
    src/services/transferftphandler.cpp
    src/services/batchmanager.cpp
    src/services/transfertimeoutmanager.cpp
    src/services/transfereventhandler.cpp
    src/models/configurationmodel.cpp
    src/ftp/recursivescancoordinator.cpp
    src/ftp/remotedirectorycoordinator.cpp
    src/ftp/folderoperationcoordinator.cpp
    src/ftp/remotelistingcoordinator.cpp
)

set(HEADERS
    src/mainwindow.h
    src/ui/preferencesdialog.h
    src/ui/configitemspanel.h
    src/ui/connectionstatuswidget.h
    src/ui/drivestatuswidget.h
    src/ui/pathnavigationwidget.h
    src/ui/transferqueuewidget.h
    src/ui/filedetailspanel.h
    src/ui/videodisplaywidget.h
    src/ui/filebrowserwidget.h
    src/ui/localfilebrowserwidget.h
    src/ui/remotefilebrowserwidget.h
    src/ui/remotefilebrowsercontroller.h
    src/ui/refreshpolicymanager.h
    src/ui/transferprogresswidget.h
    src/ui/batchprogresswidget.h
    src/ui/transferprogresscontainer.h
    src/ui/transferconfirmationdialogs.h
    src/ui/explorepanel.h
    src/ui/explorepanelcore.h
    src/ui/fileactioncontroller.h
    src/ui/dialogerrorpresenter.h
    src/services/ierrorpresenter.h
    src/services/errortypes.h
    src/services/ierroremitter.h
    src/ui/explorefavoritescontroller.h
    src/ui/explorecontextmenucontroller.h
    src/ui/explorenavigationcontroller.h
    src/ui/inavigationview.h
    src/ui/navigationviewadapter.h
    src/ui/menubarbuilder.h
    src/ui/systemtoolbarbuilder.h
    src/ui/databasedownloadcontroller.h
    src/ui/connectiontesthandler.h
    src/ui/devicefinderdialog.h
    src/ui/qmessageboxrelocationprompt.h
    src/ui/idetailsdisplay.h
    src/ui/ipanel.h
    src/ui/previewcoordinator.h
    src/ui/panelcoordinator.h
    src/ui/iconnectionstatusview.h
    src/ui/connectionuicontroller.h
    src/ui/transferpanel.h
    src/ui/viewpanel.h
    src/ui/configpanel.h
    src/ui/playlistwidget.h
    src/ui/theme.h
    src/core/themecore.h
    src/core/pixeliconcore.h
    src/ui/pixelicons.h
    src/core/c64screenstyle.h
    src/core/c64screencore.h
    src/ui/c64screenwidget.h
    src/ui/filepreview/ifilepreview.h
    src/ui/filepreview/c64previewbase.h
    src/ui/filepreview/textfilepreview.h
    src/ui/filepreview/diskimagepreview.h
    src/ui/filepreview/sidfilepreview.h
    src/ui/filepreview/defaultfilepreview.h
    src/services/c64urestclient.h
    src/services/c64uftpclient.h
    src/services/deviceconnectionmanager.h
    src/services/saveddeviceservice.h
    src/services/idevicediscoveryservice.h
    src/services/devicediscoveryservice.h
    src/services/irelocationprompt.h
    src/services/devicerelocationcoordinator.h
    src/services/configfileloaderservice.h
    src/services/filepreviewservice.h
    src/services/transferservice.h
    src/services/errorhandler.h
    src/services/statusmessageservice.h
    src/services/icredentialstore.h
    src/services/systemcredentialstore.h
    src/services/istreamcontrolservice.h
    src/services/ivideostreamreceiverservice.h
    src/services/iaudiostreamreceiverservice.h
    src/services/iaudioplaybackservice.h
    src/services/inetworkinterfaceprovider.h
    src/services/networkinterfaceprovider.h
    src/services/streamcontrolservice.h
    src/services/streamingservice.h
    src/services/udpstreamsocket.h
    src/services/videostreamreceiverservice.h
    src/services/audiostreamreceiverservice.h
    src/services/audioplaybackservice.h
    src/services/keyboardinputservice.h
    src/core/petsciiconverter.h
    src/core/diskimagereader.h
    src/core/sidfileparser.h
    src/services/favoritesservice.h
    src/core/favoritescore.h
    src/core/configfiltercore.h
    src/core/favoritesuicore.h
    src/core/filebrowsercore.h
    src/core/fileactioncore.h
    src/core/filetypecore.h
    src/core/diskbootsequencecore.h
    src/services/diskbootsequenceservice.h
    src/core/filemetadatacore.h
    src/core/ftpcore.h
    src/core/remotefiletreecore.h
    src/ftp/ftpcommandqueue.h
    src/ftp/ftptransferstate.h
    src/core/streamadvicecore.h
    src/core/devicediscoverycore.h
    src/core/c64inputcore.h
    src/core/hostkeycore.h
    src/core/joystickcore.h
    src/core/restresponsecore.h
    src/core/audiostreamcore.h
    src/core/audiopacketsequencer.h
    src/core/audioplayoutbuffer.h
    src/core/videostreamcore.h
    src/core/videoframeplayout.h
    src/core/playbackcore.h
    src/core/avicore.h
    src/services/videorecordingservice.h
    src/services/vic2frameconverter.h
    src/services/remotefileoperationsservice.h
    src/services/playlistservice.h
    src/core/playlistcore.h
    src/core/transfercore.h
    src/core/transfertypes.h
    src/services/ilocalfilesystemservice.h
    src/services/localfilesystemservice.h
    src/services/ifiledownloaderservice.h
    src/services/httpfiledownloaderservice.h
    src/services/cacheddownloadservice.h
    src/services/songlengthsdatabaseservice.h
    src/services/hvscmetadataservice.h
    src/services/gamebase64service.h
    src/services/servicefactory.h
    src/services/configurationservice.h
    src/services/deviceactionservice.h
    src/services/metadataservicebundle.h
    src/ui/systemcommandcontroller.h
    src/services/streamingdiagnosticsservice.h
    src/services/localfileoperationsservice.h
    src/ui/streamingdiagnosticswidget.h
    src/utils/rollingstats.h
    src/models/remotefilemodel.h
    src/models/localfileproxymodel.h
    src/models/transferqueue.h
    src/services/transfermanager.h
    src/services/transferwiring.h
    src/services/singlefileenqueuehandler.h
    src/services/transferhandlerbase.h
    src/services/transferdeletehandler.h
    src/services/transferdispatchhandler.h
    src/services/transferftphandler.h
    src/services/batchmanager.h
    src/services/transfertimeoutmanager.h
    src/services/transfereventhandler.h
    src/models/configurationmodel.h
    src/ftp/recursivescancoordinator.h
    src/ftp/remotedirectorycoordinator.h
    src/ftp/folderoperationcoordinator.h
)

# Where the device password is kept. A library of its own, so that the opt-in test of this
# computer's credential store exercises exactly what the app uses.
add_library(platformkeychain STATIC src/services/platformkeychain.h)
target_include_directories(platformkeychain PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(platformkeychain PUBLIC Qt6::Core)
if(APPLE)
    target_sources(platformkeychain PRIVATE src/services/platformkeychain_mac.mm)
    target_link_libraries(platformkeychain PRIVATE
        "-framework Security"
        "-framework Foundation"
    )
elseif(WIN32)
    target_sources(platformkeychain PRIVATE src/services/platformkeychain_win.cpp)
    target_link_libraries(platformkeychain PRIVATE advapi32)
else()
    option(REQUIRE_LIBSECRET "Fail when libsecret is missing, instead of building without password storage" OFF)
    find_package(PkgConfig)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(LIBSECRET IMPORTED_TARGET libsecret-1)
    endif()
    if(LIBSECRET_FOUND)
        target_sources(platformkeychain PRIVATE src/services/platformkeychain_linux.cpp)
        target_link_libraries(platformkeychain PRIVATE PkgConfig::LIBSECRET)
    elseif(REQUIRE_LIBSECRET)
        message(FATAL_ERROR "libsecret-1 was not found with pkg-config (Debian/Ubuntu: libsecret-1-dev pkg-config)")
    else()
        message(WARNING "libsecret-1 was not found with pkg-config, so r64u will not save device passwords. "
            "Install it (Debian/Ubuntu: libsecret-1-dev pkg-config) and configure again.")
        target_sources(platformkeychain PRIVATE src/services/platformkeychain_stub.cpp)
    endif()
endif()

set(RESOURCES
    resources/r64u.qrc
)

if(APPLE)
    set(MACOSX_BUNDLE_ICON_FILE app.icns)
    set(APP_ICON_MACOS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/app.icns")

    # Only include icon if it exists
    if(EXISTS ${APP_ICON_MACOS})
        set_source_files_properties(${APP_ICON_MACOS} PROPERTIES
            MACOSX_PACKAGE_LOCATION "Resources"
        )
        set(ICON_FILES ${APP_ICON_MACOS})
    else()
        set(ICON_FILES "")
    endif()

    add_executable(r64u MACOSX_BUNDLE
        ${SOURCES}
        ${HEADERS}
        ${RESOURCES}
        ${ICON_FILES}
    )

    set_target_properties(r64u PROPERTIES
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.svetzal.r64u"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}"
        MACOSX_BUNDLE_BUNDLE_NAME "r64u"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/resources/Info.plist.in"
    )
elseif(WIN32)
    # Windows resource file for embedding the application icon
    set(WIN_RESOURCES "${CMAKE_CURRENT_SOURCE_DIR}/resources/app.rc")

    add_executable(r64u WIN32
        ${SOURCES}
        ${HEADERS}
        ${RESOURCES}
        ${WIN_RESOURCES}
    )
else()
    add_executable(r64u
        ${SOURCES}
        ${HEADERS}
        ${RESOURCES}
    )
endif()

target_include_directories(r64u PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)

target_link_libraries(r64u PRIVATE
    platformkeychain
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::Multimedia
    Qt6::Sql
    ZLIB::ZLIB
)

install(TARGETS r64u
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# Tests
option(BUILD_TESTS "Build unit tests" ON)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# =============================================================================
# CPack Configuration - Platform installers
# =============================================================================
include(InstallRequiredSystemLibraries)

# Common package metadata
set(CPACK_PACKAGE_NAME "r64u")
set(CPACK_PACKAGE_VENDOR "r64u Project")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_DESCRIPTION "r64u provides remote access to Commodore 64 Ultimate devices (Ultimate 64, 1541 Ultimate II+) over your local network. Browse files, play SID music, launch programs, transfer files, and stream live video/audio.")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VERSION_MAJOR "${PROJECT_VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${PROJECT_VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "${PROJECT_VERSION_PATCH}")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/svetzal/r64u")
set(CPACK_PACKAGE_CONTACT "r64u@example.com")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")

# Package file naming
set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")

# -----------------------------------------------------------------------------
# macOS DMG Configuration
# -----------------------------------------------------------------------------
if(APPLE)
    set(CPACK_GENERATOR "DragNDrop")
    set(CPACK_DMG_VOLUME_NAME "${CPACK_PACKAGE_NAME}")
    set(CPACK_DMG_FORMAT "UDZO")  # Compressed disk image

    # DMG background and layout (optional - requires DS_Store file)
    # set(CPACK_DMG_BACKGROUND_IMAGE "${CMAKE_CURRENT_SOURCE_DIR}/packaging/dmg_background.png")
    # set(CPACK_DMG_DS_STORE "${CMAKE_CURRENT_SOURCE_DIR}/packaging/DS_Store")

    # Bundle identifier for code signing
    set(CPACK_BUNDLE_NAME "${CPACK_PACKAGE_NAME}")
    set(CPACK_BUNDLE_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/resources/Info.plist.in")

    # Qt deployment is handled by macdeployqt in the CI workflow BEFORE signing.
    # Do NOT use qt_generate_deploy_app_script here as it runs during CPack install
    # and would overwrite signed binaries with unsigned ones, breaking notarization.
endif()

# -----------------------------------------------------------------------------
# Windows NSIS and WiX Configuration
# -----------------------------------------------------------------------------
if(WIN32)
    set(CPACK_GENERATOR "NSIS;WIX")

    # Windows executable icon
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/app.ico")
        set(CPACK_NSIS_MUI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/app.ico")
        set(CPACK_NSIS_MUI_UNIICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/app.ico")
    endif()

    # NSIS specific settings
    set(CPACK_NSIS_DISPLAY_NAME "${CPACK_PACKAGE_NAME}")
    set(CPACK_NSIS_PACKAGE_NAME "${CPACK_PACKAGE_NAME}")
    set(CPACK_NSIS_INSTALL_ROOT "$PROGRAMFILES64")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_MODIFY_PATH OFF)
    set(CPACK_NSIS_EXECUTABLES_DIRECTORY "bin")

    # Start menu and desktop shortcuts
    set(CPACK_NSIS_CREATE_ICONS_EXTRA
        "CreateShortCut '$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\r64u.lnk' '$INSTDIR\\\\bin\\\\r64u.exe'"
    )
    set(CPACK_NSIS_DELETE_ICONS_EXTRA
        "Delete '$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\r64u.lnk'"
    )

    # URL handlers/file associations (optional)
    set(CPACK_NSIS_URL_INFO_ABOUT "${CPACK_PACKAGE_HOMEPAGE_URL}")
    set(CPACK_NSIS_HELP_LINK "${CPACK_PACKAGE_HOMEPAGE_URL}")

    # WiX specific settings
    set(CPACK_WIX_UPGRADE_GUID "A1B2C3D4-E5F6-7890-ABCD-EF1234567890")  # Generate unique GUID for your project
    set(CPACK_WIX_PRODUCT_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/app.ico")
    set(CPACK_WIX_UI_BANNER "${CMAKE_CURRENT_SOURCE_DIR}/packaging/wix_banner.png")
    set(CPACK_WIX_UI_DIALOG "${CMAKE_CURRENT_SOURCE_DIR}/packaging/wix_dialog.png")

    # Qt deployment for Windows
    if(Qt6_VERSION VERSION_GREATER_EQUAL "6.3")
        qt_generate_deploy_app_script(
            TARGET r64u
            OUTPUT_SCRIPT deploy_script
            NO_UNSUPPORTED_PLATFORM_ERROR
        )
        install(SCRIPT ${deploy_script})
    endif()
endif()

# -----------------------------------------------------------------------------
# Linux DEB, RPM, and AppImage Configuration
# -----------------------------------------------------------------------------
if(UNIX AND NOT APPLE)
    set(CPACK_GENERATOR "DEB;RPM")

    # Install the desktop file and icon
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/r64u.desktop"
        DESTINATION share/applications
    )
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/app.png"
        DESTINATION share/icons/hicolor/512x512/apps
        RENAME r64u.png
        OPTIONAL
    )

    # DEB specific settings
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${CPACK_PACKAGE_CONTACT}")
    set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
    set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
    set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "${CPACK_PACKAGE_HOMEPAGE_URL}")
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)

    # Auto-detect shared library dependencies (handles Ubuntu 22.04 vs 24.04 package name differences)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)

    # RPM specific settings
    set(CPACK_RPM_PACKAGE_LICENSE "MIT")
    set(CPACK_RPM_PACKAGE_GROUP "Applications/System")
    set(CPACK_RPM_PACKAGE_URL "${CPACK_PACKAGE_HOMEPAGE_URL}")
    set(CPACK_RPM_FILE_NAME RPM-DEFAULT)

    # Auto-detect shared library dependencies
    set(CPACK_RPM_PACKAGE_AUTOREQ ON)

    # AppImage configuration (requires linuxdeployqt or linuxdeploy)
    # Note: AppImage is typically built outside of CPack using linuxdeploy
    # See packaging/build-appimage.sh for the build script
endif()

# Include CPack after all configuration
include(CPack)
