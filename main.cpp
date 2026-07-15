#include "Log.h"
#include <iostream>
#include <thread>
#include <chrono>

int main() {
    // 1. 创建 Logger 实例并从配置文件初始化
    Logger log;
    if (!log.Init("logconf.conf")) {
        std::cerr << "日志初始化失败!" << std::endl;
        return -1;
    }

    // 2. 多级别日志
    log.Log(LOG_DEBUG, __FILE__, __LINE__, "这是一条调试日志, value=%d", 100);
    log.Log(LOG_INFO,  __FILE__, __LINE__, "这是一条信息日志, name=%s", "hello");
    log.Log(LOG_WARN,  __FILE__, __LINE__, "这是一条警告日志, temp=%.1f", 36.5);
    log.Log(LOG_ERROR, __FILE__, __LINE__, "这是一条错误日志, code=%d", -1);
    log.Log(LOG_FATAL, __FILE__, __LINE__, "这是一条致命日志");

    // 3. 多线程写日志 (测试线程安全)
    std::thread t1([&log] {
        for (int i = 0; i < 10; ++i) {
            log.Log(LOG_INFO, __FILE__, __LINE__,
                    "==============================================================[Thread-1] message %d", i);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });
    std::thread t2([&log] {
        for (int i = 0; i < 10; ++i) {
            log.Log(LOG_WARN, __FILE__, __LINE__,
                    "==============================================================[Thread-2] message %d", i);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });

    t1.join();
    t2.join();

    // 4. 关闭日志
    log.Shutdown();
    std::cout << "日志测试完成!" << std::endl;
    return 0;
}
