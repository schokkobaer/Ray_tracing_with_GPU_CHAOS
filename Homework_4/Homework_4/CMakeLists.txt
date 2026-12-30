# Build the Direct3D 12 readback sample.
add_executable (Homework_4 "main.cpp" "Renderer.cpp" "Renderer.h")
target_link_libraries (Homework_4 PRIVATE dxgi d3d12)

if (CMAKE_VERSION VERSION_GREATER 3.12)
  set_property(TARGET Homework_4 PROPERTY CXX_STANDARD 20)
endif()

set(QT_ROOT "${CMAKE_SOURCE_DIR}/../third_party/QT6" CACHE PATH "Path to the copied Qt 6 files")
if (NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "The copied Qt libraries require Windows and an MSVC-compatible compiler.")
endif()
target_compile_options(Homework_4 PRIVATE /Zc:__cplusplus)

foreach(module Core Gui Widgets)
  foreach(suffix "" "d")
    foreach(path "${QT_ROOT}/lib/Qt6${module}${suffix}.lib" "${QT_ROOT}/bin/Qt6${module}${suffix}.dll")
      if (NOT EXISTS "${path}")
        message(FATAL_ERROR "Missing Qt file: ${path}. Set QT_ROOT to a complete matching Qt copy.")
      endif()
    endforeach()
  endforeach()
  if (NOT EXISTS "${QT_ROOT}/include/Qt${module}")
    message(FATAL_ERROR "Missing Qt headers: ${QT_ROOT}/include/Qt${module}")
  endif()

  add_library(QtCopied${module} SHARED IMPORTED)
  set_target_properties(QtCopied${module} PROPERTIES
    IMPORTED_CONFIGURATIONS "DEBUG;RELEASE"
    IMPORTED_IMPLIB_DEBUG "${QT_ROOT}/lib/Qt6${module}d.lib"
    IMPORTED_LOCATION_DEBUG "${QT_ROOT}/bin/Qt6${module}d.dll"
    IMPORTED_IMPLIB_RELEASE "${QT_ROOT}/lib/Qt6${module}.lib"
    IMPORTED_LOCATION_RELEASE "${QT_ROOT}/bin/Qt6${module}.dll"
    MAP_IMPORTED_CONFIG_RELWITHDEBINFO RELEASE
    MAP_IMPORTED_CONFIG_MINSIZEREL RELEASE
    INTERFACE_INCLUDE_DIRECTORIES "${QT_ROOT}/include;${QT_ROOT}/include/Qt${module}"
  )
  string(TOUPPER "${module}" module_upper)
  target_compile_definitions(QtCopied${module} INTERFACE "QT_${module_upper}_LIB")
  target_link_libraries(Homework_4 PRIVATE QtCopied${module})
  add_custom_command(TARGET Homework_4 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "$<TARGET_FILE:QtCopied${module}>" "$<TARGET_FILE_DIR:Homework_4>"
    VERBATIM)
endforeach()

foreach(plugin qwindows.dll qwindowsd.dll)
  if (NOT EXISTS "${QT_ROOT}/plugins/platforms/${plugin}")
    message(FATAL_ERROR "Missing Qt platform plugin: ${QT_ROOT}/plugins/platforms/${plugin}")
  endif()
endforeach()
add_custom_command(TARGET Homework_4 POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Homework_4>/platforms"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${QT_ROOT}/plugins/platforms/$<IF:$<CONFIG:Debug>,qwindowsd.dll,qwindows.dll>"
    "$<TARGET_FILE_DIR:Homework_4>/platforms"
  VERBATIM)
