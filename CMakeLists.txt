cmake_minimum_required(VERSION 3.16)

# Radio library, cloned inside this folder:
#   git clone https://github.com/RaemondBW/esp32-ant
#   git -C esp32-ant checkout 1902cb8
# To keep it elsewhere: idf.py -DANT_COMPONENT_DIR=/path/to/components/ant build
if(NOT DEFINED ANT_COMPONENT_DIR)
    set(ANT_COMPONENT_DIR "${CMAKE_CURRENT_LIST_DIR}/esp32-ant/components/ant")
endif()
if(NOT EXISTS "${ANT_COMPONENT_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "ANT library not found at ${ANT_COMPONENT_DIR}. See the top of CMakeLists.txt.")
endif()
set(EXTRA_COMPONENT_DIRS "${ANT_COMPONENT_DIR}")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(axs_ant_s3)
