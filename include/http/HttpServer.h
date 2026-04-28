#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include <string>
#include <functional>
#include <unordered_map>
#include "protocol/Protocol.h"

// 定义一个回调函数类型，用于从 TcpServer 获取最新的传感器数据
using DataProvider = std::function<std::string()>;
using LogProvider = std::function<std::string()>;

class HttpServer {
public:
    HttpServer(int port, DataProvider dataProvider, LogProvider logProvider);
    ~HttpServer();

    // 启动 HTTP 监听循环
    void start();
    void stop();

private:
    int port_;
    int listenFd_;
    bool isRunning_;
    DataProvider dataProvider_; // 回调函数，用于获取 JSON 数据
    LogProvider logProvider_;

    void handleRequest(int clientFd);
};

#endif // HTTP_SERVER_H
