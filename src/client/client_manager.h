/*
 * 局域网多人即时通讯系统 - 客户端核心管理器（重构版）
 * 功能：整合网络、消息、好友管理等所有客户端功能
 * 改进：使用条件变量替代轮询等待，代码结构更清晰
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef CLIENT_MANAGER_H
#define CLIENT_MANAGER_H

#include "client_network_manager.h"
#include "../common/protocol.h"
#include "../common/message_serializer.h"
#include "../common/thread_safe_utils.h"
#include "../common/logger.h"
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>
#include <functional>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <atomic>
#include <future>

// ==================== 事件回调类型定义 ====================

using ChatMessageCallback = std::function<void(const ChatMessage& message)>;
using FriendListCallback = std::function<void(const std::vector<FriendInfo>& friends)>;
using UserStatusCallback = std::function<void(uint64_t userId, const std::string& username, bool isOnline)>;

// ==================== 异步结果模板类 ====================

template<typename T>
class AsyncResult {
private:
    std::promise<T> m_promise;
    std::future<T> m_future;
    std::atomic<bool> m_ready;

public:
    AsyncResult() : m_ready(false) {
        m_future = m_promise.get_future();
    }
    
    // 禁止拷贝
    AsyncResult(const AsyncResult&) = delete;
    AsyncResult& operator=(const AsyncResult&) = delete;
    
    // 允许移动
    AsyncResult(AsyncResult&& other) noexcept
        : m_promise(std::move(other.m_promise)),
          m_future(std::move(other.m_future)),
          m_ready(other.m_ready.load()) {}
    
    // 设置结果
    void setValue(const T& value) {
        m_promise.set_value(value);
        m_ready = true;
    }
    
    // 等待结果（带超时）
    std::future_status waitFor(int timeoutMs = 5000) {
        return m_future.wait_for(std::chrono::milliseconds(timeoutMs));
    }
    
    // 获取结果
    T get() {
        return m_future.get();
    }
    
    // 检查是否已就绪
    bool isReady() const {
        return m_ready;
    }
};

// ==================== 操作结果结构体 ====================

struct OperationResult {
    bool success;
    std::string message;
    uint64_t userId;
    
    OperationResult() : success(false), userId(0) {}
    OperationResult(bool s, const std::string& m = "", uint64_t u = 0)
        : success(s), message(m), userId(u) {}
};

struct LoginResult {
    bool success;
    std::string message;
    UserInfo userInfo;
    
    LoginResult() : success(false) {}
    LoginResult(bool s, const std::string& m, const UserInfo& u)
        : success(s), message(m), userInfo(u) {}
};

// ==================== 待处理请求结构体 ====================

struct PendingRequest {
    uint32_t sequence;
    MessageType requestType;
    MessageType expectedResponseType;
    std::shared_ptr<AsyncResult<json>> result;
    
    PendingRequest() : sequence(0), 
                       requestType(MessageType::MSG_UNKNOWN),
                       expectedResponseType(MessageType::MSG_UNKNOWN) {}
};

// ==================== 客户端管理器类 ====================

class ClientManager {
public:
    // 单例模式
    static ClientManager& getInstance() {
        static ClientManager instance;
        return instance;
    }
    
    ~ClientManager() {
        disconnect();
    }
    
    // ==================== 连接管理 ====================
    
    bool connect(const std::string& ip, uint16_t port = DEFAULT_PORT) {
        return m_networkManager->connect(ip, port);
    }
    
    void disconnect() {
        if (m_loggedIn) {
            logout();
        }
        m_networkManager->disconnect();
        
        // 清理所有待处理请求
        std::lock_guard<std::mutex> lock(m_pendingMutex);
        m_pendingRequests.clear();
    }
    
    bool isConnected() const {
        return m_networkManager->isConnected();
    }
    
    void setConnectionCallback(ConnectionCallback callback) {
        m_connectionCallback = callback;
    }
    
    // ==================== 用户认证（同步API） ====================
    
    OperationResult registerUserSync(const std::string& username,
                                      const std::string& password,
                                      const std::string& nickname = "",
                                      int timeoutMs = 5000) {
        json body;
        body["username"] = username;
        body["password"] = password;
        if (!nickname.empty()) {
            body["nickname"] = nickname;
        }
        
        auto result = sendRequestWithResponse(
            MessageType::MSG_REGISTER_REQUEST,
            MessageType::MSG_REGISTER_RESPONSE,
            body,
            timeoutMs
        );
        
        if (!result) {
            return OperationResult(false, "Request timeout or error");
        }
        
        ResponseCode code = result.value().value("code", ResponseCode::ERR_UNKNOWN);
        std::string message = result.value().value("message", "");
        uint64_t userId = 0;
        
        if (code == ResponseCode::SUCCESS && result.value().contains("data")) {
            userId = result.value()["data"].value("userId", 0ULL);
        }
        
        return OperationResult(code == ResponseCode::SUCCESS, message, userId);
    }
    
    LoginResult loginSync(const std::string& username,
                          const std::string& password,
                          int timeoutMs = 5000) {
        json body;
        body["username"] = username;
        body["password"] = password;
        
        auto result = sendRequestWithResponse(
            MessageType::MSG_LOGIN_REQUEST,
            MessageType::MSG_LOGIN_RESPONSE,
            body,
            timeoutMs
        );
        
        if (!result) {
            return LoginResult(false, "Request timeout or error", UserInfo());
        }
        
        ResponseCode code = result.value().value("code", ResponseCode::ERR_UNKNOWN);
        std::string message = result.value().value("message", "");
        UserInfo userInfo;
        
        if (code == ResponseCode::SUCCESS && result.value().contains("data")) {
            auto& data = result.value()["data"];
            userInfo.userId = data.value("userId", 0ULL);
            userInfo.username = data.value("username", "");
            userInfo.nickname = data.value("nickname", "");
            userInfo.avatar = data.value("avatar", "");
            userInfo.signature = data.value("signature", "");
            userInfo.status = UserStatus::ONLINE;
            
            m_currentUser = userInfo;
            m_loggedIn = true;
            
            // 检查是否有离线消息
            bool hasOffline = data.value("hasOfflineMessages", false);
            if (hasOffline) {
                getOfflineMessagesAsync();
            }
            
            // 登录成功后获取好友列表
            getFriendListAsync();
        }
        
        return LoginResult(code == ResponseCode::SUCCESS, message, userInfo);
    }
    
    OperationResult logoutSync(int timeoutMs = 3000) {
        if (!m_loggedIn) {
            return OperationResult(true, "Not logged in");
        }
        
        auto result = sendRequestWithResponse(
            MessageType::MSG_LOGOUT_REQUEST,
            MessageType::MSG_LOGOUT_RESPONSE,
            json{},
            timeoutMs
        );
        
        // 无论是否成功，都清理本地状态
        m_loggedIn = false;
        m_currentUser = UserInfo();
        
        {
            std::lock_guard<std::mutex> lock(m_friendsMutex);
            m_friends.clear();
        }
        
        LOG_INFO("Logged out");
        
        if (!result) {
            return OperationResult(true, "Logout local state cleared");
        }
        
        ResponseCode code = result.value().value("code", ResponseCode::ERR_UNKNOWN);
        std::string message = result.value().value("message", "");
        
        return OperationResult(code == ResponseCode::SUCCESS, message);
    }
    
    // ==================== 用户认证（异步API） ====================
    
    void registerUserAsync(const std::string& username,
                            const std::string& password,
                            const std::string& nickname = "",
                            std::function<void(OperationResult)> callback = nullptr) {
        // 存储回调，响应到达时调用
        m_registerCallback = callback;
        
        json body;
        body["username"] = username;
        body["password"] = password;
        if (!nickname.empty()) {
            body["nickname"] = nickname;
        }
        
        m_networkManager->sendJsonMessage(MessageType::MSG_REGISTER_REQUEST, body);
    }
    
    void loginAsync(const std::string& username,
                     const std::string& password,
                     std::function<void(LoginResult)> callback = nullptr) {
        m_loginCallback = callback;
        
        json body;
        body["username"] = username;
        body["password"] = password;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_LOGIN_REQUEST, body);
    }
    
    void logout() {
        logoutSync();
    }
    
    bool isLoggedIn() const {
        return m_loggedIn && m_networkManager->isConnected();
    }
    
    UserInfo getCurrentUser() const {
        return m_currentUser;
    }
    
    // ==================== 好友管理 ====================
    
    void addFriendAsync(const std::string& friendUsername,
                         const std::string& groupName = "我的好友") {
        json body;
        body["friendUsername"] = friendUsername;
        body["groupName"] = groupName;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_ADD_FRIEND_REQUEST, body);
    }
    
    void deleteFriendAsync(uint64_t friendId) {
        json body;
        body["friendId"] = friendId;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_DELETE_FRIEND, body);
    }
    
    void getFriendListAsync(FriendListCallback callback = nullptr) {
        if (callback) {
            m_friendListCallback = callback;
        }
        m_networkManager->sendJsonMessage(MessageType::MSG_GET_FRIEND_LIST, json{});
    }
    
    std::vector<FriendInfo> getCurrentFriendList() {
        std::vector<FriendInfo> result;
        std::lock_guard<std::mutex> lock(m_friendsMutex);
        for (const auto& [id, info] : m_friends) {
            result.push_back(info);
        }
        return result;
    }
    
    FriendInfo getFriendInfo(uint64_t friendId) {
        std::lock_guard<std::mutex> lock(m_friendsMutex);
        auto it = m_friends.find(friendId);
        if (it != m_friends.end()) {
            return it->second;
        }
        return FriendInfo();
    }
    
    // ==================== 消息管理 ====================
    
    void sendPrivateMessage(uint64_t toUserId, const std::string& content) {
        if (!m_loggedIn) {
            LOG_WARN("Cannot send message: not logged in");
            return;
        }
        
        json body;
        body["toUserId"] = toUserId;
        body["content"] = content;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_PRIVATE_CHAT, body);
    }
    
    void sendGroupMessage(const std::string& content) {
        if (!m_loggedIn) {
            return;
        }
        
        json body;
        body["content"] = content;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_GROUP_CHAT, body);
    }
    
    void getOfflineMessagesAsync(bool deleteAfterGet = true) {
        json body;
        body["deleteAfterGet"] = deleteAfterGet;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_GET_OFFLINE_MESSAGES, body);
    }
    
    void getChatHistoryAsync(uint64_t targetUserId,
                              uint64_t startTime = 0,
                              uint64_t endTime = 0,
                              int limit = 100) {
        json body;
        body["targetUserId"] = targetUserId;
        body["isGroup"] = false;
        body["startTime"] = startTime;
        body["endTime"] = endTime;
        body["limit"] = limit;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_GET_HISTORY, body);
    }
    
    void getOnlineUsersAsync() {
        m_networkManager->sendJsonMessage(MessageType::MSG_GET_ONLINE_USERS, json{});
    }
    
    // ==================== 回调设置 ====================
    
    void setChatMessageCallback(ChatMessageCallback callback) {
        m_chatMessageCallback = callback;
    }
    
    void setUserStatusCallback(UserStatusCallback callback) {
        m_userStatusCallback = callback;
    }
    
    void setFriendListCallback(FriendListCallback callback) {
        m_friendListCallback = callback;
    }

private:
    // 私有构造函数（单例）
    ClientManager() 
        : m_loggedIn(false),
          m_sequence(1) {
        m_networkManager = std::make_shared<ClientNetworkManager>();
        
        // 设置网络回调
        m_networkManager->setMessageCallback(
            [this](MessageType type, const json& body) {
                onMessageReceived(type, body);
            }
        );
        
        m_networkManager->setConnectionCallback(
            [this](bool connected, const std::string& message) {
                if (m_connectionCallback) {
                    m_connectionCallback(connected, message);
                }
            }
        );
    }
    
    // ==================== 核心请求/响应机制 ====================
    
    std::optional<json> sendRequestWithResponse(MessageType requestType,
                                                 MessageType expectedResponseType,
                                                 const json& body,
                                                 int timeoutMs) {
        uint32_t seq = m_sequence++;
        
        // 创建异步结果
        auto result = std::make_shared<AsyncResult<json>>();
        
        // 记录待处理请求
        {
            std::lock_guard<std::mutex> lock(m_pendingMutex);
            PendingRequest request;
            request.sequence = seq;
            request.requestType = requestType;
            request.expectedResponseType = expectedResponseType;
            request.result = result;
            m_pendingRequests[seq] = request;
        }
        
        // 发送消息
        m_networkManager->sendJsonMessage(requestType, body);
        
        // 等待响应
        auto status = result->waitFor(timeoutMs);
        
        if (status == std::future_status::timeout) {
            LOG_WARN_F("Request timeout (type: %u, seq: %u)",
                       static_cast<uint32_t>(requestType), seq);
            
            // 清理待处理请求
            std::lock_guard<std::mutex> lock(m_pendingMutex);
            m_pendingRequests.erase(seq);
            
            return std::nullopt;
        }
        
        try {
            return result->get();
        } catch (const std::exception& e) {
            LOG_ERROR_F("Exception getting result: %s", e.what());
            return std::nullopt;
        }
    }
    
    // ==================== 消息接收处理 ====================
    
    void onMessageReceived(MessageType type, const json& body) {
        LOG_DEBUG_F("Received message type: %s", messageTypeToString(type).c_str());
        
        // 首先检查是否有待处理的请求需要这个响应
        {
            std::lock_guard<std::mutex> lock(m_pendingMutex);
            if (!m_pendingRequests.empty()) {
                // 遍历所有待处理请求，找到匹配的响应类型
                for (auto it = m_pendingRequests.begin(); it != m_pendingRequests.end(); ) {
                    if (it->second.expectedResponseType == type) {
                        // 设置结果
                        it->second.result->setValue(body);
                        it = m_pendingRequests.erase(it);
                    } else {
                        ++it;
                    }
                }
            }
        }
        
        // 处理推送消息和回调
        handlePushMessage(type, body);
    }
    
    void handlePushMessage(MessageType type, const json& body) {
        switch (type) {
            case MessageType::MSG_REGISTER_RESPONSE:
                handleRegisterResponse(body);
                break;
            
            case MessageType::MSG_LOGIN_RESPONSE:
                handleLoginResponse(body);
                break;
            
            case MessageType::MSG_PRIVATE_CHAT:
                handleChatMessage(body, false);
                break;
            
            case MessageType::MSG_GROUP_CHAT:
                handleChatMessage(body, true);
                break;
            
            case MessageType::MSG_FRIEND_LIST:
                handleFriendList(body);
                break;
            
            case MessageType::MSG_OFFLINE_MESSAGES:
                handleOfflineMessages(body);
                break;
            
            case MessageType::MSG_USER_ONLINE:
                handleUserStatus(body, true);
                break;
            
            case MessageType::MSG_USER_OFFLINE:
                handleUserStatus(body, false);
                break;
            
            case MessageType::MSG_ADD_FRIEND_RESPONSE:
                handleAddFriendResponse(body);
                break;
            
            case MessageType::MSG_DELETE_FRIEND:
                handleDeleteFriendResponse(body);
                break;
            
            case MessageType::MSG_HISTORY_RESPONSE:
                handleHistoryResponse(body);
                break;
            
            default:
                // 其他类型可能已被同步API处理
                break;
        }
    }
    
    // ==================== 消息处理函数 ====================
    
    void handleRegisterResponse(const json& body) {
        if (!m_registerCallback) return;
        
        ResponseCode code = body.value("code", ResponseCode::ERR_UNKNOWN);
        std::string message = body.value("message", "");
        uint64_t userId = 0;
        
        if (code == ResponseCode::SUCCESS && body.contains("data")) {
            userId = body["data"].value("userId", 0ULL);
            LOG_INFO_F("Register successful: user ID %lld", userId);
        } else {
            LOG_WARN_F("Register failed: %s", message.c_str());
        }
        
        m_registerCallback(OperationResult(code == ResponseCode::SUCCESS, message, userId));
        m_registerCallback = nullptr;
    }
    
    void handleLoginResponse(const json& body) {
        if (!m_loginCallback) return;
        
        ResponseCode code = body.value("code", ResponseCode::ERR_UNKNOWN);
        std::string message = body.value("message", "");
        UserInfo userInfo;
        
        if (code == ResponseCode::SUCCESS && body.contains("data")) {
            auto& data = body["data"];
            userInfo.userId = data.value("userId", 0ULL);
            userInfo.username = data.value("username", "");
            userInfo.nickname = data.value("nickname", "");
            userInfo.avatar = data.value("avatar", "");
            userInfo.signature = data.value("signature", "");
            userInfo.status = UserStatus::ONLINE;
            
            m_currentUser = userInfo;
            m_loggedIn = true;
            
            LOG_INFO_F("Login successful: %s (ID: %lld)",
                      userInfo.username.c_str(), userInfo.userId);
        } else {
            LOG_WARN_F("Login failed: %s", message.c_str());
        }
        
        m_loginCallback(LoginResult(code == ResponseCode::SUCCESS, message, userInfo));
        m_loginCallback = nullptr;
    }
    
    void handleChatMessage(const json& body, bool isGroup) {
        ChatMessage msg = body.get<ChatMessage>();
        msg.isGroup = isGroup;
        
        LOG_DEBUG_F("Received %s message from %lld: %s",
                   isGroup ? "group" : "private",
                   msg.fromUserId, msg.content.c_str());
        
        if (m_chatMessageCallback) {
            m_chatMessageCallback(msg);
        }
    }
    
    void handleFriendList(const json& body) {
        if (!body.contains("data") || !body["data"].contains("friends")) {
            return;
        }
        
        auto& friendsArray = body["data"]["friends"];
        
        std::vector<FriendInfo> friends;
        std::lock_guard<std::mutex> lock(m_friendsMutex);
        
        m_friends.clear();
        
        for (const auto& friendJson : friendsArray) {
            FriendInfo info;
            info.userId = friendJson.value("userId", 0ULL);
            info.username = friendJson.value("username", "");
            info.nickname = friendJson.value("nickname", "");
            info.groupName = friendJson.value("groupName", "");
            info.avatar = friendJson.value("avatar", "");
            info.signature = friendJson.value("signature", "");
            
            bool isOnline = friendJson.value("isOnline", false);
            info.status = isOnline ? UserStatus::ONLINE : UserStatus::OFFLINE;
            
            friends.push_back(info);
            m_friends[info.userId] = info;
        }
        
        LOG_INFO_F("Friend list updated: %zu friends", friends.size());
        
        if (m_friendListCallback) {
            m_friendListCallback(friends);
        }
    }
    
    void handleOfflineMessages(const json& body) {
        if (!body.contains("data") || !body["data"].contains("messages")) {
            return;
        }
        
        auto& messagesArray = body["data"]["messages"];
        
        LOG_INFO_F("Received %zu offline messages", messagesArray.size());
        
        for (const auto& msgJson : messagesArray) {
            ChatMessage msg = msgJson.get<ChatMessage>();
            
            if (m_chatMessageCallback) {
                m_chatMessageCallback(msg);
            }
        }
    }
    
    void handleUserStatus(const json& body, bool isOnline) {
        uint64_t userId = body.value("userId", 0ULL);
        std::string username = body.value("username", "");
        
        // 更新好友列表中的状态
        {
            std::lock_guard<std::mutex> lock(m_friendsMutex);
            auto it = m_friends.find(userId);
            if (it != m_friends.end()) {
                it->second.status = isOnline ? UserStatus::ONLINE : UserStatus::OFFLINE;
            }
        }
        
        LOG_INFO_F("User %s (%lld) is now %s",
                  username.c_str(), userId,
                  isOnline ? "online" : "offline");
        
        if (m_userStatusCallback) {
            m_userStatusCallback(userId, username, isOnline);
        }
    }
    
    void handleAddFriendResponse(const json& body) {
        ResponseCode code = body.value("code", ResponseCode::ERR_UNKNOWN);
        std::string message = body.value("message", "");
        
        if (code == ResponseCode::SUCCESS) {
            LOG_INFO("Add friend successful");
            // 重新获取好友列表
            getFriendListAsync();
        } else {
            LOG_WARN_F("Add friend failed: %s", message.c_str());
        }
    }
    
    void handleDeleteFriendResponse(const json& body) {
        ResponseCode code = body.value("code", ResponseCode::ERR_UNKNOWN);
        
        if (code == ResponseCode::SUCCESS) {
            LOG_INFO("Delete friend successful");
            getFriendListAsync();
        }
    }
    
    void handleHistoryResponse(const json& body) {
        if (!body.contains("data") || !body["data"].contains("messages")) {
            return;
        }
        
        auto& messagesArray = body["data"]["messages"];
        
        for (const auto& msgJson : messagesArray) {
            ChatMessage msg = msgJson.get<ChatMessage>();
            
            if (m_chatMessageCallback) {
                m_chatMessageCallback(msg);
            }
        }
    }
    
    // ==================== 成员变量 ====================
    
    std::shared_ptr<ClientNetworkManager> m_networkManager;
    
    // 当前登录用户信息
    UserInfo m_currentUser;
    std::atomic<bool> m_loggedIn;
    
    // 好友列表
    std::unordered_map<uint64_t, FriendInfo> m_friends;
    mutable std::mutex m_friendsMutex;
    
    // 异步回调
    std::function<void(OperationResult)> m_registerCallback;
    std::function<void(LoginResult)> m_loginCallback;
    ChatMessageCallback m_chatMessageCallback;
    FriendListCallback m_friendListCallback;
    UserStatusCallback m_userStatusCallback;
    ConnectionCallback m_connectionCallback;
    
    // 消息序列号
    std::atomic<uint32_t> m_sequence;
    
    // 待处理的同步请求
    std::unordered_map<uint32_t, PendingRequest> m_pendingRequests;
    std::mutex m_pendingMutex;
};

#endif // CLIENT_MANAGER_H
