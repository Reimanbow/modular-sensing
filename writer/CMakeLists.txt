# Sensor module EEPROM writer. Runs on any ESP32-series chip with an I2C
# master; select the chip with `python tools/dev.py writer idf set-target <chip>`.
cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(writer)
