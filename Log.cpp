#include "Log.h"

#include <iostream>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <unistd.h>
#include <ctime>
#include <cstring>
#include <fstream>
#include <sstream>
#include <algorithm>

Logger::Logger() {

}

Logger::~Logger() {
    Shutdown();
}

// ====================== 初始化 ======================
bool Logger::Init(const std::string& confPath) {
    if (!ParseConfig(confPath)) {
        std::cerr << "[Logger] Failed to parse config: " << confPath << std::endl;
        return false;
    }

    // 确保日志目录存在
    if (m_cfg.logFileSwitch) {
        std::string cmd = "mkdir -p \"" + m_cfg.logFilePath + "\"";
        system(cmd.c_str());
        OpenLogFile();
        CleanOldLogs();
    }

    // 启动异步队列线程
    if (m_cfg.logFileQueueSwitch) {
        m_running = true;
        m_workerThread = std::thread(&Logger::QueueWorker, this);
    }

    return true;
}

void Logger::SetConfig(const LogConfig& cfg) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_cfg = cfg;
}

void Logger::Shutdown() {
    if (m_running) {
        m_running = false;
        m_cv.notify_all();
        if (m_workerThread.joinable()) {
            m_workerThread.join();
        }
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_ofs.is_open()) {
        m_ofs.close();
    }
}

// ====================== 配置解析 ======================
bool Logger::ParseConfig(const std::string& confPath) {
    std::ifstream ifs(confPath);
    if (!ifs.is_open()) return false;

    LogConfig cfg;
    std::string line;
    while (std::getline(ifs, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == '#') continue;

        auto pos = line.find('=');
        if (pos == std::string::npos) continue;

        std::string key = Trim(line.substr(0, pos));
        std::string val = Trim(line.substr(pos + 1));

        if (key == "logSwitch")           
            cfg.logSwitch           = (val == "on" || val == "1" || val == "true");
        else if (key == "logFileSwitch")  
            cfg.logFileSwitch       = (val == "on" || val == "1" || val == "true");
        else if (key == "logTerminalSwitch") 
            cfg.logTerminalSwitch = (val == "on" || val == "1" || val == "true");
        else if (key == "logFileQueueSwitch") 
            cfg.logFileQueueSwitch = (val == "on" || val == "1" || val == "true");
        else if (key == "logOutputLevelFile") {
            // 取最小值作为阈值
            std::stringstream ss(val);
            std::string token;
            int minLevel = LOG_FATAL;
            while (std::getline(ss, token, ',')) {
                int lv = std::stoi(Trim(token));
                if (lv < minLevel) minLevel = lv;
            }
            cfg.logOutputLevelFile = minLevel;
        }
        else if (key == "logOutputLevelTerminal") {
            std::stringstream ss(val);
            std::string token;
            int minLevel = LOG_FATAL;
            while (std::getline(ss, token, ',')) {
                int lv = std::stoi(Trim(token));
                if (lv < minLevel) minLevel = lv;
            }
            cfg.logOutputLevelTerminal = minLevel;
        }
        else if (key == "logName")        cfg.logName       = val;
        else if (key == "logFilePath")    cfg.logFilePath   = val;
        else if (key == "logMixSize")     cfg.logMixSize    = std::stoi(val);
        else if (key == "logBehavior")    cfg.logBehavior   = std::stoi(val);
        else if (key == "logEffectDay")    cfg.logEffectDay    = std::stoi(val);
        else if (key == "logEffectHour")   cfg.logEffectHour   = std::stoi(val);
        else if (key == "logEffectMinute") cfg.logEffectMinute = std::stoi(val);
        else if (key == "logEffectSecond") cfg.logEffectSecond = std::stoi(val);
    }
    m_cfg = cfg;
    return true;
}

std::string Logger::Trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

// ====================== 日志写入 ======================
void Logger::Log(int level, char* fmt) 
{
    if (!m_cfg.logSwitch) return;

    // 等级过滤: 至少要通过文件或终端其中一个的阈值才写
    if (level < m_cfg.logOutputLevelFile && level < m_cfg.logOutputLevelTerminal)
        return;

    // 格式化用户消息
    //char buf[4096] = {0};
    //sprintf(buf, "%s", fmt);

    // 组装完整日志行
    // 格式: [2026-07-15 13:00:00] [INFO ] message
    //std::string logLine = "[" + GetTimeStr() + "] [" + LevelStr(level) + "] " + std::string(buf) + "\n";
    std::string logLine = "[" + GetTimeStr() + "] [" + LevelStr(level) + "] " + std::string(fmt) + "\n";


    if (m_cfg.logFileQueueSwitch) {
        // 异步: 放入队列 (携带等级信息)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            // 用前缀编码等级: "<level>msg"
            m_queue.push(std::to_string(level) + "\x01" + logLine);
        }
        m_cv.notify_one();
    } else {
        // 同步: 直接写入
        WriteLog(level, logLine);
    }
}

void Logger::WriteLog(int level, const std::string& msg) {
    std::lock_guard<std::mutex> lock(m_mutex);

    // 终端输出 (受等级阈值限制)
    if (m_cfg.logTerminalSwitch && level >= m_cfg.logOutputLevelTerminal) {
        std::cout << msg;
        std::cout.flush();
    }

    // 文件输出 (受等级阈值限制)
    if (m_cfg.logFileSwitch && level >= m_cfg.logOutputLevelFile) {
        CheckRotation();
        if (m_ofs.is_open()) {
            m_ofs << msg;
            m_ofs.flush();
        }
    }
}

// ====================== 文件管理 ======================
bool Logger::OpenLogFile(char *strFileName) {
    if (m_ofs.is_open()) m_ofs.close();

    if (strFileName != nullptr) {
        m_currentFileName = std::string(strFileName);
    } else {
        m_currentFileName = m_cfg.logName + "_" + MakeTimestamp() + ".log";
    }
    std::string fullPath = m_cfg.logFilePath + "/" + m_currentFileName;
    m_ofs.open(fullPath, std::ios::app);
    return m_ofs.is_open();
}

void Logger::CheckRotation() {
    if (!m_ofs.is_open()) return;

    // 检查当前文件是否还存在 (可能被外部删除)
    std::string fullPath = m_cfg.logFilePath + "/" + m_currentFileName;
    struct stat st;
    if (stat(fullPath.c_str(), &st) != 0) {
        OpenLogFile((char*)m_currentFileName.c_str());
        return;
    }

    if (m_cfg.logBehavior != 1) return;

    long maxBytes = (long)m_cfg.logMixSize * 1024 * 1024;
    if (st.st_size < maxBytes) return;

    // 达到大小限制, 创建新的带时间戳的文件
    OpenLogFile();
    CleanOldLogs();
}

void Logger::CleanOldLogs() {
    // 汇总各时间单位，全部为 0 则不清理
    time_t totalSeconds = (time_t)m_cfg.logEffectDay    * 86400
                        + (time_t)m_cfg.logEffectHour   * 3600
                        + (time_t)m_cfg.logEffectMinute * 60
                        + (time_t)m_cfg.logEffectSecond;
    if (totalSeconds <= 0) return;

    DIR* dir = opendir(m_cfg.logFilePath.c_str());
    if (!dir) return;

    time_t now = time(nullptr);
    time_t cutoff = now - totalSeconds;

    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr) {
        std::string name(ent->d_name);
        // 只处理以 logName 开头的日志文件
        if (name.find(m_cfg.logName) != 0) continue;
        if (name == m_currentFileName) continue; // 跳过当前日志文件

        std::string fullPath = m_cfg.logFilePath + "/" + name;
        struct stat st;
        if (stat(fullPath.c_str(), &st) == 0) {
            if (st.st_mtime < cutoff) {
                remove(fullPath.c_str());
            }
        }
    }
    closedir(dir);
}

// ====================== 异步队列 ======================
void Logger::QueueWorker() {
    while (m_running) {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_cv.wait(lock, [this] { return !m_queue.empty() || !m_running; });

        // 批量取出所有待写日志
        while (!m_queue.empty()) {
            std::string raw = m_queue.front();
            m_queue.pop();

            // 解码: "<level>\x01<msg>"
            auto sep = raw.find('\x01');
            int level = LOG_DEBUG;
            std::string msg;
            if (sep != std::string::npos) {
                level = std::stoi(raw.substr(0, sep));
                msg   = raw.substr(sep + 1);
            } else {
                msg = raw;
            }

            lock.unlock();

            // 终端输出 (受等级阈值限制)
            if (m_cfg.logTerminalSwitch && level >= m_cfg.logOutputLevelTerminal) {
                std::cout << msg;
                std::cout.flush();
            }
            // 文件输出 (受等级阈值限制)
            if (m_cfg.logFileSwitch && level >= m_cfg.logOutputLevelFile) {
                CheckRotation();
                if (m_ofs.is_open()) {
                    m_ofs << msg;
                    m_ofs.flush();
                }
            }
            lock.lock();
        }
    }

    // 退出前排空剩余队列
    std::lock_guard<std::mutex> lock(m_mutex);
    while (!m_queue.empty()) {
        std::string raw = m_queue.front();
        m_queue.pop();

        auto sep = raw.find('\x01');
        int level = LOG_DEBUG;
        std::string msg;
        if (sep != std::string::npos) {
            level = std::stoi(raw.substr(0, sep));
            msg   = raw.substr(sep + 1);
        } else {
            msg = raw;
        }

        if (m_cfg.logTerminalSwitch && level >= m_cfg.logOutputLevelTerminal) {
            std::cout << msg;
            std::cout.flush();
        }
        if (m_cfg.logFileSwitch && level >= m_cfg.logOutputLevelFile && m_ofs.is_open()) {
            m_ofs << msg;
            m_ofs.flush();
        }
    }
}

// ====================== 工具函数 ======================
std::string Logger::MakeTimestamp() {
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char ts[64];
    strftime(ts, sizeof(ts), "%Y%m%d_%H%M%S", &tm_now);
    return std::string(ts);
}

std::string Logger::GetTimeStr() {
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm_now);
    return std::string(buf);
}

const char* Logger::LevelStr(int level) {
    switch (level) {
        case LOG_DEBUG: return "DEBUG";
        case LOG_INFO:  return "INFO ";
        case LOG_WARN:  return "WARN ";
        case LOG_ERROR: return "ERROR";
        case LOG_FATAL: return "FATAL";
        default:        return "UNKN ";
    }
}
