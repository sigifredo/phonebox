cmake_minimum_required(VERSION 3.20)
project(phonebox-agent VERSION 0.11.0 LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

if(MSVC)
    set(CMAKE_CXX_FLAGS_DEBUG   "/Z7 /W4")
    set(CMAKE_CXX_FLAGS_RELEASE "/O2 /GL /DNDEBUG")
    add_compile_options(/utf-8)
else()
    set(CMAKE_CXX_FLAGS_DEBUG   "-g -Wall -Wextra")
    set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")
endif()

option(PHONEBOX_SANITIZE "Compila con AddressSanitizer y UndefinedBehaviorSanitizer (GCC y Clang)" OFF)

if(PHONEBOX_SANITIZE)
    if(MSVC)
        message(FATAL_ERROR "PHONEBOX_SANITIZE solo está disponible con GCC y Clang")
    endif()

    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Widgets)

# Los reproductores de Linux se leen por MPRIS sobre D-Bus.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 6.8 REQUIRED COMPONENTS DBus)
endif()
qt_standard_project_setup(REQUIRES 6.8)

# El certificado TLS del agente (ECDSA P-256, autofirmado) y su archivo PKCS#12 los crea OpenSSL.
find_package(OpenSSL REQUIRED)

include(PhoneboxBuild)

add_subdirectory(app)

option(PHONEBOX_BUILD_TESTS "Compila las pruebas unitarias (requiere Qt6::Test)" ON)

if(PHONEBOX_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    add_subdirectory(tests)
endif()
