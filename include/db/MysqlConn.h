#ifndef MYSQL_CONN_H
#define MYSQL_CONN_H

#include <mysql/mysql.h>
#include <string>
#include <mutex>

class MysqlConn {
public:
    MysqlConn();
    ~MysqlConn();

    // 建立数据库连接
    bool connect(const std::string& host, const std::string& user, 
                 const std::string& passwd, const std::string& dbName, int port = 3306);
                 
    // 执行非查询类的 SQL 语句 (INSERT, UPDATE, DELETE)
    bool update(const std::string& sql);

    // 执行查询类的 SQL 语句 (SELECT)
    MYSQL_RES* query(const std::string& sql);

private:
    // 防止外部拷贝导致底层连接句柄混乱 (RAII 原则)
    MysqlConn(const MysqlConn&) = delete;
    MysqlConn& operator=(const MysqlConn&) = delete;

    MYSQL* conn_;       // MySQL 底层连接句柄
    std::mutex mutex_;  // 保证单连接下的线程安全

};

#endif // MYSQL_CONN_H
