# CMakeList.txt : CMake project for Homework_0, include source and define
# project specific logic here.
#

# Add source to this project's executable.
add_executable (Homework_2 "main.cpp" "Renderer.cpp" "Renderer.h")
target_link_libraries (Homework_2 PRIVATE dxgi d3d12)

if (CMAKE_VERSION VERSION_GREATER 3.12)
  set_property(TARGET Homework_2 PROPERTY CXX_STANDARD 20)
endif()

# TODO: Add tests and install targets if needed.
