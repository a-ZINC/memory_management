# CMakeList.txt : CMake project for memory_management, include source and define
# project specific logic here.
#

# Add source to this project's executable.
add_executable (memory_management "memory_management.cpp" "memory_management.h" "src/Timer.cpp" "internal/mem_access_hierarchy.h")

if (CMAKE_VERSION VERSION_GREATER 3.12)
  set_property(TARGET memory_management PROPERTY CXX_STANDARD 20)
endif()

# TODO: Add tests and install targets if needed.
