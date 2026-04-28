cmake_minimum_required(VERSION 3.10)

# 项目名称及版本
project(RiverMonitorSystem VERSION 1.0)

# 设置 C++ 标准为 C++11
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# 设置编译选项 (开启所有警告，支持 gdb 调试)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -g")

# 指定可执行文件的输出路径到 bin/ 目录下
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/bin)

# 添加头文件搜索路径 (这样在源文件中 include 时不需要写长路径)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

# 查找必要的系统库 (多线程 pthread)
find_package(Threads REQUIRED)

# 收集 src 目录下的所有源文件 (后续模块多了可以单独拆分 CMakeLists)
file(GLOB_RECURSE SRC_FILES "src/*.cpp")

# 生成可执行文件
add_executable(RiverServer ${SRC_FILES})

# 链接多线程库、MySQL 客户端库 和 Redis 客户端库(hiredis)
target_link_libraries(RiverServer PRIVATE Threads::Threads mysqlclient hiredis)

# 编译 Mock 测试客户端
add_executable(MockClient tests/mock_sensor_client.cpp)
target_link_libraries(MockClient PRIVATE Threads::Threads)
