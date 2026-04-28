cmake_minimum_required(VERSION 3.15)

# 项目名称
project(IMSystem VERSION 1.0.0 LANGUAGES CXX)

# C++标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 编译选项
if(MSVC)
    add_compile_options(/W3 /WX-)
    add_definitions(-D_CRT_SECURE_NO_WARNINGS)
    add_definitions(-DWIN32_LEAN_AND_MEAN)
    add_definitions(-DNOMINMAX)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -O2)
endif()

# 输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# ==================== 依赖库查找 ====================

# 查找SQLite3
find_package(SQLite3 REQUIRED)

# 查找OpenSSL
find_package(OpenSSL REQUIRED)

# 查找nlohmann/json
# 如果系统没有安装，可以使用FetchContent下载
include(FetchContent)

# nlohmann/json
FetchContent_Declare(
    json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW ON
)
FetchContent_MakeAvailable(json)

# ==================== 公共源文件 ====================

set(COMMON_SOURCES
    src/common/protocol.h
    src/common/message_serializer.h
    src/common/thread_safe_utils.h
    src/common/logger.h
)

# ==================== 服务端 ====================

set(SERVER_SOURCES
    src/server/main.cpp
    src/server/socket_wrapper.h
    src/server/connection_manager.h
    src/server/database_manager.h
    src/server/message_handler.h
)

add_executable(im_server ${SERVER_SOURCES} ${COMMON_SOURCES})

target_include_directories(im_server PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${SQLite3_INCLUDE_DIRS}
    ${OPENSSL_INCLUDE_DIR}
)

target_link_libraries(im_server PRIVATE
    SQLite::SQLite3
    OpenSSL::SSL
    OpenSSL::Crypto
    nlohmann_json::nlohmann_json
    ws2_32
)

# Windows特定链接库
if(WIN32)
    target_link_libraries(im_server PRIVATE ws2_32)
endif()

# ==================== 客户端 ====================

set(CLIENT_SOURCES
    src/client/main.cpp
    src/client/client_network_manager.h
    src/client/client_manager.h
)

add_executable(im_client ${CLIENT_SOURCES} ${COMMON_SOURCES})

target_include_directories(im_client PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${OPENSSL_INCLUDE_DIR}
)

target_link_libraries(im_client PRIVATE
    OpenSSL::SSL
    OpenSSL::Crypto
    nlohmann_json::nlohmann_json
)

# Windows特定链接库
if(WIN32)
    target_link_libraries(im_client PRIVATE ws2_32)
endif()

# ==================== 安装规则 ====================

install(TARGETS im_server im_client
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)

# 安装配置文件
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/README.md
    DESTINATION .
)

# ==================== 打包 ====================

set(CPACK_PACKAGE_NAME "IMSystem")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "局域网多人即时通讯系统")
set(CPACK_PACKAGE_VENDOR "课程作业项目")

include(CPack)

# ==================== 构建信息输出 ====================

message(STATUS "========================================")
message(STATUS "项目: IMSystem v${PROJECT_VERSION}")
message(STATUS "========================================")
message(STATUS "CMake版本: ${CMAKE_VERSION}")
message(STATUS "C++标准: ${CMAKE_CXX_STANDARD}")
message(STATUS "编译器: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "构建类型: ${CMAKE_BUILD_TYPE}")
message(STATUS "输出目录: ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
message(STATUS "========================================")
