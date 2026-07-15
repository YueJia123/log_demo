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
    int         logEffectDay    = 180;  // 日志文件有效天数
    int         logEffectHour   = 0;    // 日志文件有效小时数
    int         logEffectMinute = 0;    // 日志文件有效分钟数
    int         logEffectSecond = 0;    // 日志文件有效秒数
};

/// 日志类
class Logger {
public:
    Logger();
    ~Logger();

    /// 从配置文件初始化
    bool Init(const std::string& confPath);

    /// 手动设置配置
    void SetConfig(const LogConfig& cfg);

    /// 写日志
    void Log(int level, char* fmt);

    /// 停止日志线程
    void Shutdown();

private:
    // 解析配置文件
    bool ParseConfig(const std::string& confPath);
    // 去除字符串首尾空白
    static std::string Trim(const std::string& s);

    // 打开/切换日志文件 (生成带时间戳的文件名)
    bool OpenLogFile(char *strFileName = nullptr);
    // 检查是否需要滚动文件
    void CheckRotation();
    // 生成时间戳字符串 (用于文件名)
    static std::string MakeTimestamp();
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
    std::string m_currentFileName;  // 当前日志文件名

    // 异步队列
    std::queue<std::string> m_queue;
    std::condition_variable m_cv;
    std::thread             m_workerThread;
    std::atomic<bool>       m_running{false};
};

#endif // LOG_H
