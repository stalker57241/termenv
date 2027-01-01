cmake_minimum_required(VERSION 3.10...3.20)


project(termenv LANGUAGES C VERSION 0.0.0)


add_library(termenv_headers INTERFACE)
target_include_directories(termenv_headers INTERFACE
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
)

add_executable(${PROJECT_NAME} src/main.c)
target_link_libraries(${PROJECT_NAME} PUBLIC termenv_headers)

