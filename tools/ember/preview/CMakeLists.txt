# SPDX-FileCopyrightText: Copyright 2026 Ember
# SPDX-License-Identifier: GPL-3.0-or-later

# Draws the home page and the widgets of the real theme into pictures, without the emulator:
#   cmake -S tools/ember/preview -B build/preview && cmake --build build/preview
#   QT_QPA_PLATFORM=offscreen build/preview/ember_preview <folder>
cmake_minimum_required(VERSION 3.22)
project(ember_preview CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets Svg)
set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../../src)
add_executable(ember_preview main.cpp
    ${SRC}/yuzu/fritchii/home.cpp ${SRC}/yuzu/fritchii/home.h
    ${SRC}/yuzu/fritchii/ember_theme.cpp ${SRC}/yuzu/fritchii/fritchii.qrc)
target_include_directories(ember_preview PRIVATE shim ${SRC})
target_compile_definitions(ember_preview PRIVATE EMBER_ICON="${SRC}/../dist/ember.svg")
target_link_libraries(ember_preview PRIVATE Qt6::Widgets Qt6::Svg)
