#ifndef TCP_SERVER_H
#define TCP_SERVER_H

#include "network/Epoll.h"
#include "utils/ThreadPool.h"
#include "protocol/Protocol.h"
#include "db/MysqlConn.h"
#include "db/RedisConn.h"
#include "scheduler/SchedulerFSM.h"
#include "http/HttpServer.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <mutex>

class TcpServer {
public:
    TcpServer(int port, int threadNum);
    ~TcpServer();
    void start();

private:
    void initListenSocket();
    void setNonBlocking(int fd);
    void handleNewConnection();
    void handleRead(int clientFd);
    void parseBuffer(int clientFd);

    int port_;
    int listenFd_;
    bool isRunning_;

    std::unique_ptr<Epoll> epoll_;
    std::unique_ptr<ThreadPool> threadPool_;
    
    std::unordered_map<int, std::string> clientBuffers_;
    std::mutex bufferMutex_;

    std::unique_ptr<MysqlConn> mysqlConn_;
    std::unique_ptr<RedisConn> redisConn_;
    std::unique_ptr<SchedulerFSM> scheduler_;

    std::unique_ptr<HttpServer> httpServer_;
};

#endif // TCP_SERVER_H
