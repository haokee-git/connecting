cmake_minimum_required(VERSION 3.20)

project(QingyaConnecting LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(raylib 5.5 CONFIG REQUIRED)

add_executable(connecting
  src/main.cpp
)

if(WIN32)
  set_target_properties(connecting PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_link_libraries(connecting PRIVATE raylib)

if(MINGW)
  target_compile_options(connecting PRIVATE -Wall -Wextra -Wpedantic -finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()

add_custom_command(TARGET connecting POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_SOURCE_DIR}/assets
          $<TARGET_FILE_DIR:connecting>/assets
  COMMENT "Copying game assets"
)

if(MINGW)
  get_filename_component(MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
  foreach(runtime_dll libraylib.dll glfw3.dll libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
    if(EXISTS "${MINGW_BIN_DIR}/${runtime_dll}")
      add_custom_command(TARGET connecting POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${MINGW_BIN_DIR}/${runtime_dll}"
                "$<TARGET_FILE_DIR:connecting>/${runtime_dll}"
        COMMENT "Copying ${runtime_dll}"
      )
    endif()
  endforeach()
endif()
