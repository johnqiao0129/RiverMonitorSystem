#ifndef SCHEDULER_FSM_H
#define SCHEDULER_FSM_H

#include <unordered_map>
#include <deque>
#include <string>
#include <mutex>
#include "db/MysqlConn.h"

// 流域水情状态机枚举
enum class WaterState {
    NORMAL,     // 安全：水位低于警戒线
    WARNING,    // 警戒：水位达到警戒线
    CRITICAL    // 超限：水位远超警戒线 (例如超过警戒线 20%)
};

class SchedulerFSM {
public:
    SchedulerFSM(MysqlConn* dbConn);
    ~SchedulerFSM() = default;

    // 从数据库加载所有传感器的报警阈值到内存
    bool loadThresholds();

    // 核心调度引擎：输入传感器ID和当前水位，输出当前状态并生成调度指令
    WaterState processAndSchedule(int sensorId, float currentWaterLevel);

    float getThreshold(int sensorId);

private:
    MysqlConn* dbConn_;
    
    // 内存缓存：<传感器ID, 警戒阈值>
    std::unordered_map<int, float> thresholdCache_;
    // 保护缓存的读写锁 (多线程环境下)
    std::mutex cacheMutex_;
    // 核心存储结构：记录每个传感器最近 N 次的实时水位
    std::unordered_map<int, std::deque<float>> waterLevelWindows_;
    // 滑动窗口的容量设定（N=5表示取最近5次数据的平均值）
    const size_t FILTER_WINDOW_SIZE = 5;

    // 内部滤波计算函数
    float getSmoothedWaterLevel(int sensorId, float rawLevel);
};

#endif // SCHEDULER_FSM_H
