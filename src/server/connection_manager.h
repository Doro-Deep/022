/*
 * 局域网多人即时通讯系统 - 连接管理器
 * 功能：管理所有客户端连接，提供线程安全的连接访问和消息分发
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef CONNECTION_MANAGER_H
#define CONNECTION_MANAGER_H

#include "socket_wrapper.h"
#include "../common/thread_safe_utils.h"
#include "../common/protocol.h"
#include "../common/message_serializer.h"
#include "../common/logger.h"
#include <memory>
#include <unordered_map>
#include <mutex>
#include <shared_mutex>
#include <atomic>
#include <thread>
#include <chrono>

// ==================== 连接会话类 ====================
// 代表一个客户端连接

class ConnectionSession : public std::enable_shared_from_this<ConnectionSession> {
public:
    using SessionCallback = std::function<void(std::shared_ptr<ConnectionSession>, MessageType, const json&)>;
    
private:
    std::unique_ptr<Socket> m_socket;               // Socket 封装
    uint64_t m_sessionId;                            // 会话ID
    uint64_t m_userId;                               // 关联的用户ID（登录后设置）
    std::string m_username;                          // 用户名（登录后设置）
    std::atomic<bool> m_running;                     // 是否运行中
    std::thread m_receiveThread;                     // 接收线程
    std::vector<uint8_t> m_receiveBuffer;           // 接收缓冲区
    SessionCallback m_messageCallback;               // 消息回调
    uint64_t m_lastHeartbeatTime;                    // 最后心跳时间
    std::mutex m_sendMutex;                          // 发送互斥锁

public:
    ConnectionSession(std::unique_ptr<Socket> socket, uint64_t sessionId)
        : m_socket(std::move(socket)),
          m_sessionId(sessionId),
          m_userId(0),
          m_running(false),
          m_lastHeartbeatTime(0) {}
    
    ~ConnectionSession() {
        stop();
    }
    
    // 启动会话
    void start(SessionCallback callback) {
        m_messageCallback = callback;
        m_running = true;
        m_lastHeartbeatTime = getCurrentTimestamp();
        
        // 启动接收线程
        m_receiveThread = std::thread(&ConnectionSession::receiveLoop, this);
        
        LOG_INFO_F("Session %llu started, client: %s:%d",
                  m_sessionId,
                  m_socket->getRemoteIp().c_str(),
                  m_socket->getRemotePort());
    }
    
    // 停止会话
    void stop() {
        if (!m_running.exchange(false)) return;
        
        // 关闭Socket
        if (m_socket) {
            m_socket->close();
        }
        
        // 等待接收线程结束
        if (m_receiveThread.joinable()) {
            m_receiveThread.join();
        }
        
        LOG_INFO_F("Session %llu stopped", m_sessionId);
    }
    
    // 发送消息
    bool sendMessage(const std::vector<uint8_t>& message) {
        std::lock_guard<std::mutex> lock(m_sendMutex);
        
        if (!m_socket || !m_socket->isConnected()) {
            return false;
        }
        
        int sent = m_socket->send(message);
        return sent > 0;
    }
    
    // 发送响应消息
    bool sendResponse(MessageType requestType, ResponseCode code, 
                       const std::string& message = "",
                       const json& data = json::object()) {
        auto response = MessageSerializer::createResponse(requestType, code, message, data);
        return sendMessage(response);
    }
    
    // 发送心跳响应
    void sendHeartbeatAck() {
        auto msg = MessageSerializer::createMessage(MessageType::MSG_HEARTBEAT_ACK, json{});
        sendMessage(msg);
        updateHeartbeat();
    }
    
    // 更新心跳时间
    void updateHeartbeat() {
        m_lastHeartbeatTime = getCurrentTimestamp();
    }
    
    // 检查是否超时
    bool isTimeout(uint64_t timeoutMs = 30000) const {
        uint64_t current = getCurrentTimestamp();
        return (current - m_lastHeartbeatTime) > timeoutMs;
    }
    
    // 获取会话ID
    uint64_t getSessionId() const { return m_sessionId; }
    
    // 获取用户ID
    uint64_t getUserId() const { return m_userId; }
    
    // 设置用户ID
    void setUserId(uint64_t userId) { m_userId = userId; }
    
    // 获取用户名
    std::string getUsername() const { return m_username; }
    
    // 设置用户名
    void setUsername(const std::string& username) { m_username = username; }
    
    // 获取客户端IP
    std::string getClientIp() const {
        return m_socket ? m_socket->getRemoteIp() : "";
    }
    
    // 获取客户端端口
    uint16_t getClientPort() const {
        return m_socket ? m_socket->getRemotePort() : 0;
    }
    
    // 检查是否已登录
    bool isLoggedIn() const {
        return m_userId > 0 && !m_username.empty();
    }
    
    // 检查是否运行中
    bool isRunning() const {
        return m_running;
    }

private:
    // 接收循环
    void receiveLoop() {
        LOG_DEBUG_F("Receive loop started for session %llu", m_sessionId);
        
        while (m_running) {
            try {
                // 检查是否有完整消息
                auto [complete, totalSize] = MessageParser::checkCompleteMessage(m_receiveBuffer);
                
                if (complete) {
                    // 提取完整消息
                    std::vector<uint8_t> messageData(
                        m_receiveBuffer.begin(),
                        m_receiveBuffer.begin() + totalSize
                    );
                    
                    // 从缓冲区移除已处理的数据
                    m_receiveBuffer.erase(
                        m_receiveBuffer.begin(),
                        m_receiveBuffer.begin() + totalSize
                    );
                    
                    // 解析消息
                    auto [success, type, body] = MessageParser::parseMessage(messageData);
                    
                    if (success) {
                        handleMessage(type, body);
                    } else {
                        LOG_WARN_F("Failed to parse message in session %llu", m_sessionId);
                    }
                } else {
                    // 接收更多数据
                    std::vector<uint8_t> chunk;
                    int received = m_socket->recv(chunk, 4096);
                    
                    if (received == SOCKET_ERROR) {
                        LOG_ERROR_F("Socket error in session %llu: %s",
                                   m_sessionId, Socket::getLastError().c_str());
                        break;
                    }
                    
                    if (received == 0) {
                        LOG_INFO_F("Client disconnected in session %llu", m_sessionId);
                        break;
                    }
                    
                    // 追加到缓冲区
                    m_receiveBuffer.insert(
                        m_receiveBuffer.end(),
                        chunk.begin(),
                        chunk.end()
                    );
                    
                    // 检查缓冲区大小，防止溢出
                    if (m_receiveBuffer.size() > MAX_MESSAGE_SIZE * 2) {
                        LOG_WARN_F("Receive buffer too large in session %llu, clearing", m_sessionId);
                        m_receiveBuffer.clear();
                    }
                }
            }
            catch (const std::exception& e) {
                LOG_ERROR_F("Exception in receive loop for session %llu: %s",
                           m_sessionId, e.what());
                break;
            }
        }
        
        m_running = false;
        LOG_DEBUG_F("Receive loop ended for session %llu", m_sessionId);
    }
    
    // 处理消息
    void handleMessage(MessageType type, const json& body) {
        // 更新心跳时间（任何消息都视为心跳）
        updateHeartbeat();
        
        // 处理心跳
        if (type == MessageType::MSG_HEARTBEAT) {
            sendHeartbeatAck();
            LOG_DEBUG_F("Heartbeat received from session %llu", m_sessionId);
            return;
        }
        
        // 调用回调处理其他消息
        if (m_messageCallback) {
            m_messageCallback(shared_from_this(), type, body);
        }
    }
};

// ==================== 连接管理器类 ====================
// 管理所有客户端连接

class ConnectionManager {
private:
    std::unordered_map<uint64_t, std::shared_ptr<ConnectionSession>> m_sessions;
    std::unordered_map<uint64_t, std::shared_ptr<ConnectionSession>> m_userSessionMap;
    mutable std::shared_mutex m_mutex;
    std::atomic<uint64_t> m_nextSessionId;
    std::thread m_cleanupThread;
    std::atomic<bool> m_running;

public:
    ConnectionManager() : m_nextSessionId(1), m_running(false) {}
    
    ~ConnectionManager() {
        stop();
    }
    
    // 启动管理器
    void start() {
        m_running = true;
        m_cleanupThread = std::thread(&ConnectionManager::cleanupLoop, this);
        LOG_INFO("Connection manager started");
    }
    
    // 停止管理器
    void stop() {
        if (!m_running.exchange(false)) return;
        
        // 停止所有会话
        {
            std::unique_lock<std::shared_mutex> lock(m_mutex);
            for (auto& [id, session] : m_sessions) {
                session->stop();
            }
            m_sessions.clear();
            m_userSessionMap.clear();
        }
        
        // 等待清理线程
        if (m_cleanupThread.joinable()) {
            m_cleanupThread.join();
        }
        
        LOG_INFO("Connection manager stopped");
    }
    
    // 创建新会话
    std::shared_ptr<ConnectionSession> createSession(std::unique_ptr<Socket> socket) {
        uint64_t sessionId = m_nextSessionId++;
        
        auto session = std::make_shared<ConnectionSession>(std::move(socket), sessionId);
        
        {
            std::unique_lock<std::shared_mutex> lock(m_mutex);
            m_sessions[sessionId] = session;
        }
        
        LOG_INFO_F("New session created: %llu, total sessions: %zu",
                  sessionId, m_sessions.size());
        
        return session;
    }
    
    // 移除会话
    void removeSession(uint64_t sessionId) {
        std::unique_lock<std::shared_mutex> lock(m_mutex);
        
        auto it = m_sessions.find(sessionId);
        if (it != m_sessions.end()) {
            // 如果已登录，从用户映射中移除
            uint64_t userId = it->second->getUserId();
            if (userId > 0) {
                m_userSessionMap.erase(userId);
            }
            
            m_sessions.erase(it);
            
            LOG_INFO_F("Session %llu removed, remaining: %zu",
                      sessionId, m_sessions.size());
        }
    }
    
    // 用户登录绑定
    void bindUserToSession(uint64_t sessionId, uint64_t userId, const std::string& username) {
        std::unique_lock<std::shared_mutex> lock(m_mutex);
        
        auto it = m_sessions.find(sessionId);
        if (it != m_sessions.end()) {
            it->second->setUserId(userId);
            it->second->setUsername(username);
            m_userSessionMap[userId] = it->second;
            
            LOG_INFO_F("User %llu (%s) bound to session %llu",
                      userId, username.c_str(), sessionId);
        }
    }
    
    // 用户登出解绑
    void unbindUserFromSession(uint64_t userId) {
        std::unique_lock<std::shared_mutex> lock(m_mutex);
        
        auto it = m_userSessionMap.find(userId);
        if (it != m_userSessionMap.end()) {
            it->second->setUserId(0);
            it->second->setUsername("");
            m_userSessionMap.erase(it);
            
            LOG_INFO_F("User %llu unbound from session", userId);
        }
    }
    
    // 根据会话ID获取会话
    std::shared_ptr<ConnectionSession> getSession(uint64_t sessionId) const {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        
        auto it = m_sessions.find(sessionId);
        if (it != m_sessions.end()) {
            return it->second;
        }
        return nullptr;
    }
    
    // 根据用户ID获取会话
    std::shared_ptr<ConnectionSession> getSessionByUserId(uint64_t userId) const {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        
        auto it = m_userSessionMap.find(userId);
        if (it != m_userSessionMap.end()) {
            return it->second;
        }
        return nullptr;
    }
    
    // 检查用户是否在线
    bool isUserOnline(uint64_t userId) const {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_userSessionMap.find(userId) != m_userSessionMap.end();
    }
    
    // 获取在线用户ID列表
    std::vector<uint64_t> getOnlineUserIds() const {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        
        std::vector<uint64_t> userIds;
        for (const auto& [userId, session] : m_userSessionMap) {
            userIds.push_back(userId);
        }
        return userIds;
    }
    
    // 获取在线会话列表
    std::vector<std::shared_ptr<ConnectionSession>> getOnlineSessions() const {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        
        std::vector<std::shared_ptr<ConnectionSession>> sessions;
        for (const auto& [userId, session] : m_userSessionMap) {
            sessions.push_back(session);
        }
        return sessions;
    }
    
    // 获取当前会话数
    size_t getSessionCount() const {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_sessions.size();
    }
    
    // 获取在线用户数
    size_t getOnlineUserCount() const {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_userSessionMap.size();
    }
    
    // 广播消息给所有在线用户
    void broadcastMessage(const std::vector<uint8_t>& message, 
                          uint64_t excludeUserId = 0) {
        std::vector<std::shared_ptr<ConnectionSession>> sessions;
        
        {
            std::shared_lock<std::shared_mutex> lock(m_mutex);
            for (const auto& [userId, session] : m_userSessionMap) {
                if (userId != excludeUserId) {
                    sessions.push_back(session);
                }
            }
        }
        
        // 在锁外发送消息，避免死锁
        for (const auto& session : sessions) {
            session->sendMessage(message);
        }
    }
    
    // 发送消息给指定用户
    bool sendMessageToUser(uint64_t userId, const std::vector<uint8_t>& message) {
        auto session = getSessionByUserId(userId);
        if (session && session->isRunning()) {
            return session->sendMessage(message);
        }
        return false;
    }

private:
    // 清理循环
    void cleanupLoop() {
        LOG_DEBUG("Cleanup thread started");
        
        while (m_running) {
            std::this_thread::sleep_for(std::chrono::seconds(5));
            
            if (!m_running) break;
            
            // 收集需要清理的会话
            std::vector<uint64_t> sessionsToRemove;
            
            {
                std::shared_lock<std::shared_mutex> lock(m_mutex);
                
                for (const auto& [sessionId, session] : m_sessions) {
                    // 检查是否超时（30秒无心跳）
                    if (session->isTimeout(30000)) {
                        sessionsToRemove.push_back(sessionId);
                        LOG_WARN_F("Session %llu timed out, marking for removal", sessionId);
                    }
                    // 检查是否已停止
                    else if (!session->isRunning()) {
                        sessionsToRemove.push_back(sessionId);
                    }
                }
            }
            
            // 移除超时会话
            for (uint64_t sessionId : sessionsToRemove) {
                auto session = getSession(sessionId);
                if (session) {
                    session->stop();
                }
                removeSession(sessionId);
            }
        }
        
        LOG_DEBUG("Cleanup thread stopped");
    }
};

#endif // CONNECTION_MANAGER_H
