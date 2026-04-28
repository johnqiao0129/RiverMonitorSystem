#include "network/TcpServer.h"
#include <iostream>

int main() {
    try {
        std::cout << "--- 流域水资源实时监控调度系统 ---" << std::endl;
        // 启动在 8080 端口，开启 4 个工作线程
        TcpServer server(8080, 4); 
        server.start(); // 进入 Reactor 死循环
    } catch (const std::exception& e) {
        std::cerr << "服务器发生异常: " << e.what() << std::endl;
    }
    return 0;
}
