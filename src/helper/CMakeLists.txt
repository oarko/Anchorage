# Privileged helper (runs as root via KAuth/polkit).
add_executable(${APP_HELPER} helper.cpp)
target_link_libraries(${APP_HELPER} PRIVATE
    anchorage_core
    anchorage_hardening
    KF6::AuthCore
)

configure_file(anchorage.actions.in ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.actions)
configure_file(anchorage-groups.rules.in ${CMAKE_CURRENT_BINARY_DIR}/60-${APP_BINARY}-groups.rules @ONLY)

kauth_install_helper_files(${APP_HELPER} ${APP_ID} root)
kauth_install_actions(${APP_ID} ${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.actions)
install(TARGETS ${APP_HELPER} DESTINATION ${KAUTH_HELPER_INSTALL_DIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/60-${APP_BINARY}-groups.rules DESTINATION ${KDE_INSTALL_DATADIR}/polkit-1/rules.d)

# Mount at login (SPEC §11a): unmounts a person's login mounts when their last session ends.
set(APP_LOGOUT "${APP_BINARY}-logout")
add_executable(${APP_LOGOUT} logout.cpp)
target_link_libraries(${APP_LOGOUT} PRIVATE anchorage_core anchorage_hardening)
# /usr/libexec on Debian and Fedora alike (KDE's libexec differs between them).
set(ANCHORAGE_LIBEXECDIR "${CMAKE_INSTALL_PREFIX}/libexec")
install(TARGETS ${APP_LOGOUT} DESTINATION ${ANCHORAGE_LIBEXECDIR})
set(LOGOUT_PATH "${ANCHORAGE_LIBEXECDIR}/${APP_LOGOUT}")
configure_file(user-logout.conf.in ${CMAKE_CURRENT_BINARY_DIR}/${APP_BINARY}-logout.conf @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${APP_BINARY}-logout.conf DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/system/user@.service.d)
