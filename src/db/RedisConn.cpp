#include "db/RedisConn.h"
#include <iostream>
#include <chrono>
#include <sstream>

RedisConn::RedisConn() : context_(nullptr) {}

RedisConn::~RedisConn() {
    if (context_) {
        redisFree(context_); // RAII：自动释放连接
    }
}

bool RedisConn::connect(const std::string& ip, int port) {
    context_ = redisConnect(ip.c_str(), port);
    if (context_ == nullptr || context_->err) {
        if (context_) {
            std::cerr << "Redis 连接失败: " << context_->errstr << std::endl;
            redisFree(context_);
            context_ = nullptr;
        } else {
            std::cerr << "Redis 内存分配失败" << std::endl;
        }
        return false;
    }
    return true;
}

// 完美契合开题报告：使用 ZSet 存储时序数据
bool RedisConn::cacheTimeSeriesData(int sensorId, float waterLevel) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!context_) return false;

    // 1. 获取当前毫秒级时间戳 (作为 ZSet 的分数 Score)
    auto now = std::chrono::system_clock::now().time_since_epoch();
    long long timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();

    // 2. 构造 Redis 命令：ZADD sensor:1001:history <timestamp> <waterLevel>
    // 这样存的好处是，前端以后如果要查“过去5分钟的波形”，只需执行 ZRANGEBYSCORE 即可，速度极快！
    redisReply* reply = (redisReply*)redisCommand(context_, 
        "ZADD sensor:%d:history %lld %f", sensorId, timestamp, waterLevel);

    if (reply == nullptr) {
        std::cerr << "Redis ZADD 执行失败" << std::endl;
        return false;
    }

    freeReplyObject(reply);
    return true;
}

// 将最新状态组装成 JSON 字符串，存入 Redis 的 Hash 结构中
bool RedisConn::updateLatestState(int sensorId, float waterLevel, float flowRate, float threshold) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!context_) return false;

    std::ostringstream jsonStream;
    jsonStream << "{\"sensorId\":" << sensorId
               << ",\"waterLevel\":" << waterLevel
               << ",\"flowRate\":" << flowRate
	       << ",\"threshold\":" << threshold << "}";

    std::string jsonStr = jsonStream.str();

    // 使用 HSET 命令，将数据存入名为 sensor:latest 的哈希表中
    redisReply* reply = (redisReply*)redisCommand(context_,
        "HSET sensor:latest %d %s", sensorId, jsonStr.c_str());

    if (reply == nullptr) return false;
    freeReplyObject(reply);
    return true;
}

// 直接让 Redis 吐出全量最新数据的 JSON 数组
std::string RedisConn::getAllLatestStateJson() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!context_) return "[]";

    // HVALS 命令会返回哈希表 sensor:latest 中的所有 value (也就是我们存进去的 json 字符串)
    redisReply* reply = (redisReply*)redisCommand(context_, "HVALS sensor:latest");

    if (reply == nullptr || reply->type != REDIS_REPLY_ARRAY) {
        if (reply) freeReplyObject(reply);
        return "[]";
    }

    // 拼接最终的 JSON 数组返回给 HTTP 模块
    std::ostringstream result;
    result << "[";
    for (size_t i = 0; i < reply->elements; ++i) {
        if (i > 0) result << ",";
        result << reply->element[i]->str;
    }
    result << "]";

    freeReplyObject(reply);
    return result.str();
}
