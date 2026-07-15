#ifndef LOG_H
#define LOG_H

#include <string>
#include <fstream>
#include <mutex>
#include <queue>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <vector>

/// 日志等级 (与配置文件中的数字对应)
enum LogLevel {
    LOG_DEBUG = 1,
    LOG_INFO  = 2,
    LOG_WARN  = 3,
    LOG_ERROR = 4,
    LOG_FATAL = 5
};

/// 日志配置
struct LogConfig {
    bool logSwitch           = true;   // 日志总开关
    bool logFileSwitch       = true;   // 是否写入文件
    bool logTerminalSwitch   = true;   // 是否打印到终端
    bool logFileQueueSwitch  = false;  // 是否开启异步队列

    int  logOutputLevelFile     = LOG_DEBUG;  // 文件输出最低等级
    int  logOutputLevelTerminal = LOG_DEBUG;  // 终端输出最低等级

    std::string logName;          // 日志文件名 (不含扩展名)
    std::string logFilePath;      // 日志文件保存目录
    int         logMixSize    = 20;    // 单个日志文件最大大小 (MB)
    int         logBehavior   = 1;     // 达到上限行为: 0=继续写入, 1=新建文件
    int         logEffectDay  = 180;   // 日志文件有效天数
};

/// 日志类 (线程安全单例)
class Logger {
public:
    static Logger* Instance();

    /// 从配置文件初始化
    bool Init(const std::string& confPath);

    /// 手动设置配置
    void SetConfig(const LogConfig& cfg);

    /// 写日志
    void Log(int level, const char* file, int line, const char* fmt, ...);

    /// 停止日志线程
    void Shutdown();

private:
    Logger() = default;
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    // 解析配置文件
    bool ParseConfig(const std::string& confPath);
    // 去除字符串首尾空白
    static std::string Trim(const std::string& s);

    // 打开/切换日志文件
    bool OpenLogFile();
    // 检查是否需要滚动文件
    void CheckRotation();
    // 清理过期日志
    void CleanOldLogs();
    // 格式化当前时间字符串
    static std::string GetTimeStr();
    // 等级转字符串
    static const char* LevelStr(int level);

    // 异步队列工作线程
    void QueueWorker();

    // 写入一条日志 (内部, level用于等级过滤)
    void WriteLog(int level, const std::string& msg);

private:
    LogConfig   m_cfg;
    std::mutex  m_mutex;
    std::ofstream m_ofs;

    // 异步队列
    std::queue<std::string> m_queue;
    std::condition_variable m_cv;
    std::thread             m_workerThread;
    std::atomic<bool>       m_running{false};
};

// ============= 便捷宏 =============
#define LOG_DEBUG(fmt, ...) Logger::Instance()->Log(LogLevel::LOG_DEBUG, __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_INFO(fmt, ...)  Logger::Instance()->Log(LogLevel::LOG_INFO,  __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt, ...)  Logger::Instance()->Log(LogLevel::LOG_WARN,  __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) Logger::Instance()->Log(LogLevel::LOG_ERROR, __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_FATAL(fmt, ...) Logger::Instance()->Log(LogLevel::LOG_FATAL, __FILE__, __LINE__, fmt, ##__VA_ARGS__)

#endif // LOG_H
