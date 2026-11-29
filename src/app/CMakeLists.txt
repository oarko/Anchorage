# The GUI as a static library, so tests can build the main window with fixture data.
add_library(anchorage_ui STATIC
    anchorage.qrc
    betawarning.cpp
    betawarning.h
    backupspage.cpp
    backupspage.h
    connectdialog.cpp
    connectdialog.h
    datasource.cpp
    datasource.h
    entryeditor.cpp
    entryeditor.h
    applydialogs.cpp
    applydialogs.h
    infopanel.cpp
    launch.cpp
    launch.h
    loginmountdialog.cpp
    loginmountdialog.h
    infopanel.h
    inventorymodel.cpp
    inventorymodel.h
    mainwindow.cpp
    mainwindow.h
    mountatdialog.cpp
    mountatdialog.h
    placespanel.cpp
    placespanel.h
    settingsdialog.cpp
    settingsdialog.h
    sidebyside.cpp
    sidebyside.h
    tiledelegate.cpp
    tiledelegate.h
    updatecheck.cpp
    updatecheck.h
)
target_include_directories(anchorage_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(anchorage_ui
    PUBLIC
        anchorage_core
        anchorage_client
        Qt6::Widgets
        KF6::CoreAddons
        KF6::I18n
        KF6::XmlGui
        KF6::WidgetsAddons
        KF6::ItemViews
        KF6::ColorScheme
        KF6::ConfigCore
        KF6::Solid
        Qt6::Concurrent
        Qt6::Network
    PRIVATE
        anchorage_hardening
)

add_executable(${APP_BINARY} main.cpp)
target_link_libraries(${APP_BINARY} PRIVATE anchorage_ui anchorage_hardening KF6::DBusAddons)

configure_file(app.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.desktop)

install(TARGETS ${APP_BINARY} ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.desktop DESTINATION ${KDE_INSTALL_APPDIR})
# The app icon (SPEC §12a): one scalable SVG, named after the app ID.
install(FILES icons/anchorage.svg DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps RENAME ${APP_ID}.svg)

# Desktop integration (SPEC §12): Dolphin's "Anchorage" submenu and the Disks & Devices action.
foreach(menu shares network folders)
    configure_file(desktop/servicemenu-${menu}.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/${APP_BINARY}-${menu}.desktop @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${APP_BINARY}-${menu}.desktop DESTINATION ${KDE_INSTALL_DATADIR}/kio/servicemenus)
endforeach()
configure_file(desktop/solid-action.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/${APP_BINARY}-setup.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${APP_BINARY}-setup.desktop DESTINATION ${KDE_INSTALL_DATADIR}/solid/actions)
