cmake_minimum_required(VERSION 3.20)
project(Backrooms LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8 /W3)
endif()

# 第三方库不随仓库分发，需要按 README 第 2 节自行放入 external/
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/external/glfw/CMakeLists.txt)
    message(FATAL_ERROR "缺少 GLFW：请把 GLFW 3.4 源码解压到 external/glfw（让 external/glfw/CMakeLists.txt 存在）。")
endif()
if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/external/glm/glm/glm/glm.hpp)
    message(FATAL_ERROR "缺少 GLM：请把 GLM 0.9.8.5 解压到 external/glm/glm（让 external/glm/glm/glm/glm.hpp 存在）。")
endif()

# GLFW 以源码形式随工程一起构建（不允许外部渲染框架，但 GLFW 是窗口/上下文库）
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(external/glfw)

add_executable(Backrooms src/main.cpp src/glad.c)

target_include_directories(Backrooms PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/external/glm/glm)

target_link_libraries(Backrooms PRIVATE glfw opengl32)

set_target_properties(Backrooms PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# 运行时从磁盘读取着色器，因此把 shaders 目录拷到可执行文件旁边
add_custom_command(TARGET Backrooms POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/shaders
            $<TARGET_FILE_DIR:Backrooms>/shaders)
