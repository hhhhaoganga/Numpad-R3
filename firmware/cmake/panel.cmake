# 同一份渲染源供 MCU、桌面 DLL 和主机单测使用。
set(APP_DIR "${CMAKE_CURRENT_LIST_DIR}/../App")
file(GLOB_RECURSE PANEL_SOURCES CONFIGURE_DEPENDS "${APP_DIR}/panel/*.c")
list(APPEND PANEL_SOURCES "${APP_DIR}/calculator.c")
