# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(devacademy)

#target_include_directories(app inc/npm1300.h)
target_include_directories(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/inc)

#target_sources(app PRIVATE src/mqtt_connection.c)
#target_sources(app PRIVATE src/npm1300.c)
#target_sources(app PRIVATE src/main.c)

target_sources(app PRIVATE 
        src/mqtt_connection.c
        src/npm1300.c
        src/accelBMI270.c
        src/bmi270.c
        src/bmi2.c
        src/main.c)
