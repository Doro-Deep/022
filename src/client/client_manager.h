/*
 * 局域网多人即时通讯系统 - 客户端核心管理器
 * 功能：整合网络、消息、好友管理等所有客户端功能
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

// ==================== 事件回调类型定义 ====================

// 登录结果回调
using LoginCallback = std::function<void(bool success, const std::string& message, const UserInfo& userInfo)>;

// 注册结果回调
using RegisterCallback = std::function<void(bool success, const std::string& message, uint64_t userId)>;

// 消息接收回调
using ChatMessageCallback = std::function<void(const ChatMessage& message)>;

// 好友列表更新回调
using FriendListCallback = std::function<void(const std::vector<FriendInfo>& friends)>;

// 用户状态变更回调
using UserStatusCallback = std::function<void(uint64_t userId, const std::string& username, bool isOnline)>;

// 操作结果回调
using OperationCallback = std::function<void(bool success, const std::string& message)>;

// ==================== 客户端管理器类 ====================

class ClientManager {
private:
    std::shared_ptr<ClientNetworkManager> m_networkManager;
    
    // 当前登录用户信息
    UserInfo m_currentUser;
    std::atomic<bool> m_loggedIn;
    
    // 好友列表
    std::unordered_map<uint64_t, FriendInfo> m_friends;
    std::mutex m_friendsMutex;
    
    // 回调函数
    LoginCallback m_loginCallback;
    RegisterCallback m_registerCallback;
    ChatMessageCallback m_chatMessageCallback;
    FriendListCallback m_friendListCallback;
    UserStatusCallback m_userStatusCallback;
    ConnectionCallback m_connectionCallback;
    
    // 消息序列号
    std::atomic<uint32_t> m_sequence;
    
    // 等待响应的请求
    std::unordered_map<uint32_t, std::function<void(MessageType, const json&)>> m_pendingRequests;
    std::mutex m_pendingMutex;

public:
    ClientManager() : m_loggedIn(false), m_sequence(1) {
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
    
    ~ClientManager() {
        disconnect();
    }
    
    // ==================== 连接管理 ====================
    
    // 连接到服务器
    bool connect(const std::string& ip, uint16_t port = DEFAULT_PORT) {
        return m_networkManager->connect(ip, port);
    }
    
    // 断开连接
    void disconnect() {
        if (m_loggedIn) {
            logout();
        }
        m_networkManager->disconnect();
    }
    
    // 检查是否已连接
    bool isConnected() const {
        return m_networkManager->isConnected();
    }
    
    // 设置连接状态回调
    void setConnectionCallback(ConnectionCallback callback) {
        m_connectionCallback = callback;
    }
    
    // ==================== 用户认证 ====================
    
    // 注册
    void registerUser(const std::string& username, 
                      const std::string& password,
                      const std::string& nickname = "",
                      RegisterCallback callback = nullptr) {
        m_registerCallback = callback;
        
        json body;
        body["username"] = username;
        body["password"] = password;
        if (!nickname.empty()) {
            body["nickname"] = nickname;
        }
        
        m_networkManager->sendJsonMessage(MessageType::MSG_REGISTER_REQUEST, body);
    }
    
    // 登录
    void login(const std::string& username, 
               const std::string& password,
               LoginCallback callback = nullptr) {
        m_loginCallback = callback;
        
        json body;
        body["username"] = username;
        body["password"] = password;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_LOGIN_REQUEST, body);
    }
    
    // 登出
    void logout() {
        if (!m_loggedIn) return;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_LOGOUT_REQUEST, json{});
        
        m_loggedIn = false;
        m_currentUser = UserInfo();
        
        {
            std::lock_guard<std::mutex> lock(m_friendsMutex);
            m_friends.clear();
        }
        
        LOG_INFO("Logged out");
    }
    
    // 检查是否已登录
    bool isLoggedIn() const {
        return m_loggedIn && m_networkManager->isConnected();
    }
    
    // 获取当前用户信息
    UserInfo getCurrentUser() const {
        return m_currentUser;
    }
    
    // ==================== 好友管理 ====================
    
    // 添加好友
    void addFriend(const std::string& friendUsername,
                   const std::string& groupName = "我的好友",
                   OperationCallback callback = nullptr) {
        json body;
        body["friendUsername"] = friendUsername;
        body["groupName"] = groupName;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_ADD_FRIEND_REQUEST, body);
    }
    
    // 删除好友
    void deleteFriend(uint64_t friendId,
                      OperationCallback callback = nullptr) {
        json body;
        body["friendId"] = friendId;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_DELETE_FRIEND, body);
    }
    
    // 获取好友列表
    void getFriendList(FriendListCallback callback = nullptr) {
        m_friendListCallback = callback;
        m_networkManager->sendJsonMessage(MessageType::MSG_GET_FRIEND_LIST, json{});
    }
    
    // 添加到黑名单
    void addToBlacklist(uint64_t targetUserId,
                         OperationCallback callback = nullptr) {
        json body;
        body["targetUserId"] = targetUserId;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_ADD_TO_BLACKLIST, body);
    }
    
    // 从黑名单移除
    void removeFromBlacklist(uint64_t targetUserId,
                              OperationCallback callback = nullptr) {
        json body;
        body["targetUserId"] = targetUserId;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_REMOVE_FROM_BLACKLIST, body);
    }
    
    // 获取好友信息
    FriendInfo getFriendInfo(uint64_t friendId) {
        std::lock_guard<std::mutex> lock(m_friendsMutex);
        auto it = m_friends.find(friendId);
        if (it != m_friends.end()) {
            return it->second;
        }
        return FriendInfo();
    }
    
    // ==================== 消息管理 ====================
    
    // 发送私聊消息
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
    
    // 发送群聊消息（广播）
    void sendGroupMessage(const std::string& content) {
        if (!m_loggedIn) {
            return;
        }
        
        json body;
        body["content"] = content;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_GROUP_CHAT, body);
    }
    
    // 获取离线消息
    void getOfflineMessages(bool deleteAfterGet = true) {
        json body;
        body["deleteAfterGet"] = deleteAfterGet;
        
        m_networkManager->sendJsonMessage(MessageType::MSG_GET_OFFLINE_MESSAGES, body);
    }
    
    // 获取聊天记录
    void getChatHistory(uint64_t targetUserId, 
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
    
    // 获取在线用户
    void getOnlineUsers() {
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
    // 消息接收处理
    void onMessageReceived(MessageType type, const json& body) {
        LOG_DEBUG_F("Received message type: %s", messageTypeToString(type).c_str());
        
        switch (type) {
            // 注册响应
            case MessageType::MSG_REGISTER_RESPONSE:
                handleRegisterResponse(body);
                break;
            
            // 登录响应
            case MessageType::MSG_LOGIN_RESPONSE:
                handleLoginResponse(body);
                break;
            
            // 登出响应
            case MessageType::MSG_LOGOUT_RESPONSE:
                handleLogoutResponse(body);
                break;
            
            // 私聊消息
            case MessageType::MSG_PRIVATE_CHAT:
                handlePrivateChat(body);
                break;
            
            // 群聊消息
            case MessageType::MSG_GROUP_CHAT:
                handleGroupChat(body);
                break;
            
            // 好友列表响应
            case MessageType::MSG_FRIEND_LIST:
                handleFriendList(body);
                break;
            
            // 离线消息响应
            case MessageType::MSG_OFFLINE_MESSAGES:
                handleOfflineMessages(body);
                break;
            
            // 用户上线通知
            case MessageType::MSG_USER_ONLINE:
                handleUserStatus(body, true);
                break;
            
            // 用户下线通知
            case MessageType::MSG_USER_OFFLINE:
                handleUserStatus(body, false);
                break;
            
            // 在线用户列表
            case MessageType::MSG_ONLINE_USERS_LIST:
                handleOnlineUsers(body);
                break;
            
            // 聊天记录响应
            case MessageType::MSG_HISTORY_RESPONSE:
                handleHistoryResponse(body);
                break;
            
            // 添加好友响应
            case MessageType::MSG_ADD_FRIEND_RESPONSE:
                handleAddFriendResponse(body);
                break;
            
            // 删除好友响应
            case MessageType::MSG_DELETE_FRIEND:
                handleDeleteFriendResponse(body);
                break;
            
            default:
                LOG_DEBUG_F("Unhandled message type: %u", static_cast<uint32_t>(type));
        }
    }
    
    // ==================== 消息处理函数 ====================
    
    void handleRegisterResponse(const json& body) {
        ResponseCode code = body.value("code", ResponseCode::ERR_UNKNOWN);
        std::string message = body.value("message", "");
        
        bool success = (code == ResponseCode::SUCCESS);
        uint64_t userId = 0;
        
        if (success && body.contains("data")) {
            auto& data = body["data"];
            userId = data.value("userId", 0ULL);
        }
        
        if (m_registerCallback) {
            m_registerCallback(success, message, userId);
        }
        
        if (success) {
            LOG_INFO_F("Register successful: user ID %lld", userId);
        } else {
            LOG_WARN_F("Register failed: %s", message.c_str());
        }
    }
    
    void handleLoginResponse(const json& body) {
        ResponseCode code = body.value("code", ResponseCode::ERR_UNKNOWN);
        std::string message = body.value("message", "");
        
        bool success = (code == ResponseCode::SUCCESS);
        
        if (success && body.contains("data")) {
            auto& data = body["data"];
            
            m_currentUser.userId = data.value("userId", 0ULL);
            m_currentUser.username = data.value("username", "");
            m_currentUser.nickname = data.value("nickname", "");
            m_currentUser.avatar = data.value("avatar", "");
            m_currentUser.signature = data.value("signature", "");
            m_currentUser.status = UserStatus::ONLINE;
            
            m_loggedIn = true;
            
            // 检查是否有离线消息
            bool hasOffline = data.value("hasOfflineMessages", false);
            if (hasOffline) {
                // 自动获取离线消息
                getOfflineMessages();
            }
        }
        
        if (m_loginCallback) {
            m_loginCallback(success, message, m_currentUser);
        }
        
        if (success) {
            LOG_INFO_F("Login successful: %s (ID: %lld)", 
                      m_currentUser.username.c_str(), m_currentUser.userId);
            
            // 登录成功后获取好友列表
            getFriendList();
        } else {
            LOG_WARN_F("Login failed: %s", message.c_str());
        }
    }
    
    void handleLogoutResponse(const json& body) {
        ResponseCode code = body.value("code", ResponseCode::ERR_UNKNOWN);
        if (code == ResponseCode::SUCCESS) {
            m_loggedIn = false;
            LOG_INFO("Logout successful");
        }
    }
    
    void handlePrivateChat(const json& body) {
        ChatMessage msg = body.get<ChatMessage>();
        
        LOG_DEBUG_F("Received private message from %lld: %s",
                   msg.fromUserId, msg.content.c_str());
        
        if (m_chatMessageCallback) {
            m_chatMessageCallback(msg);
        }
    }
    
    void handleGroupChat(const json& body) {
        ChatMessage msg = body.get<ChatMessage>();
        
        LOG_DEBUG_F("Received group message from %lld: %s",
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
    
    void handleOnlineUsers(const json& body) {
        if (!body.contains("data") || !body["data"].contains("users")) {
            return;
        }
        
        auto& usersArray = body["data"]["users"];
        LOG_INFO_F("Online users: %zu", usersArray.size());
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
    
    void handleAddFriendResponse(const json& body) {
        ResponseCode code = body.value("code", ResponseCode::ERR_UNKNOWN);
        std::string message = body.value("message", "");
        
        if (code == ResponseCode::SUCCESS) {
            LOG_INFO("Add friend successful");
            // 重新获取好友列表
            getFriendList();
        } else {
            LOG_WARN_F("Add friend failed: %s", message.c_str());
        }
    }
    
    void handleDeleteFriendResponse(const json& body) {
        ResponseCode code = body.value("code", ResponseCode::ERR_UNKNOWN);
        
        if (code == ResponseCode::SUCCESS) {
            LOG_INFO("Delete friend successful");
            getFriendList();
        }
    }
};

#endif // CLIENT_MANAGER_H
