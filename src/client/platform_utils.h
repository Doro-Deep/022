/*
 * 局域网多人即时通讯系统 - 跨平台工具类
 * 功能：提供跨平台的控制台输入、终端操作等功能
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef PLATFORM_UTILS_H
#define PLATFORM_UTILS_H

#include <string>
#include <iostream>
#include <limits>

// 跨平台头文件包含
#if defined(_WIN32) || defined(_WIN64)
    #include <conio.h>
    #include <windows.h>
#else
    #include <termios.h>
    #include <unistd.h>
    #include <sys/ioctl.h>
#endif

namespace PlatformUtils {

// ==================== 密码输入（跨平台实现） ====================

inline std::string readPassword() {
    std::string password;
    
#if defined(_WIN32) || defined(_WIN64)
    // Windows 实现
    char ch;
    while (true) {
        ch = _getch();
        if (ch == '\r') {  // 回车键
            std::cout << std::endl;
            break;
        }
        if (ch == '\b') {  // 退格键
            if (!password.empty()) {
                password.pop_back();
                std::cout << "\b \b";
            }
        } else if (ch >= 32 && ch <= 126) {  // 可打印字符
            password.push_back(ch);
            std::cout << '*';
        }
    }
#else
    // Linux/macOS 实现
    termios oldt, newt;
    
    // 获取当前终端设置
    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    
    // 关闭回显和规范模式
    newt.c_lflag &= ~(ECHO | ICANON);
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    
    char ch;
    while (true) {
        if (read(STDIN_FILENO, &ch, 1) <= 0) {
            break;
        }
        
        if (ch == '\n' || ch == '\r') {  // 回车键
            std::cout << std::endl;
            break;
        }
        if (ch == 127 || ch == '\b') {  // 退格键
            if (!password.empty()) {
                password.pop_back();
                std::cout << "\b \b";
            }
        } else if (ch >= 32 && ch <= 126) {  // 可打印字符
            password.push_back(ch);
            std::cout << '*';
        }
    }
    
    // 恢复终端设置
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
#endif
    
    return password;
}

// ==================== 控制台操作 ====================

// 清除输入缓冲区
inline void clearInputBuffer() {
    std::cin.clear();
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
}

// 读取整行输入
inline std::string readLine() {
    std::string line;
    std::getline(std::cin, line);
    return line;
}

// 安全读取字符串（带默认值）
inline std::string readString(const std::string& defaultValue = "") {
    std::string input;
    std::getline(std::cin, input);
    if (input.empty()) {
        return defaultValue;
    }
    return input;
}

// 安全读取整数（带默认值）
inline int readInt(int defaultValue = 0) {
    std::string input;
    std::getline(std::cin, input);
    
    if (input.empty()) {
        return defaultValue;
    }
    
    try {
        return std::stoi(input);
    } catch (...) {
        return defaultValue;
    }
}

// 安全读取无符号整数
inline uint64_t readUInt64(uint64_t defaultValue = 0) {
    std::string input;
    std::getline(std::cin, input);
    
    if (input.empty()) {
        return defaultValue;
    }
    
    try {
        return std::stoull(input);
    } catch (...) {
        return defaultValue;
    }
}

// ==================== 终端控制 ====================

// 获取终端宽度
inline int getTerminalWidth() {
#if defined(_WIN32) || defined(_WIN64)
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi);
    return csbi.srWindow.Right - csbi.srWindow.Left + 1;
#else
    struct winsize w;
    ioctl(STDOUT_FILENO, TIOCGWINSZ, &w);
    return w.ws_col;
#endif
}

// 获取终端高度
inline int getTerminalHeight() {
#if defined(_WIN32) || defined(_WIN64)
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi);
    return csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
#else
    struct winsize w;
    ioctl(STDOUT_FILENO, TIOCGWINSZ, &w);
    return w.ws_row;
#endif
}

// 清屏
inline void clearScreen() {
#if defined(_WIN32) || defined(_WIN64)
    system("cls");
#else
    std::cout << "\033[2J\033[H";
    std::cout.flush();
#endif
}

// 设置控制台编码为UTF-8（Windows专用）
inline void setUtf8Encoding() {
#if defined(_WIN32) || defined(_WIN64)
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
}

// ==================== 延时 ====================

inline void sleepMs(int milliseconds) {
#if defined(_WIN32) || defined(_WIN64)
    Sleep(milliseconds);
#else
    usleep(milliseconds * 1000);
#endif
}

} // namespace PlatformUtils

#endif // PLATFORM_UTILS_H
