#include "network/Epoll.h"
#include <stdexcept>
#include <cstring>
#include <iostream>

// 每次 epoll_wait 最多返回的事件数量
const int MAX_EVENTS = 1024; 

Epoll::Epoll() : events_(MAX_EVENTS) {
    // epoll_create1(0) 比传统的 epoll_create 更现代
    epollFd_ = epoll_create1(0);
    if (epollFd_ == -1) {
        throw std::runtime_error("创建 Epoll 实例失败 (epoll_create1 failed)");
    }
}

Epoll::~Epoll() {
    if (epollFd_ != -1) {
        close(epollFd_); // 对象生命周期结束时，自动清理底层 fd
    }
}

bool Epoll::addFd(int fd, uint32_t events) {
    epoll_event ev;
    ev.data.fd = fd;
    ev.events = events;
    return epoll_ctl(epollFd_, EPOLL_CTL_ADD, fd, &ev) == 0;
}

bool Epoll::modFd(int fd, uint32_t events) {
    epoll_event ev;
    ev.data.fd = fd;
    ev.events = events;
    return epoll_ctl(epollFd_, EPOLL_CTL_MOD, fd, &ev) == 0;
}

bool Epoll::delFd(int fd) {
    return epoll_ctl(epollFd_, EPOLL_CTL_DEL, fd, nullptr) == 0;
}

int Epoll::wait(std::vector<epoll_event>& activeEvents, int timeoutMs) {
    // 阻塞等待内核通知
    int numEvents = epoll_wait(epollFd_, events_.data(), events_.size(), timeoutMs);
    
    // 如果有事件发生，将其拷贝到外部传入的 vector 中
    if (numEvents > 0) {
        activeEvents.assign(events_.begin(), events_.begin() + numEvents);
    }
    return numEvents;
}
