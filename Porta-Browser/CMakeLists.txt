cmake_minimum_required(VERSION 3.21)
project(Porta-Browser VERSION 0.2.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

include(GNUInstallDirs)

find_package(Qt6 REQUIRED COMPONENTS
        Core
        Gui
        Widgets
        Network
        WebEngineWidgets
        Sql
)

add_executable(Porta-Browser
        main.cpp
        MainWindow.cpp
        MainWindow.h
        DatabaseManager.cpp
        DatabaseManager.h
        adblocker.cpp
        adblocker.h
        filterlists.h
        resources.qrc
)

target_link_libraries(Porta-Browser PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        Qt6::WebEngineWidgets
        Qt6::Sql
)

install(TARGETS Porta-Browser
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

install(FILES porta-browser.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

install(FILES porta-browser.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)

set(CPACK_PACKAGE_NAME "porta-browser")
set(CPACK_PACKAGE_VENDOR "Joshi7479")
set(CPACK_PACKAGE_CONTACT "Joshi7479@proton.me")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Just. Simple. Browsing. A browser build to be fast.")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_GENERATOR "DEB;RPM;TGZ")

set(CPACK_DEBIAN_PACKAGE_NAME "porta-browser")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Joshi7479 <Joshi7479@proton.me>")
set(CPACK_DEBIAN_PACKAGE_SECTION "web")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION "Porta-Browser - a simple, fast, lightweight browser")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libqt6sql6-sqlite")

set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0")
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)

include(CPack)
