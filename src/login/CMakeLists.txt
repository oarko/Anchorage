# anchorage-login: mounts a person's own shares when they log in (SPEC §11a).
set(APP_LOGIN "${APP_BINARY}-login")
add_executable(${APP_LOGIN} main.cpp)
target_link_libraries(${APP_LOGIN} PRIVATE
    anchorage_client
    anchorage_hardening
    Qt6::Widgets
    Qt6::Network
    KF6::I18n
    KF6::Notifications
)
set(ANCHORAGE_LIBEXECDIR "${CMAKE_INSTALL_PREFIX}/libexec") # /usr/libexec on Debian and Fedora alike
install(TARGETS ${APP_LOGIN} DESTINATION ${ANCHORAGE_LIBEXECDIR})
set(LOGIN_PATH "${ANCHORAGE_LIBEXECDIR}/${APP_LOGIN}")
configure_file(autostart.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.login.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.login.desktop DESTINATION ${KDE_INSTALL_AUTOSTARTDIR})
configure_file(login.notifyrc.in ${CMAKE_CURRENT_BINARY_DIR}/${APP_LOGIN}.notifyrc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${APP_LOGIN}.notifyrc DESTINATION ${KDE_INSTALL_KNOTIFYRCDIR})
