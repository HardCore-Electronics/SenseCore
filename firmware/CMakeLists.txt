# SenseCore ESP-IDF Firmware
# Top-level CMakeLists.txt for ESP-IDF build system
#
# Build instructions:
#   idf.py set-target esp32s3
#   idf.py build
#   idf.py -p COMx flash monitor

cmake_minimum_required(VERSION 3.16)

# Pull in ESP-IDF build system
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(sensecore)
