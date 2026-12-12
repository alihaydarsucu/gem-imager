# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 T3 Gemstone

cmake_minimum_required(VERSION 3.16)
project(gem-imager-tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Test)
enable_testing()

# gem_add_test(name sources...)
# Builds the executable "name" from the listed sources (the test's own
# tst_*.cpp and any ../../src/*.cpp or .h it needs, the latter so that moc
# sees Q_OBJECT classes) and registers it with CTest.
function(gem_add_test name)
    add_executable(${name} ${ARGN})
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src)
    # Sources such as crashlog.cpp expect the version as a compile definition.
    target_compile_definitions(${name} PRIVATE IMAGER_VERSION_STR="test")
    target_link_libraries(${name} PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

gem_add_test(tst_redact tst_redact.cpp ../../src/crashlog.cpp)

gem_add_test(tst_fat tst_fat.cpp fatimage.cpp fatimage.h
    ../../src/devicewrapper.cpp ../../src/devicewrapper.h
    ../../src/devicewrapperblockcacheentry.cpp ../../src/devicewrapperblockcacheentry.h
    ../../src/devicewrapperpartition.cpp ../../src/devicewrapperpartition.h
    ../../src/devicewrapperfatpartition.cpp ../../src/devicewrapperfatpartition.h)

gem_add_test(tst_bootpartition tst_bootpartition.cpp fatimage.cpp fatimage.h
    ../../src/bootpartition.cpp ../../src/bootpartition.h
    ../../src/imagehead.cpp ../../src/imagehead.h
    ../../src/devicewrapper.cpp ../../src/devicewrapper.h
    ../../src/devicewrapperblockcacheentry.cpp ../../src/devicewrapperblockcacheentry.h
    ../../src/devicewrapperpartition.cpp ../../src/devicewrapperpartition.h
    ../../src/devicewrapperfatpartition.cpp ../../src/devicewrapperfatpartition.h)

# imagehead.cpp decompresses images, and the test compresses one, with libarchive
find_package(LibArchive REQUIRED)
target_link_libraries(tst_bootpartition PRIVATE LibArchive::LibArchive)

gem_add_test(tst_ubootenv tst_ubootenv.cpp ../../src/ubootenv.cpp ../../src/ubootenv.h)
