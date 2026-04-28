#include "scheduler/SchedulerFSM.h"
#include <iostream>
#include <numeric>

SchedulerFSM::SchedulerFSM(MysqlConn* dbConn) : dbConn_(dbConn) {
    // 构造时，可选择不立刻加载，由外部控制加载时机
}

bool SchedulerFSM::loadThresholds() {
    std::string sql = "SELECT sensor_id, alert_threshold FROM sensor_info";
    MYSQL_RES* res = dbConn_->query(sql);
    
    if (res == nullptr) {
        std::cerr << "[调度中心] 无法从数据库加载配置信息！" << std::endl;
        return false;
    }

    std::lock_guard<std::mutex> lock(cacheMutex_);
    thresholdCache_.clear(); // 先清空旧缓存

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res))) {
        int id = std::stoi(row[0]);
        float threshold = std::stof(row[1]);
        thresholdCache_[id] = threshold;
    }

    mysql_free_result(res); // 释放结果集内存

    // 动态日志输出
    std::cout << "[调度中心] 系统初始化完成：已从数据库实时同步 " 
              << thresholdCache_.size() 
              << " 个监控站点的业务阈值。" << std::endl;
              
    return true;
}

float SchedulerFSM::getSmoothedWaterLevel(int sensorId, float rawLevel) {
    // 获取该站点的历史数据队列（如果不存在会自动创建）
    auto& window = waterLevelWindows_[sensorId];

    // 1. 将最新采集的水位数据推入队尾
    window.push_back(rawLevel);

    // 2. 如果队列长度超过了设定的窗口大小，剔除最老的数据（队头）
    if (window.size() > FILTER_WINDOW_SIZE) {
        window.pop_front();
    }

    // 3. 计算当前窗口内所有数据的平均值
    float sum = std::accumulate(window.begin(), window.end(), 0.0f);
    float smoothedLevel = sum / window.size();

    return smoothedLevel;
}

float SchedulerFSM::getThreshold(int sensorId) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    auto it = thresholdCache_.find(sensorId);
    if (it != thresholdCache_.end()) {
        return it->second;
    }
    return 28.0f; // 默认保底阈值
}

WaterState SchedulerFSM::processAndSchedule(int sensorId, float currentWaterLevel) {
    float threshold = 0.0f;

    {
        std::lock_guard<std::mutex> lock(cacheMutex_);
        auto it = thresholdCache_.find(sensorId);
        if (it == thresholdCache_.end()) {
            return WaterState::NORMAL;
        }
        threshold = it->second;
    }

    //将原始水位(currentWaterLevel)进行平滑处理
    float smoothedLevel = getSmoothedWaterLevel(sensorId, currentWaterLevel);

    // 状态与指令变量
    WaterState currentState = WaterState::NORMAL;
    std::string alarmLevel = "";
    std::string dispatchAction = "";
    bool triggerAlarm = false;

    if (smoothedLevel >= threshold && smoothedLevel < (threshold * 1.05f)) {
        currentState = WaterState::WARNING;
        alarmLevel = "WARNING";
        dispatchAction = "下发防汛预警，建议开启泄洪闸门 30%";
        triggerAlarm = true;

        std::cout << "\n⚠️ [调度中心-警告] 节点 " << sensorId << " 水位("
                  << smoothedLevel << "m) 达到警戒线(" << threshold << "m)!" << std::endl;
    }
    else if (smoothedLevel >= (threshold * 1.05f)) {
        currentState = WaterState::CRITICAL;
        alarmLevel = "CRITICAL";
        dispatchAction = "启动一级防洪响应，强制开启泄洪闸门 100%！";
        triggerAlarm = true;

        std::cout << "\n🚨 [调度中心-危急] 节点 " << sensorId << " 水位("
                  << smoothedLevel << "m) 严重超限(" << threshold << "m)!" << std::endl;
    }

    // 如果触发了报警，立刻生成 SQL 语句并异步落盘
    if (triggerAlarm) {
        // 拼接 INSERT 语句 (注意字符串字段需要加单引号)
        std::string sql = "INSERT INTO alarm_logs (sensor_id, water_level, threshold, alarm_level, dispatch_action) VALUES (" +
                          std::to_string(sensorId) + ", " +
                          std::to_string(smoothedLevel) + ", " +
                          std::to_string(threshold) + ", '" +
                          alarmLevel + "', '" +
                          dispatchAction + "')";

        if (dbConn_->update(sql)) {
            std::cout << "-> [审计] 调度指令与报警记录已安全写入 MySQL 数据库。" << std::endl;
        } else {
            std::cerr << "-> [审计-严重错误] 报警记录写入数据库失败！" << std::endl;
        }
    }

    return currentState;
}
