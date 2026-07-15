#include "Log.h"
#include <iostream>
#include <thread>
#include <chrono>

int main() {
    // 1. 从配置文件初始化日志系统
    if (!Logger::Instance()->Init("logconf.conf")) {
        std::cerr << "日志初始化失败!" << std::endl;
        return -1;
    }

    // 2. 多级别日志
    LOG_DEBUG("这是一条调试日志, value=%d", 100);
    LOG_INFO("这是一条信息日志, name=%s", "hello");
    LOG_WARN("这是一条警告日志, temp=%.1f", 36.5);
    LOG_ERROR("这是一条错误日志, code=%d", -1);
    LOG_FATAL("这是一条致命日志");

    // 3. 多线程写日志 (测试线程安全)
    std::thread t1([] {
        for (int i = 0; i < 100000000; ++i) {
            LOG_INFO("==============================================================[Thread-1] message %d", i);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });
    std::thread t2([] {
        for (int i = 0; i < 10; ++i) {
            LOG_WARN("==============================================================[Thread-2] message %d", i);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });

    t1.join();
    t2.join();

    // 4. 关闭日志
    Logger::Instance()->Shutdown();
    std::cout << "日志测试完成!" << std::endl;
    return 0;
}
