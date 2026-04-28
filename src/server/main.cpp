/*
 * 局域网多人即时通讯系统 - 服务端主程序
 * 功能：启动服务端，监听客户端连接，整合所有组件
 * 作者：课程作业项目
 * 日期：2024
 */

#include <iostream>
#include <string>
#include <memory>
#include <thread>
#include <chrono>
#include <csignal>

#include "socket_wrapper.h"
#include "connection_manager.h"
#include "database_manager.h"
#include "message_handler.h"
#include "../common/logger.h"
#include "../common/protocol.h"

// 全局变量，用于信号处理
std::atomic<bool> g_running(true);
std::shared_ptr<ConnectionManager> g_connectionManager;
std::shared_ptr<DatabaseManager> g_databaseManager;

// 信号处理函数
void signalHandler(int signal) {
    if (signal == SIGINT || signal == SIGTERM) {
        LOG_INFO("Received shutdown signal, stopping server...");
        g_running = false;
    }
}

// 配置结构体
struct ServerConfig {
    uint16_t port;
    std::string bindIp;
    std::string dbPath;
    std::string logPath;
    LogLevel minLogLevel;
    int maxConnections;
};

// 默认配置
ServerConfig getDefaultConfig() {
    ServerConfig config;
    config.port = DEFAULT_PORT;
    config.bindIp = "0.0.0.0";
    config.dbPath = "./im_server.db";
    config.logPath = "./logs";
    config.minLogLevel = LogLevel::DEBUG;
    config.maxConnections = 1000;
    return config;
}

// 打印使用说明
void printUsage() {
    std::cout << "局域网多人即时通讯系统 - 服务端" << std::endl;
    std::cout << "使用方法: im_server [选项]" << std::endl;
    std::cout << std::endl;
    std::cout << "选项:" << std::endl;
    std::cout << "  -p <端口>        监听端口 (默认: 8888)" << std::endl;
    std::cout << "  -b <IP>          绑定IP地址 (默认: 0.0.0.0)" << std::endl;
    std::cout << "  -d <数据库路径>   数据库文件路径 (默认: ./im_server.db)" << std::endl;
    std::cout << "  -l <日志路径>     日志目录路径 (默认: ./logs)" << std::endl;
    std::cout << "  -v <日志级别>     日志级别 (DEBUG/INFO/WARN/ERROR/FATAL, 默认: DEBUG)" << std::endl;
    std::cout << "  -h               显示帮助信息" << std::endl;
    std::cout << std::endl;
    std::cout << "示例:" << std::endl;
    std::cout << "  im_server -p 8888 -b 127.0.0.1" << std::endl;
    std::cout << "  im_server -p 9000 -v INFO" << std::endl;
    std::cout << std::endl;
    std::cout << "默认管理员账户: admin / 123456" << std::endl;
}

// 解析命令行参数
ServerConfig parseArgs(int argc, char* argv[]) {
    ServerConfig config = getDefaultConfig();
    
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        
        if (arg == "-h" || arg == "--help") {
            printUsage();
            exit(0);
        }
        else if (arg == "-p" && i + 1 < argc) {
            config.port = static_cast<uint16_t>(std::stoi(argv[++i]));
        }
        else if (arg == "-b" && i + 1 < argc) {
            config.bindIp = argv[++i];
        }
        else if (arg == "-d" && i + 1 < argc) {
            config.dbPath = argv[++i];
        }
        else if (arg == "-l" && i + 1 < argc) {
            config.logPath = argv[++i];
        }
        else if (arg == "-v" && i + 1 < argc) {
            std::string levelStr = argv[++i];
            config.minLogLevel = LogFormatter::stringToLevel(levelStr);
        }
    }
    
    return config;
}

int main(int argc, char* argv[]) {
    // 解析命令行参数
    ServerConfig config = parseArgs(argc, argv);
    
    // 初始化Winsock
    try {
        WinsockInitializer winsockInit;
    }
    catch (const std::exception& e) {
        std::cerr << "Failed to initialize Winsock: " << e.what() << std::endl;
        return 1;
    }
    
    // 初始化日志系统
    Logger::getInstance().init(
        config.minLogLevel,
        LogTarget::BOTH,
        config.logPath
    );
    
    LOG_INFO("========================================");
    LOG_INFO("局域网多人即时通讯系统 - 服务端启动");
    LOG_INFO("========================================");
    LOG_INFO_F("监听端口: %d", config.port);
    LOG_INFO_F("绑定地址: %s", config.bindIp.c_str());
    LOG_INFO_F("数据库路径: %s", config.dbPath.c_str());
    LOG_INFO_F("日志级别: %s", LogFormatter::levelToString(config.minLogLevel).c_str());
    
    // 注册信号处理
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    // 初始化数据库
    g_databaseManager = std::make_shared<DatabaseManager>();
    if (!g_databaseManager->open(config.dbPath)) {
        LOG_ERROR("Failed to open database");
        return 1;
    }
    LOG_INFO("Database initialized successfully");
    
    // 初始化连接管理器
    g_connectionManager = std::make_shared<ConnectionManager>();
    g_connectionManager->start();
    LOG_INFO("Connection manager started");
    
    // 创建消息处理器
    auto messageHandler = std::make_shared<MessageHandler>(
        g_connectionManager, g_databaseManager);
    
    // 创建监听Socket
    Socket serverSocket;
    if (!serverSocket.create()) {
        LOG_ERROR_F("Failed to create server socket: %s", Socket::getLastError().c_str());
        return 1;
    }
    
    // 绑定地址和端口
    if (!serverSocket.bind(config.bindIp, config.port)) {
        LOG_ERROR_F("Failed to bind socket: %s", Socket::getLastError().c_str());
        return 1;
    }
    
    // 开始监听
    if (!serverSocket.listen()) {
        LOG_ERROR_F("Failed to listen: %s", Socket::getLastError().c_str());
        return 1;
    }
    
    // 设置非阻塞模式
    serverSocket.setNonBlocking(true);
    
    LOG_INFO_F("Server listening on %s:%d", config.bindIp.c_str(), config.port);
    LOG_INFO("Press Ctrl+C to stop the server");
    
    // 主循环：接受连接
    while (g_running) {
        // 使用select等待连接
        Selector selector;
        selector.addForRead(serverSocket);
        
        // 超时1秒，允许检查g_running标志
        int ready = selector.select(1000);
        
        if (ready == SOCKET_ERROR) {
            LOG_ERROR_F("Select error: %s", Socket::getLastError().c_str());
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        
        if (ready == 0) {
            // 超时，继续循环
            continue;
        }
        
        // 有新连接
        if (selector.isReadable(serverSocket)) {
            auto clientSocket = serverSocket.accept();
            
            if (clientSocket) {
                LOG_INFO_F("New connection from %s:%d",
                          clientSocket->getRemoteIp().c_str(),
                          clientSocket->getRemotePort());
                
                // 创建会话
                auto session = g_connectionManager->createSession(std::move(clientSocket));
                
                // 启动会话，传入消息处理回调
                session->start([messageHandler](
                    std::shared_ptr<ConnectionSession> s, 
                    MessageType type, 
                    const json& body
                ) {
                    messageHandler->handleMessage(s, type, body);
                });
            }
        }
        
        // 打印统计信息（每30秒一次）
        static auto lastStatsTime = std::chrono::steady_clock::now();
        auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::seconds>(now - lastStatsTime).count() >= 30) {
            LOG_INFO_F("Stats - Sessions: %zu, Online users: %zu",
                      g_connectionManager->getSessionCount(),
                      g_connectionManager->getOnlineUserCount());
            lastStatsTime = now;
        }
    }
    
    // 关闭服务
    LOG_INFO("Shutting down server...");
    
    // 停止连接管理器
    if (g_connectionManager) {
        g_connectionManager->stop();
    }
    
    // 关闭数据库
    if (g_databaseManager) {
        g_databaseManager->close();
    }
    
    LOG_INFO("Server stopped");
    LOG_INFO("========================================");
    
    return 0;
}
