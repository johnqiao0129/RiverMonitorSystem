#include <iostream>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <thread>
#include <chrono>
#include <random>
#include <vector>
#include "../include/protocol/Protocol.h"

int main() {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in serv_addr;
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(8080);
    inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr);

    if (connect(sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) return -1;
    std::cout << "核心服务器连接成功! 准备发射 17 节点全流域并发数据流..." << std::endl;

    std::default_random_engine gen;
    std::uniform_real_distribution<float> diff(-0.8f, 0.8f);

    int nodeCount = 17;
    std::vector<int> ids = {
        1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008, 1009, 1010,
        1011, 1012, 1013, 1014, 1015, 1016, 1017
    };

    // 精心设计的基础水位：1011触发警告，1015触发危急
    std::vector<float> waterLevels = {
        24.0f, 21.0f, 28.5f, 19.0f, 32.0f, 16.5f, 38.0f, 24.0f, 18.0f, 29.0f,
        16.0f, 10.0f, 8.0f,  19.0f, 49.0f, 25.0f, 22.0f
    };

    // 全面的流量分布：涵盖涓涓细流(30)到开闸泄洪(750)
    std::vector<float> flowRates = {
        150.0f, 120.0f, 200.0f, 90.0f, 300.0f, 120.0f, 500.0f, 160.0f, 110.0f, 240.0f,
        80.0f,  45.0f,  30.0f,  95.0f, 750.0f, 210.0f, 180.0f
    };

    size_t singlePacketLen = sizeof(ProtocolHeader) + sizeof(WaterDataBody);

    // 疯狂循环发包，模拟真实业务场景
    for(int i = 0; i < 500; ++i) {
        char* stickyBuffer = new char[singlePacketLen * nodeCount];

        for(int j = 0; j < nodeCount; ++j) {
            waterLevels[j] += diff(gen); // 叠加随机波动

            WaterDataBody body = { (uint32_t)ids[j], waterLevels[j], flowRates[j] + diff(gen)*10 };
            ProtocolHeader header = { 0x5A5A, MsgType::WATER_SENSOR_DATA, sizeof(WaterDataBody) };

            std::memcpy(stickyBuffer + (j * singlePacketLen), &header, sizeof(ProtocolHeader));
            std::memcpy(stickyBuffer + (j * singlePacketLen) + sizeof(ProtocolHeader), &body, sizeof(WaterDataBody));
        }

        send(sock, stickyBuffer, singlePacketLen * nodeCount, 0);
        std::cout << "[全流域调度] 第 " << i+1 << " 波联合数据流发射，包含 " << nodeCount << " 个物理节点" << std::endl;

        delete[] stickyBuffer;
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }

    close(sock);
    return 0;
}

