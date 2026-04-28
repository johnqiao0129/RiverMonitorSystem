-- 创建专属数据库
CREATE DATABASE IF NOT EXISTS river_monitor DEFAULT CHARSET utf8mb4 COLLATE utf8mb4_unicode_ci;
USE river_monitor;

-- 1. 传感器站点基础信息表 (相对静态的数据)
CREATE TABLE IF NOT EXISTS sensor_info (
    sensor_id INT PRIMARY KEY COMMENT '传感器唯一编号 (聚簇索引)',
    location VARCHAR(100) NOT NULL COMMENT '安装位置',
    alert_threshold FLOAT NOT NULL COMMENT '警戒水位阈值(米)',
    status TINYINT DEFAULT 1 COMMENT '状态: 1正常, 0离线'
) ENGINE=InnoDB;

-- 2. 历史水位流数据表 (海量高频写入)
CREATE TABLE IF NOT EXISTS water_history (
    id BIGINT AUTO_INCREMENT PRIMARY KEY COMMENT '主键，保证数据页按顺序递增写入，减少B+树页分裂',
    sensor_id INT NOT NULL COMMENT '关联的传感器编号',
    water_level FLOAT NOT NULL COMMENT '水位(米)',
    flow_rate FLOAT NOT NULL COMMENT '流量(立方米/秒)',
    record_time TIMESTAMP DEFAULT CURRENT_TIMESTAMP COMMENT '记录时间',
    
    -- 【核心优化】：针对 (sensor_id, record_time) 建立联合二级索引
    INDEX idx_sensor_time (sensor_id, record_time)
) ENGINE=InnoDB;

-- 插入一些测试站点数据
INSERT INTO sensor_info (sensor_id, location, alert_threshold) VALUES 
(1001, '上游一号水文站', 25.0),
(1002, '中游二号水文站', 28.5);
