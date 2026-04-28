/*
 * 局域网多人即时通讯系统 - 日志系统
 * 功能：提供多线程安全的日志记录功能，支持控制台输出和文件输出
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef LOGGER_H
#define LOGGER_H

#include "thread_safe_utils.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <mutex>
#include <memory>
#include <filesystem>

// ==================== 日志级别枚举 ====================
enum class LogLevel : int {
    DEBUG = 0,    // 调试信息
    INFO = 1,     // 一般信息
    WARNING = 2,  // 警告
    ERROR = 3,    // 错误
    FATAL = 4     // 致命错误
};

// ==================== 日志输出目标 ====================
enum class LogTarget : int {
    CONSOLE = 1,      // 仅控制台
    FILE = 2,          // 仅文件
    BOTH = 3           // 控制台和文件
};

// ==================== 日志格式化器 ====================

class LogFormatter {
public:
    // 格式化日志消息
    static std::string format(
        LogLevel level,
        const std::string& message,
        const std::string& file = "",
        int line = 0,
        const std::string& function = ""
    ) {
        std::ostringstream oss;
        
        // 获取当前时间
        auto now = std::chrono::system_clock::now();
        auto now_time_t = std::chrono::system_clock::to_time_t(now);
        auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()
        ) % 1000;
        
        // 格式化时间
        std::tm tm_buf;
        localtime_s(&tm_buf, &now_time_t);
        oss << "[" << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S");
        oss << "." << std::setfill('0') << std::setw(3) << now_ms.count() << "]";
        
        // 日志级别
        oss << "[" << levelToString(level) << "]";
        
        // 文件信息（如果提供）
        if (!file.empty()) {
            std::filesystem::path filePath(file);
            oss << "[" << filePath.filename().string();
            if (line > 0) {
                oss << ":" << line;
            }
            if (!function.empty()) {
                oss << "::" << function;
            }
            oss << "]";
        }
        
        // 消息内容
        oss << " " << message;
        
        return oss.str();
    }
    
    // 日志级别转字符串
    static std::string levelToString(LogLevel level) {
        switch (level) {
            case LogLevel::DEBUG:   return "DEBUG";
            case LogLevel::INFO:    return "INFO";
            case LogLevel::WARNING: return "WARN";
            case LogLevel::ERROR:   return "ERROR";
            case LogLevel::FATAL:   return "FATAL";
            default:                return "UNKNOWN";
        }
    }
    
    // 字符串转日志级别
    static LogLevel stringToLevel(const std::string& str) {
        if (str == "DEBUG")   return LogLevel::DEBUG;
        if (str == "INFO")    return LogLevel::INFO;
        if (str == "WARN" || str == "WARNING") return LogLevel::WARNING;
        if (str == "ERROR")   return LogLevel::ERROR;
        if (str == "FATAL")   return LogLevel::FATAL;
        return LogLevel::INFO;
    }
};

// ==================== 日志系统核心类 ====================

class Logger : public Singleton<Logger> {
    friend class Singleton<Logger>;

private:
    std::mutex m_mutex;
    std::ofstream m_fileStream;
    LogLevel m_minLevel;
    LogTarget m_target;
    std::string m_logDirectory;
    std::string m_currentLogFile;
    size_t m_maxFileSize;  // 单个日志文件最大大小（字节）
    size_t m_maxFileCount; // 最大日志文件数量
    bool m_initialized;

    // 私有构造函数（单例模式）
    Logger() : 
        m_minLevel(LogLevel::DEBUG),
        m_target(LogTarget::CONSOLE),
        m_maxFileSize(10 * 1024 * 1024), // 10MB
        m_maxFileCount(5),
        m_initialized(false) {}

    // 获取日志文件名（按日期）
    std::string generateLogFileName() {
        auto now = std::chrono::system_clock::now();
        auto now_time_t = std::chrono::system_clock::to_time_t(now);
        
        std::tm tm_buf;
        localtime_s(&tm_buf, &now_time_t);
        
        std::ostringstream oss;
        oss << "imserver_" 
            << std::put_time(&tm_buf, "%Y%m%d") 
            << ".log";
        
        return oss.str();
    }
    
    // 检查并滚动日志文件
    void checkAndRotateLogFile() {
        if (!m_fileStream.is_open()) return;
        
        // 获取当前文件大小
        m_fileStream.seekp(0, std::ios::end);
        size_t fileSize = static_cast<size_t>(m_fileStream.tellp());
        
        if (fileSize >= m_maxFileSize) {
            rotateLogFiles();
        }
    }
    
    // 滚动日志文件
    void rotateLogFiles() {
        m_fileStream.close();
        
        // 删除最旧的日志文件
        for (int i = static_cast<int>(m_maxFileCount) - 1; i >= 1; --i) {
            std::string oldFile = m_logDirectory + "/" + 
                "imserver_" + std::to_string(i) + ".log";
            std::string newFile = m_logDirectory + "/" + 
                "imserver_" + std::to_string(i + 1) + ".log";
            
            if (std::filesystem::exists(oldFile)) {
                if (i == static_cast<int>(m_maxFileCount) - 1) {
                    std::filesystem::remove(oldFile);
                } else {
                    std::filesystem::rename(oldFile, newFile);
                }
            }
        }
        
        // 重命名当前日志文件
        std::string currentFile = m_logDirectory + "/" + generateLogFileName();
        std::string rotatedFile = m_logDirectory + "/imserver_1.log";
        if (std::filesystem::exists(currentFile)) {
            std::filesystem::rename(currentFile, rotatedFile);
        }
        
        // 打开新的日志文件
        openLogFile();
    }
    
    // 打开日志文件
    void openLogFile() {
        if (!std::filesystem::exists(m_logDirectory)) {
            std::filesystem::create_directories(m_logDirectory);
        }
        
        m_currentLogFile = m_logDirectory + "/" + generateLogFileName();
        m_fileStream.open(m_currentLogFile, std::ios::app | std::ios::out);
    }

public:
    ~Logger() {
        if (m_fileStream.is_open()) {
            m_fileStream.close();
        }
    }
    
    // 初始化日志系统
    void init(
        LogLevel minLevel = LogLevel::DEBUG,
        LogTarget target = LogTarget::CONSOLE,
        const std::string& logDirectory = "./logs",
        size_t maxFileSize = 10 * 1024 * 1024,
        size_t maxFileCount = 5
    ) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        m_minLevel = minLevel;
        m_target = target;
        m_logDirectory = logDirectory;
        m_maxFileSize = maxFileSize;
        m_maxFileCount = maxFileCount;
        
        // 如果需要输出到文件，打开文件
        if (target == LogTarget::FILE || target == LogTarget::BOTH) {
            openLogFile();
        }
        
        m_initialized = true;
    }
    
    // 记录日志
    void log(
        LogLevel level,
        const std::string& message,
        const std::string& file = "",
        int line = 0,
        const std::string& function = ""
    ) {
        // 检查日志级别
        if (level < m_minLevel) return;
        
        std::lock_guard<std::mutex> lock(m_mutex);
        
        // 格式化消息
        std::string formattedMessage = LogFormatter::format(
            level, message, file, line, function
        );
        
        // 输出到控制台
        if (m_target == LogTarget::CONSOLE || m_target == LogTarget::BOTH) {
            // 根据日志级别选择输出流
            if (level >= LogLevel::ERROR) {
                std::cerr << formattedMessage << std::endl;
            } else {
                std::cout << formattedMessage << std::endl;
            }
        }
        
        // 输出到文件
        if ((m_target == LogTarget::FILE || m_target == LogTarget::BOTH) 
            && m_fileStream.is_open()) {
            checkAndRotateLogFile();
            m_fileStream << formattedMessage << std::endl;
            m_fileStream.flush();
        }
    }
    
    // 设置日志级别
    void setMinLevel(LogLevel level) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_minLevel = level;
    }
    
    // 获取当前日志级别
    LogLevel getMinLevel() const {
        return m_minLevel;
    }
    
    // 设置输出目标
    void setTarget(LogTarget target) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        // 如果之前不需要文件输出，现在需要，打开文件
        if ((target == LogTarget::FILE || target == LogTarget::BOTH) &&
            (m_target == LogTarget::CONSOLE)) {
            openLogFile();
        }
        // 如果之前需要文件输出，现在不需要，关闭文件
        else if (target == LogTarget::CONSOLE && 
                 (m_target == LogTarget::FILE || m_target == LogTarget::BOTH)) {
            if (m_fileStream.is_open()) {
                m_fileStream.close();
            }
        }
        
        m_target = target;
    }
};

// ==================== 便捷日志宏定义 ====================

// 基础日志宏
#define LOG(level, message) \
    Logger::getInstance().log(level, message, __FILE__, __LINE__, __FUNCTION__)

// 便捷宏
#define LOG_DEBUG(message)   LOG(LogLevel::DEBUG, message)
#define LOG_INFO(message)    LOG(LogLevel::INFO, message)
#define LOG_WARN(message)    LOG(LogLevel::WARNING, message)
#define LOG_ERROR(message)   LOG(LogLevel::ERROR, message)
#define LOG_FATAL(message)   LOG(LogLevel::FATAL, message)

// 带格式化的日志宏
#define LOG_DEBUG_F(format, ...) \
    do { \
        char buf[1024]; \
        snprintf(buf, sizeof(buf), format, ##__VA_ARGS__); \
        LOG_DEBUG(buf); \
    } while(0)

#define LOG_INFO_F(format, ...) \
    do { \
        char buf[1024]; \
        snprintf(buf, sizeof(buf), format, ##__VA_ARGS__); \
        LOG_INFO(buf); \
    } while(0)

#define LOG_WARN_F(format, ...) \
    do { \
        char buf[1024]; \
        snprintf(buf, sizeof(buf), format, ##__VA_ARGS__); \
        LOG_WARN(buf); \
    } while(0)

#define LOG_ERROR_F(format, ...) \
    do { \
        char buf[1024]; \
        snprintf(buf, sizeof(buf), format, ##__VA_ARGS__); \
        LOG_ERROR(buf); \
    } while(0)

#endif // LOGGER_H
