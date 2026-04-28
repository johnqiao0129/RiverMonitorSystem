#include "http/HttpServer.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstring>
#include <iostream>
#include <sstream>

HttpServer::HttpServer(int port, DataProvider dataProvider, LogProvider logProvider)
    : port_(port), listenFd_(-1), isRunning_(false),dataProvider_(dataProvider), logProvider_(logProvider) {}

HttpServer::~HttpServer() {
    stop();
}

void HttpServer::start() {
    listenFd_ = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port_);

    if (bind(listenFd_, (struct sockaddr*)&addr, sizeof(addr)) == -1) {
        std::cerr << "HTTP Server Bind 失败!" << std::endl;
        return;
    }
    listen(listenFd_, 10);
    isRunning_ = true;
    std::cout << "[HTTP模块] API服务已启动，监听端口: " << port_ << std::endl;

    while (isRunning_) {
        int clientFd = accept(listenFd_, nullptr, nullptr);
        if (clientFd >= 0) {
            handleRequest(clientFd);
        }
    }
}

void HttpServer::handleRequest(int clientFd) {
    char buffer[2048] = {0};
    read(clientFd, buffer, sizeof(buffer) - 1);
    std::string req(buffer);

    if (req.empty()) { close(clientFd); return; }

    std::string responseBody = "";

    // CORS 预检
    if (req.find("OPTIONS") == 0) {
        std::string res = "HTTP/1.1 204 No Content\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, OPTIONS\r\nAccess-Control-Allow-Headers: Content-Type\r\n\r\n";
        send(clientFd, res.c_str(), res.length(), 0);
        close(clientFd);
        return;
    } 
    // 处理控制指令 POST
    else if (req.find("POST /api/command") != std::string::npos) {
        std::cout << "\n[HTTP API] 收到前端大屏调度指令..." << std::endl;
        responseBody = "{\"status\":\"success\", \"msg\":\"指令已成功下发\"}";
    } 
    // 处理获取历史报警日志 GET
    else if (req.find("GET /api/logs") != std::string::npos) {
        responseBody = logProvider_(); // 调用 MySQL 查询
    } 
    // 处理获取实时数据 GET
    else {
        responseBody = dataProvider_(); // 调用 Redis 查询
    }

    // 统一构造并发送 HTTP 响应
    std::ostringstream response;
    response << "HTTP/1.1 200 OK\r\n"
             << "Content-Type: application/json; charset=utf-8\r\n"
             << "Access-Control-Allow-Origin: *\r\n"
             << "Connection: close\r\n"
             << "Content-Length: " << responseBody.length() << "\r\n\r\n"
             << responseBody;
             
    std::string resStr = response.str();
    send(clientFd, resStr.c_str(), resStr.length(), 0);
    close(clientFd);
}

void HttpServer::stop() {
    isRunning_ = false;
    if (listenFd_ != -1) {
        close(listenFd_);
        listenFd_ = -1;
    }
}
