# CMakeList.txt : CMake project for Homework_0, include source and define
# project specific logic here.
#

# Add source to this project's executable.
add_executable (Homework_0 "main.cpp")
target_link_libraries (Homework_0 PRIVATE dxgi)

if (CMAKE_VERSION VERSION_GREATER 3.12)
  set_property(TARGET Homework_0 PROPERTY CXX_STANDARD 20)
endif()

# TODO: Add tests and install targets if needed.
