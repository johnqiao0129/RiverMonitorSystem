#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <cstdint>

// 强制编译器 1 字节对齐，防止网络传输时因为内存对齐(Padding)导致字节错位
#pragma pack(push, 1)

// 枚举：消息体类型 (2字节)
enum class MsgType : uint16_t {
    HEARTBEAT = 1,       // 心跳包，维持长连接
    WATER_SENSOR_DATA = 2, // 传感器上报的水位/流量数据
    ALARM_EVENT = 3      // 报警事件
};

// 自定义二进制定长包头 (共 8 字节)
struct ProtocolHeader {
    uint16_t magicNumber; // 魔数 (Magic Number)，用于标识数据包的合法性，例如固定为 0x5A5A
    MsgType type;         // 消息类型
    uint32_t bodyLength;  // 动态消息体的长度
};

// 模拟一个传感器的消息体结构 (假设业务类型是 WATER_SENSOR_DATA)
struct WaterDataBody {
    uint32_t sensorId;    // 传感器编号
    float waterLevel;     // 当前水位 (米)
    float flowRate;       // 当前流量 (立方米/秒)
};

#pragma pack(pop)

#endif // PROTOCOL_H
