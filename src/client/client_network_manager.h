/*
 * 局域网多人即时通讯系统 - 客户端网络管理器
 * 功能：管理客户端与服务端的网络连接，负责消息的发送和接收
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef CLIENT_NETWORK_MANAGER_H
#define CLIENT_NETWORK_MANAGER_H

#include "../common/socket_wrapper.h"
#include "../common/protocol.h"
#include "../common/message_serializer.h"
#include "../common/logger.h"
#include "../common/thread_safe_utils.h"
#include <memory>
#include <thread>
#include <functional>
#include <atomic>
#include <queue>
#include <mutex>

// 消息回调类型
using MessageCallback = std::function<void(MessageType, const json&)>;
using ConnectionCallback = std::function<void(bool, const std::string&)>;

class ClientNetworkManager {
private:
    std::unique_ptr<Socket> m_socket;
    std::thread m_receiveThread;
    std::thread m_heartbeatThread;
    std::atomic<bool> m_running;
    std::atomic<bool> m_connected;
    
    // 回调函数
    MessageCallback m_messageCallback;
    ConnectionCallback m_connectionCallback;
    
    // 接收缓冲区
    std::vector<uint8_t> m_receiveBuffer;
    std::mutex m_bufferMutex;
    
    // 发送队列
    ThreadSafeQueue<std::vector<uint8_t>> m_sendQueue;
    std::thread m_sendThread;
    
    // 服务器地址
    std::string m_serverIp;
    uint16_t m_serverPort;
    
    // 最后心跳时间
    uint64_t m_lastHeartbeatTime;

public:
    ClientNetworkManager() : 
        m_running(false),
        m_connected(false),
        m_serverPort(DEFAULT_PORT),
        m_lastHeartbeatTime(0) {}
    
    ~ClientNetworkManager() {
        disconnect();
    }
    
    // 设置消息回调
    void setMessageCallback(MessageCallback callback) {
        m_messageCallback = callback;
    }
    
    // 设置连接状态回调
    void setConnectionCallback(ConnectionCallback callback) {
        m_connectionCallback = callback;
    }
    
    // 连接到服务器
    bool connect(const std::string& ip, uint16_t port) {
        if (m_connected) {
            disconnect();
        }
        
        m_serverIp = ip;
        m_serverPort = port;
        
        // 创建Socket
        m_socket = std::make_unique<Socket>();
        if (!m_socket->create()) {
            LOG_ERROR_F("Failed to create socket: %s", Socket::getLastError().c_str());
            notifyConnection(false, "Failed to create socket");
            return false;
        }
        
        // 设置超时
        m_socket->setTimeout(5000);
        
        // 连接服务器
        if (!m_socket->connect(ip, port)) {
            LOG_ERROR_F("Failed to connect to %s:%d: %s",
                       ip.c_str(), port, Socket::getLastError().c_str());
            notifyConnection(false, "Failed to connect to server");
            return false;
        }
        
        // 设置为非阻塞模式
        m_socket->setNonBlocking(true);
        m_socket->setTimeout(0); // 清除超时设置
        
        m_connected = true;
        m_running = true;
        m_lastHeartbeatTime = getCurrentTimestamp();
        
        // 启动接收线程
        m_receiveThread = std::thread(&ClientNetworkManager::receiveLoop, this);
        
        // 启动发送线程
        m_sendThread = std::thread(&ClientNetworkManager::sendLoop, this);
        
        // 启动心跳线程
        m_heartbeatThread = std::thread(&ClientNetworkManager::heartbeatLoop, this);
        
        LOG_INFO_F("Connected to server %s:%d", ip.c_str(), port);
        notifyConnection(true, "Connected successfully");
        
        return true;
    }
    
    // 断开连接
    void disconnect() {
        if (!m_running.exchange(false)) {
            return;
        }
        
        m_connected = false;
        
        // 停止发送队列
        m_sendQueue.stop();
        
        // 关闭Socket
        if (m_socket) {
            m_socket->close();
        }
        
        // 等待线程结束
        if (m_receiveThread.joinable()) {
            m_receiveThread.join();
        }
        if (m_sendThread.joinable()) {
            m_sendThread.join();
        }
        if (m_heartbeatThread.joinable()) {
            m_heartbeatThread.join();
        }
        
        // 清空缓冲区
        {
            std::lock_guard<std::mutex> lock(m_bufferMutex);
            m_receiveBuffer.clear();
        }
        
        LOG_INFO("Disconnected from server");
        notifyConnection(false, "Disconnected");
    }
    
    // 检查是否已连接
    bool isConnected() const {
        return m_connected && m_running;
    }
    
    // 发送消息
    bool sendMessage(const std::vector<uint8_t>& message) {
        if (!isConnected()) {
            return false;
        }
        
        m_sendQueue.push(message);
        return true;
    }
    
    // 发送JSON消息
    bool sendJsonMessage(MessageType type, const json& body) {
        auto message = MessageSerializer::createMessage(type, body);
        return sendMessage(message);
    }

private:
    // 接收循环
    void receiveLoop() {
        LOG_DEBUG("Receive thread started");
        
        while (m_running) {
            if (!m_socket || !m_socket->isConnected()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            
            try {
                // 检查是否有完整消息
                {
                    std::lock_guard<std::mutex> lock(m_bufferMutex);
                    
                    auto [complete, totalSize] = MessageParser::checkCompleteMessage(m_receiveBuffer);
                    
                    if (complete) {
                        // 提取完整消息
                        std::vector<uint8_t> messageData(
                            m_receiveBuffer.begin(),
                            m_receiveBuffer.begin() + totalSize
                        );
                        
                        // 从缓冲区移除
                        m_receiveBuffer.erase(
                            m_receiveBuffer.begin(),
                            m_receiveBuffer.begin() + totalSize
                        );
                        
                        // 解析消息
                        auto [success, type, body] = MessageParser::parseMessage(messageData);
                        
                        if (success) {
                            // 处理心跳响应
                            if (type == MessageType::MSG_HEARTBEAT_ACK) {
                                m_lastHeartbeatTime = getCurrentTimestamp();
                                continue;
                            }
                            
                            // 调用回调
                            if (m_messageCallback) {
                                m_messageCallback(type, body);
                            }
                        }
                        
                        continue; // 继续处理下一条消息
                    }
                }
                
                // 接收更多数据
                std::vector<uint8_t> chunk;
                int received = m_socket->recv(chunk, 4096);
                
                if (received == SOCKET_ERROR) {
                    int error = WSAGetLastError();
                    if (error == WSAEWOULDBLOCK || error == WSAEINTR) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                        continue;
                    }
                    LOG_ERROR_F("Socket error in receive: %s", Socket::getLastError().c_str());
                    break;
                }
                
                if (received == 0) {
                    LOG_INFO("Server closed connection");
                    break;
                }
                
                // 追加到缓冲区
                {
                    std::lock_guard<std::mutex> lock(m_bufferMutex);
                    m_receiveBuffer.insert(
                        m_receiveBuffer.end(),
                        chunk.begin(),
                        chunk.end()
                    );
                    
                    // 防止缓冲区溢出
                    if (m_receiveBuffer.size() > MAX_MESSAGE_SIZE * 2) {
                        LOG_WARN("Receive buffer too large, clearing");
                        m_receiveBuffer.clear();
                    }
                }
            }
            catch (const std::exception& e) {
                LOG_ERROR_F("Exception in receive loop: %s", e.what());
                break;
            }
        }
        
        // 连接断开
        if (m_running) {
            LOG_INFO("Receive loop ended, disconnecting");
            disconnect();
        }
        
        LOG_DEBUG("Receive thread stopped");
    }
    
    // 发送循环
    void sendLoop() {
        LOG_DEBUG("Send thread started");
        
        while (m_running) {
            std::vector<uint8_t> message;
            
            // 从队列获取消息
            if (!m_sendQueue.waitAndPop(message, 100)) {
                continue;
            }
            
            if (!m_socket || !m_socket->isConnected()) {
                LOG_WARN("Socket not connected, cannot send message");
                continue;
            }
            
            // 发送消息
            int sent = m_socket->send(message);
            if (sent == SOCKET_ERROR) {
                LOG_ERROR_F("Failed to send message: %s", Socket::getLastError().c_str());
            }
        }
        
        LOG_DEBUG("Send thread stopped");
    }
    
    // 心跳循环
    void heartbeatLoop() {
        LOG_DEBUG("Heartbeat thread started");
        
        while (m_running) {
            std::this_thread::sleep_for(std::chrono::seconds(10));
            
            if (!m_running) break;
            
            // 发送心跳
            if (isConnected()) {
                auto heartbeatMsg = MessageSerializer::createMessage(
                    MessageType::MSG_HEARTBEAT, json{});
                sendMessage(heartbeatMsg);
                LOG_DEBUG("Heartbeat sent");
            }
            
            // 检查是否超时（30秒无响应）
            uint64_t now = getCurrentTimestamp();
            if (isConnected() && (now - m_lastHeartbeatTime) > 30000) {
                LOG_WARN("Heartbeat timeout, disconnecting");
                disconnect();
            }
        }
        
        LOG_DEBUG("Heartbeat thread stopped");
    }
    
    // 通知连接状态
    void notifyConnection(bool connected, const std::string& message) {
        if (m_connectionCallback) {
            m_connectionCallback(connected, message);
        }
    }
};

#endif // CLIENT_NETWORK_MANAGER_H
