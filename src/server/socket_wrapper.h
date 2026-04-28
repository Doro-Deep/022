/*
 * 局域网多人即时通讯系统 - Socket 封装类
 * 功能：封装 Windows Socket API，提供面向对象的网络编程接口
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef SOCKET_WRAPPER_H
#define SOCKET_WRAPPER_H

#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <memory>

#pragma comment(lib, "ws2_32.lib")

// ==================== Socket 初始化/清理类 ====================
// 使用 RAII 模式管理 Winsock 的初始化和清理

class WinsockInitializer {
private:
    static std::atomic<int> s_initCount;
    WSADATA m_wsaData;
    bool m_initialized;

public:
    WinsockInitializer() : m_initialized(false) {
        if (s_initCount++ == 0) {
            int result = WSAStartup(MAKEWORD(2, 2), &m_wsaData);
            if (result != 0) {
                throw std::runtime_error("WSAStartup failed: " + std::to_string(result));
            }
            m_initialized = true;
        }
    }
    
    ~WinsockInitializer() {
        if (m_initialized && --s_initCount == 0) {
            WSACleanup();
        }
    }
    
    // 禁止拷贝
    WinsockInitializer(const WinsockInitializer&) = delete;
    WinsockInitializer& operator=(const WinsockInitializer&) = delete;
};

// 静态成员初始化
std::atomic<int> WinsockInitializer::s_initCount(0);

// ==================== Socket 封装类 ====================

class Socket {
protected:
    SOCKET m_socket;
    std::string m_remoteIp;
    uint16_t m_remotePort;
    bool m_isConnected;
    int m_timeoutMs;

public:
    // 构造函数
    Socket() : 
        m_socket(INVALID_SOCKET), 
        m_remotePort(0), 
        m_isConnected(false),
        m_timeoutMs(0) {}
    
    // 析构函数
    virtual ~Socket() {
        close();
    }
    
    // 禁止拷贝
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    
    // 允许移动
    Socket(Socket&& other) noexcept : 
        m_socket(other.m_socket),
        m_remoteIp(std::move(other.m_remoteIp)),
        m_remotePort(other.m_remotePort),
        m_isConnected(other.m_isConnected),
        m_timeoutMs(other.m_timeoutMs) {
        other.m_socket = INVALID_SOCKET;
        other.m_isConnected = false;
    }
    
    Socket& operator=(Socket&& other) noexcept {
        if (this != &other) {
            close();
            m_socket = other.m_socket;
            m_remoteIp = std::move(other.m_remoteIp);
            m_remotePort = other.m_remotePort;
            m_isConnected = other.m_isConnected;
            m_timeoutMs = other.m_timeoutMs;
            other.m_socket = INVALID_SOCKET;
            other.m_isConnected = false;
        }
        return *this;
    }
    
    // 创建 TCP Socket
    bool create() {
        if (m_socket != INVALID_SOCKET) {
            return true;
        }
        
        m_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (m_socket == INVALID_SOCKET) {
            return false;
        }
        
        // 设置地址复用
        int optval = 1;
        setsockopt(m_socket, SOL_SOCKET, SO_REUSEADDR, 
                   (const char*)&optval, sizeof(optval));
        
        return true;
    }
    
    // 绑定地址和端口（服务端使用）
    bool bind(const std::string& ip, uint16_t port) {
        if (m_socket == INVALID_SOCKET) {
            if (!create()) return false;
        }
        
        sockaddr_in addr;
        std::memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        
        if (ip.empty() || ip == "0.0.0.0") {
            addr.sin_addr.s_addr = INADDR_ANY;
        } else {
            if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) <= 0) {
                return false;
            }
        }
        
        if (::bind(m_socket, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
            return false;
        }
        
        return true;
    }
    
    // 开始监听（服务端使用）
    bool listen(int backlog = SOMAXCONN) {
        if (::listen(m_socket, backlog) == SOCKET_ERROR) {
            return false;
        }
        return true;
    }
    
    // 接受连接（服务端使用）
    std::unique_ptr<Socket> accept() {
        sockaddr_in clientAddr;
        int addrLen = sizeof(clientAddr);
        
        SOCKET clientSocket = ::accept(m_socket, (sockaddr*)&clientAddr, &addrLen);
        if (clientSocket == INVALID_SOCKET) {
            return nullptr;
        }
        
        auto client = std::make_unique<Socket>();
        client->m_socket = clientSocket;
        client->m_isConnected = true;
        
        // 获取客户端IP和端口
        char ipBuffer[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &clientAddr.sin_addr, ipBuffer, sizeof(ipBuffer));
        client->m_remoteIp = ipBuffer;
        client->m_remotePort = ntohs(clientAddr.sin_port);
        
        return client;
    }
    
    // 连接到服务端（客户端使用）
    bool connect(const std::string& ip, uint16_t port) {
        if (m_socket == INVALID_SOCKET) {
            if (!create()) return false;
        }
        
        sockaddr_in addr;
        std::memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        
        if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) <= 0) {
            return false;
        }
        
        if (::connect(m_socket, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
            return false;
        }
        
        m_isConnected = true;
        m_remoteIp = ip;
        m_remotePort = port;
        
        return true;
    }
    
    // 发送数据
    int send(const std::vector<uint8_t>& data) {
        if (!m_isConnected || m_socket == INVALID_SOCKET) {
            return SOCKET_ERROR;
        }
        
        int totalSent = 0;
        int remaining = static_cast<int>(data.size());
        const uint8_t* ptr = data.data();
        
        while (remaining > 0) {
            int sent = ::send(m_socket, (const char*)ptr, remaining, 0);
            if (sent == SOCKET_ERROR) {
                int error = WSAGetLastError();
                if (error == WSAEWOULDBLOCK || error == WSAEINTR) {
                    continue;
                }
                return SOCKET_ERROR;
            }
            
            if (sent == 0) {
                break;
            }
            
            totalSent += sent;
            remaining -= sent;
            ptr += sent;
        }
        
        return totalSent;
    }
    
    // 接收数据
    int recv(std::vector<uint8_t>& buffer, int maxLength = 4096) {
        if (!m_isConnected || m_socket == INVALID_SOCKET) {
            return SOCKET_ERROR;
        }
        
        buffer.resize(maxLength);
        
        int received = ::recv(m_socket, (char*)buffer.data(), maxLength, 0);
        
        if (received == SOCKET_ERROR) {
            int error = WSAGetLastError();
            if (error == WSAEWOULDBLOCK) {
                buffer.clear();
                return 0;
            }
            return SOCKET_ERROR;
        }
        
        if (received == 0) {
            // 连接关闭
            m_isConnected = false;
            buffer.clear();
            return 0;
        }
        
        buffer.resize(received);
        return received;
    }
    
    // 接收指定长度的数据
    int recvAll(std::vector<uint8_t>& buffer, size_t length) {
        buffer.resize(length);
        size_t totalReceived = 0;
        
        while (totalReceived < length) {
            std::vector<uint8_t> chunk;
            int received = recv(chunk, static_cast<int>(length - totalReceived));
            
            if (received == SOCKET_ERROR) {
                return SOCKET_ERROR;
            }
            
            if (received == 0) {
                // 连接关闭
                return static_cast<int>(totalReceived);
            }
            
            std::memcpy(buffer.data() + totalReceived, chunk.data(), received);
            totalReceived += received;
        }
        
        return static_cast<int>(totalReceived);
    }
    
    // 设置超时时间（毫秒）
    bool setTimeout(int timeoutMs) {
        m_timeoutMs = timeoutMs;
        
        DWORD timeout = static_cast<DWORD>(timeoutMs);
        int result = setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, 
                                 (const char*)&timeout, sizeof(timeout));
        if (result == SOCKET_ERROR) {
            return false;
        }
        
        result = setsockopt(m_socket, SOL_SOCKET, SO_SNDTIMEO, 
                            (const char*)&timeout, sizeof(timeout));
        return result != SOCKET_ERROR;
    }
    
    // 设置非阻塞模式
    bool setNonBlocking(bool nonBlocking) {
        u_long mode = nonBlocking ? 1 : 0;
        return ioctlsocket(m_socket, FIONBIO, &mode) != SOCKET_ERROR;
    }
    
    // 关闭连接
    void close() {
        if (m_socket != INVALID_SOCKET) {
            closesocket(m_socket);
            m_socket = INVALID_SOCKET;
        }
        m_isConnected = false;
    }
    
    // 检查是否连接
    bool isConnected() const {
        return m_isConnected && m_socket != INVALID_SOCKET;
    }
    
    // 获取远程IP
    std::string getRemoteIp() const {
        return m_remoteIp;
    }
    
    // 获取远程端口
    uint16_t getRemotePort() const {
        return m_remotePort;
    }
    
    // 获取原生Socket（慎用）
    SOCKET getNativeSocket() const {
        return m_socket;
    }
    
    // 获取错误信息
    static std::string getLastError() {
        int error = WSAGetLastError();
        char* msg = nullptr;
        
        FormatMessageA(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr,
            error,
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            (LPSTR)&msg,
            0,
            nullptr
        );
        
        std::string result;
        if (msg) {
            result = msg;
            LocalFree(msg);
        } else {
            result = "Error code: " + std::to_string(error);
        }
        
        return result;
    }
};

// ==================== select 封装类 ====================
// 用于同时监控多个Socket

class Selector {
private:
    fd_set m_readSet;
    fd_set m_writeSet;
    fd_set m_exceptSet;
    timeval m_timeout;

public:
    Selector() {
        FD_ZERO(&m_readSet);
        FD_ZERO(&m_writeSet);
        FD_ZERO(&m_exceptSet);
        std::memset(&m_timeout, 0, sizeof(m_timeout));
    }
    
    // 添加Socket到读集合
    void addForRead(const Socket& socket) {
        FD_SET(socket.getNativeSocket(), &m_readSet);
    }
    
    // 添加Socket到写集合
    void addForWrite(const Socket& socket) {
        FD_SET(socket.getNativeSocket(), &m_writeSet);
    }
    
    // 添加Socket到异常集合
    void addForException(const Socket& socket) {
        FD_SET(socket.getNativeSocket(), &m_exceptSet);
    }
    
    // 检查Socket是否在读集合中
    bool isReadable(const Socket& socket) const {
        return FD_ISSET(socket.getNativeSocket(), &m_readSet) != 0;
    }
    
    // 检查Socket是否在写集合中
    bool isWritable(const Socket& socket) const {
        return FD_ISSET(socket.getNativeSocket(), &m_writeSet) != 0;
    }
    
    // 设置超时时间（毫秒）
    void setTimeout(int timeoutMs) {
        if (timeoutMs < 0) {
            m_timeout.tv_sec = 0;
            m_timeout.tv_usec = 0;
        } else {
            m_timeout.tv_sec = timeoutMs / 1000;
            m_timeout.tv_usec = (timeoutMs % 1000) * 1000;
        }
    }
    
    // 执行select
    int select(int timeoutMs = -1) {
        setTimeout(timeoutMs);
        
        timeval* timeoutPtr = nullptr;
        if (timeoutMs >= 0) {
            timeoutPtr = &m_timeout;
        }
        
        return ::select(0, &m_readSet, &m_writeSet, &m_exceptSet, timeoutPtr);
    }
    
    // 清空所有集合
    void clear() {
        FD_ZERO(&m_readSet);
        FD_ZERO(&m_writeSet);
        FD_ZERO(&m_exceptSet);
    }
};

#endif // SOCKET_WRAPPER_H
