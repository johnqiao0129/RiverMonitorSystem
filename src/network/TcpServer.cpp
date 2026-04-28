#include "network/TcpServer.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <iostream>
#include <stdexcept>
#include <cstring>
#include <cerrno>
#include <sstream>
#include <vector>
#include <thread>
#include <mutex>

TcpServer::TcpServer(int port, int threadNum) 
    : port_(port), listenFd_(-1), isRunning_(false) {
    
    epoll_ = std::make_unique<Epoll>();
    threadPool_ = std::make_unique<ThreadPool>(threadNum);
   
    //初始化数据库连接 
    mysqlConn_ = std::make_unique<MysqlConn>();
    if (!mysqlConn_->connect("127.0.0.1", "root", "123456", "river_monitor", 3306)) {
        throw std::runtime_error("系统启动失败：无法连接到 MySQL 数据库");
    }
    std::cout << "MySQL 数据库连接成功！" << std::endl;

    // 初始化并连接 Redis
    redisConn_ = std::make_unique<RedisConn>();
    if (!redisConn_->connect("127.0.0.1", 6379)) {
        throw std::runtime_error("系统启动失败：无法连接到 Redis 缓存");
    }
    std::cout << "Redis 高速缓存连接成功！" << std::endl;

    //初始化调度引擎，并加载阈值
    scheduler_ = std::make_unique<SchedulerFSM>(mysqlConn_.get());
    scheduler_->loadThresholds();

    // 初始化 HTTP Server，传入两个回调函数：一个查 Redis，一个查 MySQL
    httpServer_ = std::make_unique<HttpServer>(8081, 
        // 第一个回调：拉取最新实时状态 (Redis)
        [this]() {
            return this->redisConn_->getAllLatestStateJson();
        },
        // 第二个回调：拉取最新 50 条报警调度日志 (MySQL)
        [this]() {
            std::string sql = "SELECT log_id, sensor_id, water_level, threshold, alarm_level, dispatch_action, DATE_FORMAT(record_time, '%H:%i:%s') FROM alarm_logs ORDER BY record_time DESC LIMIT 50";
            MYSQL_RES* res = this->mysqlConn_->query(sql);
            if (!res) return std::string("[]");

            std::ostringstream json;
            json << "[";
            MYSQL_ROW row;
            bool first = true;
            while ((row = mysql_fetch_row(res))) {
                if (!first) json << ",";
                json << "{\"log_id\":" << row[0]
                     << ",\"sensor_id\":" << row[1]
                     << ",\"water_level\":" << row[2]
                     << ",\"threshold\":" << row[3]
                     << ",\"alarm_level\":\"" << row[4] << "\""
                     << ",\"dispatch_action\":\"" << row[5] << "\""
                     << ",\"record_time\":\"" << row[6] << "\"}";
                first = false;
            }
            json << "]";
            mysql_free_result(res);
            return json.str();
        }
    );

    // 启动 HTTP 服务线程
    std::thread([this]() {
        this->httpServer_->start();
    }).detach();

    initListenSocket();
}

TcpServer::~TcpServer() {
    isRunning_ = false;
    if (listenFd_ != -1) {
        close(listenFd_);
    }
}

void TcpServer::setNonBlocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) throw std::runtime_error("fcntl F_GETFL 失败");
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        throw std::runtime_error("设置非阻塞模式失败");
    }
}

void TcpServer::initListenSocket() {
    listenFd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ == -1) throw std::runtime_error("创建 Listen Socket 失败");

    // 开启端口复用，防止服务端重启时提示 "Address already in use"
    int optval = 1;
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));

    // 绑定 IP 和端口
    struct sockaddr_in serverAddr;
    std::memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = htonl(INADDR_ANY); // 监听所有网卡
    serverAddr.sin_port = htons(port_);

    if (bind(listenFd_, (struct sockaddr*)&serverAddr, sizeof(serverAddr)) == -1) {
        throw std::runtime_error("Bind 端口失败");
    }

    if (listen(listenFd_, SOMAXCONN) == -1) {
        throw std::runtime_error("Listen 失败");
    }

    setNonBlocking(listenFd_);

    // 将 Listen Socket 注册到 Epoll 中，只监听读事件，不使用 ET 模式
    epoll_->addFd(listenFd_, EPOLLIN);
    
    std::cout << "服务器已启动，正在监听端口: " << port_ << std::endl;
}

void TcpServer::handleNewConnection() {
    struct sockaddr_in clientAddr;
    socklen_t clientLen = sizeof(clientAddr);
    
    // 循环 accept，直到没有新连接为止
    while (true) {
        int clientFd = accept(listenFd_, (struct sockaddr*)&clientAddr, &clientLen);
        if (clientFd == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break; // 所有排队的连接都已处理完毕
            } else {
                std::cerr << "Accept 错误" << std::endl;
                break;
            }
        }

        setNonBlocking(clientFd);
        
        // 【核心】将新客户端 fd 加入 Epoll，使用 ET 模式 (EPOLLET) 和 EPOLLIN
        epoll_->addFd(clientFd, EPOLLIN | EPOLLET);
        
        std::cout << "[新连接] 客户端 FD: " << clientFd 
                  << " IP: " << inet_ntoa(clientAddr.sin_addr) << std::endl;
    }
}

void TcpServer::handleRead(int clientFd) {
    threadPool_->enqueue([this, clientFd]() {
        char buffer[1024];
        std::string tempBuffer; // 临时存储本次 Epoll 触发读到的所有数据
        
        while (true) {
            std::memset(buffer, 0, sizeof(buffer));
            ssize_t bytesRead = recv(clientFd, buffer, sizeof(buffer) - 1, 0);
            
            if (bytesRead > 0) {
                tempBuffer.append(buffer, bytesRead);
            } else if (bytesRead == -1) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    break; // 数据读取完毕
                } else {
                    std::cerr << "读取错误，关闭 FD: " << clientFd << std::endl;
                    {
                        // 发生错误时，清理对应的缓冲区防止内存泄漏
                        std::lock_guard<std::mutex> lock(bufferMutex_);
                        clientBuffers_.erase(clientFd);
                    }
                    close(clientFd);
                    return;
                }
            } else if (bytesRead == 0) {
                std::cout << "[断开连接] 客户端 FD: " << clientFd << " 已断开" << std::endl;
                {
                    std::lock_guard<std::mutex> lock(bufferMutex_);
                    clientBuffers_.erase(clientFd);
                }
                close(clientFd);
                return;
            }
        }
        
        // 如果读到了数据，追加到该客户端的专属缓冲区，并尝试拆包
        if (!tempBuffer.empty()) {
            {
                std::lock_guard<std::mutex> lock(bufferMutex_);
                clientBuffers_[clientFd].append(tempBuffer);
            }
            // 调用核心拆包算法
            parseBuffer(clientFd);
        }
    });
}

void TcpServer::start() {
    isRunning_ = true;
    std::vector<epoll_event> activeEvents;

    // 主线程 Reactor 事件循环
    while (isRunning_) {
        int numEvents = epoll_->wait(activeEvents, -1); // 阻塞等待
        
        for (int i = 0; i < numEvents; ++i) {
            int currentFd = activeEvents[i].data.fd;
            uint32_t events = activeEvents[i].events;

            if (currentFd == listenFd_) {
                // 有新的客户端连接到达
                handleNewConnection();
            } else if (events & EPOLLIN) {
                // 已连接的客户端有数据发来
                handleRead(currentFd);
            } else if (events & (EPOLLERR | EPOLLHUP)) {
                // 异常断开
                std::cerr << "FD: " << currentFd << " 发生错误或挂断" << std::endl;
                epoll_->delFd(currentFd);
                close(currentFd);
            }
        }
    }
}

// 【核心算法】处理 TCP 粘包/拆包
void TcpServer::parseBuffer(int clientFd) {
    std::lock_guard<std::mutex> lock(bufferMutex_);
    auto& buffer = clientBuffers_[clientFd];

    // 只要缓冲区里的数据大于等于一个包头的长度 (8字节)，就尝试解析
    while (buffer.size() >= sizeof(ProtocolHeader)) {
        ProtocolHeader header;
        // 拷贝前8个字节作为包头来读取
        std::memcpy(&header, buffer.data(), sizeof(ProtocolHeader));

        // 1. 校验魔数，防止有人乱发恶意请求打挂服务器
        if (header.magicNumber != 0x5A5A) {
            std::cerr << "[安全警告] 收到非法数据包，强行断开 FD: " << clientFd << std::endl;
            clientBuffers_.erase(clientFd);
            close(clientFd);
            return;
        }

        // 2. 计算这个包的理论总长度 (包头 + 包体)
        size_t totalPacketLen = sizeof(ProtocolHeader) + header.bodyLength;

        // 3. 核心判断：缓冲区的数据够不够一个完整的包？
        if (buffer.size() < totalPacketLen) {
            // 发生了“半包”现象，数据还没收全，直接跳出循环，等下一次 Epoll 唤醒再继续拼装
            break;
        }

        // 4. 数据足够！完美“切”出一个包体的数据
        std::string bodyData = buffer.substr(sizeof(ProtocolHeader), header.bodyLength);

        // 5. 业务路由分发（状态机的雏形）
        if (header.type == MsgType::WATER_SENSOR_DATA) {
            WaterDataBody waterData;
            // 将二进制流反序列化为结构体
            std::memcpy(&waterData, bodyData.data(), sizeof(WaterDataBody));

            std::cout << "\n=== [成功拆包] 接收到真实传感器数据 ===" << std::endl;
            std::cout << "处理线程: " << std::this_thread::get_id() << std::endl;
            std::cout << "传感器ID: " << waterData.sensorId << std::endl;
            std::cout << "当前水位: " << waterData.waterLevel << " 米" << std::endl;
            std::cout << "当前流量: " << waterData.flowRate << " 立方米/秒\n" << std::endl;

	    // 拼接 SQL 语句，将数据持久化到 MySQL
            // 注意：由于我们在 handleRead 中已经把任务扔进了 threadPool_，所以这里的 SQL update 是在工作线程中并发执行的，不会阻塞主线程(Reactor)的网络接收！
            std::string sql = "INSERT INTO water_history (sensor_id, water_level, flow_rate) VALUES (" +
                              std::to_string(waterData.sensorId) + ", " +
                              std::to_string(waterData.waterLevel) + ", " +
                              std::to_string(waterData.flowRate) + ")";

            if (mysqlConn_->update(sql)) {
                std::cout << "-> [数据库] 数据异步落盘成功！" << std::endl;
            } else {
                std::cerr << "-> [数据库] 数据写入失败！" << std::endl;
            }

	    // 将时序数据打入 Redis 的 ZSet 高频缓存中
            if (redisConn_->cacheTimeSeriesData(waterData.sensorId, waterData.waterLevel)) {
                std::cout << "-> [内存] Redis ZSet 毫秒级时序缓存更新成功！" << std::endl;
            }

	    // 1. 从状态机引擎中查出该节点的真实警戒阈值
            float realThreshold = scheduler_->getThreshold(waterData.sensorId);

            // 2. 写入最新状态 (Hash)
            redisConn_->updateLatestState(waterData.sensorId, waterData.waterLevel, waterData.flowRate, realThreshold);

	    //将数据扔给状态机进行实时决策
	    scheduler_->processAndSchedule(waterData.sensorId, waterData.waterLevel);

            std::cout << "=======================================\n" << std::endl;
        } else if (header.type == MsgType::HEARTBEAT) {
            std::cout << "[心跳包] 维持连接 FD: " << clientFd << std::endl;
        }

        // 6. 包处理完毕，将这部分数据从缓冲区中抹除，进入下一次循环尝试切下一个包 (解决粘包)
        buffer.erase(0, totalPacketLen);
    }
}
