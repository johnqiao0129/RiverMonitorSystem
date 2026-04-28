#ifndef REDIS_CONN_H
#define REDIS_CONN_H

#include <hiredis/hiredis.h>
#include <string>
#include <mutex>

class RedisConn {
public:
    RedisConn();
    ~RedisConn();

    // 连接 Redis 服务器
    bool connect(const std::string& ip = "127.0.0.1", int port = 6379);

    // 【核心业务】将实时水位流写入 Redis 的有序集合 (ZSet)
    bool cacheTimeSeriesData(int sensorId, float waterLevel);

    // 更新传感器的最新完整状态 (存入 Redis Hash)
    bool updateLatestState(int sensorId, float waterLevel, float flowRate, float threshold);
    
    // 从 Redis Hash 中拉取所有传感器的最新状态，直接组装成 JSON 返回
    std::string getAllLatestStateJson();

private:
    RedisConn(const RedisConn&) = delete;
    RedisConn& operator=(const RedisConn&) = delete;

    redisContext* context_; // hiredis 的底层连接上下文
    std::mutex mutex_;      // 线程安全锁
};

#endif // REDIS_CONN_H
