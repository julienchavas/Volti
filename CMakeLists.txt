cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(a2dp_dsp)

# Disable Classic SPP in ESP32-A2DP to match CONFIG_BT_SPP_ENABLED=n and save SRAM
idf_build_set_property(COMPILE_DEFINITIONS "-DA2DP_SPP_SUPPORT=0" APPEND)
