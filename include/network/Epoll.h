#ifndef EPOLL_H
#define EPOLL_H

#include <sys/epoll.h>
#include <vector>
#include <unistd.h>

class Epoll {
public:
    Epoll();
    ~Epoll();

    // 禁用拷贝构造和赋值操作，确保 Epoll 句柄的唯一性 (RAII 核心原则)
    Epoll(const Epoll&) = delete;
    Epoll& operator=(const Epoll&) = delete;

    // 添加、修改、删除监听的 Socket fd
    bool addFd(int fd, uint32_t events);
    bool modFd(int fd, uint32_t events);
    bool delFd(int fd);

    // 核心等待函数，返回活跃的事件列表
    int wait(std::vector<epoll_event>& activeEvents, int timeoutMs = -1);

private:
    int epollFd_; // 内核创建的 epoll 实例句柄
    std::vector<epoll_event> events_; // 预分配的数组，用于接收内核返回的事件
};

#endif // EPOLL_H
