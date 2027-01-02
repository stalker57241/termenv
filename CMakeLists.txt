cmake_minimum_required(VERSION 3.10...4.2)


project(termenv LANGUAGES C VERSION 0.0.0)

find_package(PkgConfig REQUIRED)
pkg_check_modules(VTERM REQUIRED IMPORTED_TARGET vterm)

set(CURSES_NEED_NCURSES TRUE)
set(CURSES_NEED_WIDE TRUE)

find_package(Curses REQUIRED)

if (Curses_FOUND AND NOT TARGET Curses::Curses)
  add_library(Curses::Curses INTERFACE IMPORTED)
  set_target_properties(Curses::Curses
    PROPERTIES
      INTERFACE_LINK_LIBRARIES "${CURSES_LIBRARIES}"
      INTERFACE_INCLUDE_DIRECTORIES "${CURSES_INCLUDE_DIRS}"
      INTERFACE_COMPILE_DEFINITIONS "_XOPEN_SOURCE_EXTENDED=1"
  )
endif()

add_library(termenv_headers INTERFACE)
target_include_directories(termenv_headers INTERFACE
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
)
add_library(window src/colors.c src/window.c src/terminal.c)
target_link_libraries(window PRIVATE termenv_headers)

add_executable(${PROJECT_NAME} src/main.c)
target_link_libraries(${PROJECT_NAME}
  PRIVATE
    Curses::Curses
    PkgConfig::VTERM
  PUBLIC
    termenv_headers
    window
)

