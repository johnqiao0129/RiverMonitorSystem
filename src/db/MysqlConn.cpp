#include "db/MysqlConn.h"
#include <iostream>

MysqlConn::MysqlConn() {
    // 初始化 MySQL 环境
    conn_ = mysql_init(nullptr);
    if (conn_ == nullptr) {
        std::cerr << "MySQL 初始化失败!" << std::endl;
    }
}

MysqlConn::~MysqlConn() {
    if (conn_ != nullptr) {
        mysql_close(conn_); // 释放连接资源
    }
}

bool MysqlConn::connect(const std::string& host, const std::string& user, 
                        const std::string& passwd, const std::string& dbName, int port) {
    if (conn_ == nullptr) return false;

    // 连接数据库
    MYSQL* res = mysql_real_connect(conn_, host.c_str(), user.c_str(), 
                                    passwd.c_str(), dbName.c_str(), port, nullptr, 0);
    if (res == nullptr) {
        std::cerr << "连接数据库失败: " << mysql_error(conn_) << std::endl;
        return false;
    }
    
    // 设置字符集，防止中文乱码
    mysql_query(conn_, "set names utf8mb4");
    return true;
}

bool MysqlConn::update(const std::string& sql) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (mysql_query(conn_, sql.c_str())) {
        std::cerr << "SQL执行失败: " << sql << "\n错误信息: " << mysql_error(conn_) << std::endl;
        return false;
    }
    return true;
}

MYSQL_RES* MysqlConn::query(const std::string& sql) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (mysql_query(conn_, sql.c_str())) {
        std::cerr << "查询失败: " << mysql_error(conn_) << std::endl;
        return nullptr;
    }
    return mysql_store_result(conn_);
}
