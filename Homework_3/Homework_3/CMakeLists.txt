# Build the Direct3D 12 readback sample.
add_executable (Homework_3 "main.cpp" "Renderer.cpp" "Renderer.h")
target_link_libraries (Homework_3 PRIVATE dxgi d3d12)

if (CMAKE_VERSION VERSION_GREATER 3.12)
  set_property(TARGET Homework_3 PROPERTY CXX_STANDARD 20)
endif()

# TODO: Add tests and install targets if needed.
