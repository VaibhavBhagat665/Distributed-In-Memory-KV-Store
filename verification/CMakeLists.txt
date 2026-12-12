cmake_minimum_required(VERSION 3.15)
project(verification_tests)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Add parent engine library
add_subdirectory(../engine ${CMAKE_BINARY_DIR}/engine)

# Verification test executable
add_executable(test_eviction_verification test_eviction_verification.cpp)
target_link_libraries(test_eviction_verification engine)
target_include_directories(test_eviction_verification PRIVATE ../engine/include)

# Set output directory
set_target_properties(test_eviction_verification PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)
