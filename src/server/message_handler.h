/*
 * 局域网多人即时通讯系统 - 消息处理器
 * 功能：处理客户端发送的各种消息，包括注册、登录、聊天、好友管理等
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef MESSAGE_HANDLER_H
#define MESSAGE_HANDLER_H

#include "connection_manager.h"
#include "database_manager.h"
#include "../common/protocol.h"
#include "../common/message_serializer.h"
#include "../common/logger.h"
#include <memory>
#include <string>
#include <functional>
#include <openssl/md5.h>

// ==================== 密码工具类 ====================

class PasswordUtil {
public:
    // 简单的MD5哈希（实际项目建议使用更安全的算法，如bcrypt）
    static std::string md5Hash(const std::string& input) {
        unsigned char digest[MD5_DIGEST_LENGTH];
        MD5(reinterpret_cast<const unsigned char*>(input.c_str()), input.length(), digest);
        
        char hexStr[MD5_DIGEST_LENGTH * 2 + 1];
        for (int i = 0; i < MD5_DIGEST_LENGTH; ++i) {
            sprintf(hexStr + i * 2, "%02x", digest[i]);
        }
        hexStr[MD5_DIGEST_LENGTH * 2] = '\0';
        
        return std::string(hexStr);
    }
    
    // 验证密码
    static bool verifyPassword(const std::string& password, const std::string& hash) {
        return md5Hash(password) == hash;
    }
};

// ==================== 消息处理器类 ====================

class MessageHandler {
private:
    std::shared_ptr<ConnectionManager> m_connectionManager;
    std::shared_ptr<DatabaseManager> m_databaseManager;

public:
    MessageHandler(
        std::shared_ptr<ConnectionManager> connManager,
        std::shared_ptr<DatabaseManager> dbManager
    ) : m_connectionManager(connManager), m_databaseManager(dbManager) {}
    
    // 处理消息
    void handleMessage(
        std::shared_ptr<ConnectionSession> session,
        MessageType type,
        const json& body
    ) {
        try {
            switch (type) {
                // 用户认证
                case MessageType::MSG_REGISTER_REQUEST:
                    handleRegister(session, body);
                    break;
                case MessageType::MSG_LOGIN_REQUEST:
                    handleLogin(session, body);
                    break;
                case MessageType::MSG_LOGOUT_REQUEST:
                    handleLogout(session, body);
                    break;
                
                // 好友管理
                case MessageType::MSG_ADD_FRIEND_REQUEST:
                    handleAddFriend(session, body);
                    break;
                case MessageType::MSG_DELETE_FRIEND:
                    handleDeleteFriend(session, body);
                    break;
                case MessageType::MSG_GET_FRIEND_LIST:
                    handleGetFriendList(session, body);
                    break;
                case MessageType::MSG_ADD_TO_BLACKLIST:
                    handleAddToBlacklist(session, body);
                    break;
                case MessageType::MSG_REMOVE_FROM_BLACKLIST:
                    handleRemoveFromBlacklist(session, body);
                    break;
                
                // 聊天消息
                case MessageType::MSG_PRIVATE_CHAT:
                    handlePrivateChat(session, body);
                    break;
                case MessageType::MSG_GROUP_CHAT:
                    handleGroupChat(session, body);
                    break;
                
                // 离线消息
                case MessageType::MSG_GET_OFFLINE_MESSAGES:
                    handleGetOfflineMessages(session, body);
                    break;
                
                // 在线用户
                case MessageType::MSG_GET_ONLINE_USERS:
                    handleGetOnlineUsers(session, body);
                    break;
                
                // 聊天记录
                case MessageType::MSG_GET_HISTORY:
                    handleGetHistory(session, body);
                    break;
                
                default:
                    LOG_WARN_F("Unhandled message type: %u", static_cast<uint32_t>(type));
                    session->sendResponse(type, ResponseCode::ERR_UNKNOWN, "Unknown message type");
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Exception handling message: %s", e.what());
            session->sendResponse(type, ResponseCode::ERR_UNKNOWN, 
                "Internal error: " + std::string(e.what()));
        }
    }

private:
    // ==================== 用户认证处理 ====================
    
    // 处理注册请求
    void handleRegister(std::shared_ptr<ConnectionSession> session, const json& body) {
        LOG_INFO("Handling register request");
        
        std::string username = body.value("username", "");
        std::string password = body.value("password", "");
        std::string nickname = body.value("nickname", "");
        
        // 验证输入
        if (username.empty() || password.empty()) {
            session->sendResponse(MessageType::MSG_REGISTER_REQUEST, 
                ResponseCode::ERR_UNKNOWN, "Username and password cannot be empty");
            return;
        }
        
        if (username.length() > MAX_USERNAME_LEN) {
            session->sendResponse(MessageType::MSG_REGISTER_REQUEST,
                ResponseCode::ERR_UNKNOWN, "Username too long");
            return;
        }
        
        // 检查用户名是否已存在
        if (m_databaseManager->usernameExists(username)) {
            session->sendResponse(MessageType::MSG_REGISTER_REQUEST,
                ResponseCode::ERR_USERNAME_EXISTS, "Username already exists");
            return;
        }
        
        // 密码哈希
        std::string passwordHash = PasswordUtil::md5Hash(password);
        
        // 创建用户
        int64_t userId = m_databaseManager->createUser(username, passwordHash, nickname);
        
        if (userId > 0) {
            json data;
            data["userId"] = userId;
            data["username"] = username;
            
            session->sendResponse(MessageType::MSG_REGISTER_REQUEST,
                ResponseCode::SUCCESS, "Register successful", data);
            
            LOG_INFO_F("User registered: %s (ID: %lld)", username.c_str(), userId);
        } else {
            session->sendResponse(MessageType::MSG_REGISTER_REQUEST,
                ResponseCode::ERR_UNKNOWN, "Failed to create user");
        }
    }
    
    // 处理登录请求
    void handleLogin(std::shared_ptr<ConnectionSession> session, const json& body) {
        LOG_INFO("Handling login request");
        
        std::string username = body.value("username", "");
        std::string password = body.value("password", "");
        
        // 验证输入
        if (username.empty() || password.empty()) {
            session->sendResponse(MessageType::MSG_LOGIN_REQUEST,
                ResponseCode::ERR_UNKNOWN, "Username and password cannot be empty");
            return;
        }
        
        // 获取密码哈希
        std::string storedHash = m_databaseManager->getUserPasswordHash(username);
        if (storedHash.empty()) {
            session->sendResponse(MessageType::MSG_LOGIN_REQUEST,
                ResponseCode::ERR_USER_NOT_FOUND, "User not found");
            return;
        }
        
        // 验证密码
        if (!PasswordUtil::verifyPassword(password, storedHash)) {
            session->sendResponse(MessageType::MSG_LOGIN_REQUEST,
                ResponseCode::ERR_PASSWORD_WRONG, "Wrong password");
            return;
        }
        
        // 获取用户ID
        uint64_t userId = m_databaseManager->getUserIdByUsername(username);
        if (userId == 0) {
            session->sendResponse(MessageType::MSG_LOGIN_REQUEST,
                ResponseCode::ERR_USER_NOT_FOUND, "User not found");
            return;
        }
        
        // 检查是否已在线
        if (m_connectionManager->isUserOnline(userId)) {
            // 踢掉之前的连接
            auto oldSession = m_connectionManager->getSessionByUserId(userId);
            if (oldSession) {
                LOG_INFO_F("User %s already online, kicking old session", username.c_str());
                oldSession->stop();
            }
        }
        
        // 更新登录时间
        m_databaseManager->updateUserLoginTime(userId);
        
        // 绑定用户到会话
        m_connectionManager->bindUserToSession(session->getSessionId(), userId, username);
        
        // 获取用户信息
        UserInfo userInfo = m_databaseManager->getUserInfo(userId);
        
        // 准备响应数据
        json data;
        data["userId"] = userInfo.userId;
        data["username"] = userInfo.username;
        data["nickname"] = userInfo.nickname;
        data["avatar"] = userInfo.avatar;
        data["permission"] = static_cast<uint32_t>(userInfo.permission);
        data["signature"] = userInfo.signature;
        
        // 检查是否有离线消息
        bool hasOffline = m_databaseManager->hasOfflineMessages(userId);
        data["hasOfflineMessages"] = hasOffline;
        
        session->sendResponse(MessageType::MSG_LOGIN_REQUEST,
            ResponseCode::SUCCESS, "Login successful", data);
        
        // 广播用户上线通知
        broadcastUserStatus(userId, username, true);
        
        LOG_INFO_F("User logged in: %s (ID: %lld, Session: %llu)",
                  username.c_str(), userId, session->getSessionId());
    }
    
    // 处理登出请求
    void handleLogout(std::shared_ptr<ConnectionSession> session, const json& body) {
        uint64_t userId = session->getUserId();
        std::string username = session->getUsername();
        
        if (userId == 0) {
            session->sendResponse(MessageType::MSG_LOGOUT_REQUEST,
                ResponseCode::ERR_USER_NOT_LOGIN, "Not logged in");
            return;
        }
        
        // 更新用户状态为离线
        m_databaseManager->updateUserStatus(userId, UserStatus::OFFLINE);
        
        // 解绑用户
        m_connectionManager->unbindUserFromSession(userId);
        
        session->sendResponse(MessageType::MSG_LOGOUT_REQUEST,
            ResponseCode::SUCCESS, "Logout successful");
        
        // 广播用户下线通知
        broadcastUserStatus(userId, username, false);
        
        LOG_INFO_F("User logged out: %s (ID: %lld)", username.c_str(), userId);
    }
    
    // ==================== 好友管理处理 ====================
    
    // 处理添加好友请求
    void handleAddFriend(std::shared_ptr<ConnectionSession> session, const json& body) {
        if (!session->isLoggedIn()) {
            session->sendResponse(MessageType::MSG_ADD_FRIEND_REQUEST,
                ResponseCode::ERR_USER_NOT_LOGIN, "Please login first");
            return;
        }
        
        uint64_t userId = session->getUserId();
        std::string friendUsername = body.value("friendUsername", "");
        std::string groupName = body.value("groupName", "我的好友");
        
        if (friendUsername.empty()) {
            session->sendResponse(MessageType::MSG_ADD_FRIEND_REQUEST,
                ResponseCode::ERR_UNKNOWN, "Friend username cannot be empty");
            return;
        }
        
        // 获取好友用户ID
        uint64_t friendId = m_databaseManager->getUserIdByUsername(friendUsername);
        if (friendId == 0) {
            session->sendResponse(MessageType::MSG_ADD_FRIEND_REQUEST,
                ResponseCode::ERR_USER_NOT_FOUND, "User not found");
            return;
        }
        
        // 不能添加自己
        if (friendId == userId) {
            session->sendResponse(MessageType::MSG_ADD_FRIEND_REQUEST,
                ResponseCode::ERR_CANNOT_ADD_SELF, "Cannot add yourself as friend");
            return;
        }
        
        // 检查是否已经是好友
        if (m_databaseManager->isFriend(userId, friendId)) {
            session->sendResponse(MessageType::MSG_ADD_FRIEND_REQUEST,
                ResponseCode::ERR_FRIEND_ALREADY_EXISTS, "Already friends");
            return;
        }
        
        // 添加好友（双向添加）
        bool success = m_databaseManager->addFriend(userId, friendId, groupName);
        if (success) {
            // 也为对方添加好友
            m_databaseManager->addFriend(friendId, userId, "我的好友");
            
            json data;
            data["friendId"] = friendId;
            data["friendUsername"] = friendUsername;
            
            session->sendResponse(MessageType::MSG_ADD_FRIEND_REQUEST,
                ResponseCode::SUCCESS, "Friend added successfully", data);
            
            // 如果好友在线，通知其有新好友
            if (m_connectionManager->isUserOnline(friendId)) {
                // TODO: 发送新好友通知
            }
            
            LOG_INFO_F("User %lld added friend %lld", userId, friendId);
        } else {
            session->sendResponse(MessageType::MSG_ADD_FRIEND_REQUEST,
                ResponseCode::ERR_UNKNOWN, "Failed to add friend");
        }
    }
    
    // 处理删除好友
    void handleDeleteFriend(std::shared_ptr<ConnectionSession> session, const json& body) {
        if (!session->isLoggedIn()) {
            session->sendResponse(MessageType::MSG_DELETE_FRIEND,
                ResponseCode::ERR_USER_NOT_LOGIN, "Please login first");
            return;
        }
        
        uint64_t userId = session->getUserId();
        uint64_t friendId = body.value("friendId", 0ULL);
        
        if (friendId == 0) {
            session->sendResponse(MessageType::MSG_DELETE_FRIEND,
                ResponseCode::ERR_UNKNOWN, "Invalid friend ID");
            return;
        }
        
        // 检查是否是好友
        if (!m_databaseManager->isFriend(userId, friendId)) {
            session->sendResponse(MessageType::MSG_DELETE_FRIEND,
                ResponseCode::ERR_FRIEND_NOT_FOUND, "Not friends");
            return;
        }
        
        // 删除好友（双向删除）
        bool success = m_databaseManager->deleteFriend(userId, friendId);
        if (success) {
            m_databaseManager->deleteFriend(friendId, userId);
            
            session->sendResponse(MessageType::MSG_DELETE_FRIEND,
                ResponseCode::SUCCESS, "Friend deleted");
            
            LOG_INFO_F("User %lld deleted friend %lld", userId, friendId);
        } else {
            session->sendResponse(MessageType::MSG_DELETE_FRIEND,
                ResponseCode::ERR_UNKNOWN, "Failed to delete friend");
        }
    }
    
    // 处理获取好友列表
    void handleGetFriendList(std::shared_ptr<ConnectionSession> session, const json& body) {
        if (!session->isLoggedIn()) {
            session->sendResponse(MessageType::MSG_GET_FRIEND_LIST,
                ResponseCode::ERR_USER_NOT_LOGIN, "Please login first");
            return;
        }
        
        uint64_t userId = session->getUserId();
        std::vector<FriendInfo> friends = m_databaseManager->getFriendList(userId);
        
        // 构建响应数据
        json friendsArray = json::array();
        for (const auto& friendInfo : friends) {
            // 检查好友是否在线
            bool isOnline = m_connectionManager->isUserOnline(friendInfo.userId);
            
            json friendJson;
            friendJson["userId"] = friendInfo.userId;
            friendJson["username"] = friendInfo.username;
            friendJson["nickname"] = friendInfo.nickname;
            friendJson["groupName"] = friendInfo.groupName;
            friendJson["status"] = isOnline ? 
                static_cast<uint32_t>(UserStatus::ONLINE) : 
                static_cast<uint32_t>(UserStatus::OFFLINE);
            friendJson["avatar"] = friendInfo.avatar;
            friendJson["signature"] = friendInfo.signature;
            friendJson["isOnline"] = isOnline;
            
            friendsArray.push_back(friendJson);
        }
        
        json data;
        data["friends"] = friendsArray;
        
        session->sendResponse(MessageType::MSG_GET_FRIEND_LIST,
            ResponseCode::SUCCESS, "", data);
    }
    
    // 处理添加到黑名单
    void handleAddToBlacklist(std::shared_ptr<ConnectionSession> session, const json& body) {
        if (!session->isLoggedIn()) {
            session->sendResponse(MessageType::MSG_ADD_TO_BLACKLIST,
                ResponseCode::ERR_USER_NOT_LOGIN, "Please login first");
            return;
        }
        
        uint64_t userId = session->getUserId();
        uint64_t targetId = body.value("targetUserId", 0ULL);
        
        if (targetId == 0 || targetId == userId) {
            session->sendResponse(MessageType::MSG_ADD_TO_BLACKLIST,
                ResponseCode::ERR_UNKNOWN, "Invalid target user");
            return;
        }
        
        bool success = m_databaseManager->addToBlacklist(userId, targetId);
        if (success) {
            session->sendResponse(MessageType::MSG_ADD_TO_BLACKLIST,
                ResponseCode::SUCCESS, "Added to blacklist");
            
            LOG_INFO_F("User %lld added %lld to blacklist", userId, targetId);
        } else {
            session->sendResponse(MessageType::MSG_ADD_TO_BLACKLIST,
                ResponseCode::ERR_UNKNOWN, "Failed to add to blacklist");
        }
    }
    
    // 处理从黑名单移除
    void handleRemoveFromBlacklist(std::shared_ptr<ConnectionSession> session, const json& body) {
        if (!session->isLoggedIn()) {
            session->sendResponse(MessageType::MSG_REMOVE_FROM_BLACKLIST,
                ResponseCode::ERR_USER_NOT_LOGIN, "Please login first");
            return;
        }
        
        uint64_t userId = session->getUserId();
        uint64_t targetId = body.value("targetUserId", 0ULL);
        
        if (targetId == 0) {
            session->sendResponse(MessageType::MSG_REMOVE_FROM_BLACKLIST,
                ResponseCode::ERR_UNKNOWN, "Invalid target user");
            return;
        }
        
        bool success = m_databaseManager->removeFromBlacklist(userId, targetId);
        if (success) {
            session->sendResponse(MessageType::MSG_REMOVE_FROM_BLACKLIST,
                ResponseCode::SUCCESS, "Removed from blacklist");
        } else {
            session->sendResponse(MessageType::MSG_REMOVE_FROM_BLACKLIST,
                ResponseCode::ERR_UNKNOWN, "Failed to remove from blacklist");
        }
    }
    
    // ==================== 聊天消息处理 ====================
    
    // 处理私聊消息
    void handlePrivateChat(std::shared_ptr<ConnectionSession> session, const json& body) {
        if (!session->isLoggedIn()) {
            session->sendResponse(MessageType::MSG_PRIVATE_CHAT,
                ResponseCode::ERR_USER_NOT_LOGIN, "Please login first");
            return;
        }
        
        uint64_t fromUserId = session->getUserId();
        std::string fromUsername = session->getUsername();
        uint64_t toUserId = body.value("toUserId", 0ULL);
        std::string content = body.value("content", "");
        
        // 验证输入
        if (toUserId == 0 || content.empty()) {
            session->sendResponse(MessageType::MSG_PRIVATE_CHAT,
                ResponseCode::ERR_UNKNOWN, "Invalid message");
            return;
        }
        
        if (content.length() > MAX_MESSAGE_SIZE) {
            session->sendResponse(MessageType::MSG_PRIVATE_CHAT,
                ResponseCode::ERR_MESSAGE_TOO_LONG, "Message too long");
            return;
        }
        
        // 检查是否在对方黑名单中
        if (m_databaseManager->isInBlacklist(toUserId, fromUserId)) {
            session->sendResponse(MessageType::MSG_PRIVATE_CHAT,
                ResponseCode::ERR_IN_BLACKLIST, "You are in recipient's blacklist");
            return;
        }
        
        // 检查是否在自己的黑名单中（不能给黑名单中的人发消息）
        if (m_databaseManager->isInBlacklist(fromUserId, toUserId)) {
            session->sendResponse(MessageType::MSG_PRIVATE_CHAT,
                ResponseCode::ERR_UNKNOWN, "Cannot send message to blacklisted user");
            return;
        }
        
        // 构建消息
        ChatMessage message;
        message.messageId = MessageSerializer::generateMessageId();
        message.fromUserId = fromUserId;
        message.fromUsername = fromUsername;
        message.toUserId = toUserId;
        message.content = content;
        message.timestamp = getCurrentTimestamp();
        message.isGroup = false;
        message.isRead = false;
        
        // 保存到数据库
        int64_t savedMsgId = m_databaseManager->saveMessage(message);
        if (savedMsgId > 0) {
            message.messageId = static_cast<uint64_t>(savedMsgId);
        }
        
        // 检查目标用户是否在线
        bool targetOnline = m_connectionManager->isUserOnline(toUserId);
        
        if (targetOnline) {
            // 在线：直接发送
            auto targetSession = m_connectionManager->getSessionByUserId(toUserId);
            if (targetSession) {
                auto msgData = MessageSerializer::createMessage(
                    MessageType::MSG_PRIVATE_CHAT, json(message));
                targetSession->sendMessage(msgData);
                message.isRead = true;
            }
        } else {
            // 离线：保存为离线消息
            m_databaseManager->saveOfflineMessage(toUserId, message);
            LOG_DEBUG_F("Saved offline message for user %lld", toUserId);
        }
        
        // 发送确认给发送者
        json ackData;
        ackData["messageId"] = message.messageId;
        ackData["timestamp"] = message.timestamp;
        ackData["delivered"] = targetOnline;
        
        session->sendResponse(MessageType::MSG_PRIVATE_CHAT,
            ResponseCode::SUCCESS, "", ackData);
        
        LOG_DEBUG_F("Private chat: %lld -> %lld, online: %s",
                   fromUserId, toUserId, targetOnline ? "yes" : "no");
    }
    
    // 处理群聊消息
    void handleGroupChat(std::shared_ptr<ConnectionSession> session, const json& body) {
        if (!session->isLoggedIn()) {
            session->sendResponse(MessageType::MSG_GROUP_CHAT,
                ResponseCode::ERR_USER_NOT_LOGIN, "Please login first");
            return;
        }
        
        // 群聊功能简化处理，实际上应该有聊天室管理
        // 这里实现一个简单的广播功能，发送给所有在线用户（模拟群聊）
        
        uint64_t fromUserId = session->getUserId();
        std::string fromUsername = session->getUsername();
        std::string content = body.value("content", "");
        
        if (content.empty()) {
            session->sendResponse(MessageType::MSG_GROUP_CHAT,
                ResponseCode::ERR_UNKNOWN, "Message cannot be empty");
            return;
        }
        
        // 构建消息
        ChatMessage message;
        message.messageId = MessageSerializer::generateMessageId();
        message.fromUserId = fromUserId;
        message.fromUsername = fromUsername;
        message.toUserId = 0; // 0表示广播
        message.content = content;
        message.timestamp = getCurrentTimestamp();
        message.isGroup = true;
        message.isRead = false;
        
        // 发送给所有在线用户（除了自己）
        auto msgData = MessageSerializer::createMessage(
            MessageType::MSG_GROUP_CHAT, json(message));
        
        m_connectionManager->broadcastMessage(msgData, fromUserId);
        
        // 发送确认
        json ackData;
        ackData["messageId"] = message.messageId;
        ackData["timestamp"] = message.timestamp;
        
        session->sendResponse(MessageType::MSG_GROUP_CHAT,
            ResponseCode::SUCCESS, "", ackData);
        
        LOG_DEBUG_F("Group chat broadcast from %lld", fromUserId);
    }
    
    // ==================== 离线消息处理 ====================
    
    // 处理获取离线消息
    void handleGetOfflineMessages(std::shared_ptr<ConnectionSession> session, const json& body) {
        if (!session->isLoggedIn()) {
            session->sendResponse(MessageType::MSG_GET_OFFLINE_MESSAGES,
                ResponseCode::ERR_USER_NOT_LOGIN, "Please login first");
            return;
        }
        
        uint64_t userId = session->getUserId();
        bool deleteAfter = body.value("deleteAfterGet", true);
        
        std::vector<ChatMessage> messages = m_databaseManager->getOfflineMessages(userId, deleteAfter);
        
        json messagesArray = json::array();
        for (const auto& msg : messages) {
            messagesArray.push_back(json(msg));
        }
        
        json data;
        data["messages"] = messagesArray;
        data["count"] = messages.size();
        
        session->sendResponse(MessageType::MSG_GET_OFFLINE_MESSAGES,
            ResponseCode::SUCCESS, "", data);
        
        LOG_INFO_F("Retrieved %zu offline messages for user %lld", messages.size(), userId);
    }
    
    // ==================== 在线用户处理 ====================
    
    // 处理获取在线用户列表
    void handleGetOnlineUsers(std::shared_ptr<ConnectionSession> session, const json& body) {
        if (!session->isLoggedIn()) {
            session->sendResponse(MessageType::MSG_GET_ONLINE_USERS,
                ResponseCode::ERR_USER_NOT_LOGIN, "Please login first");
            return;
        }
        
        std::vector<uint64_t> onlineUserIds = m_connectionManager->getOnlineUserIds();
        
        json usersArray = json::array();
        for (uint64_t userId : onlineUserIds) {
            UserInfo userInfo = m_databaseManager->getUserInfo(userId);
            
            json userJson;
            userJson["userId"] = userInfo.userId;
            userJson["username"] = userInfo.username;
            userJson["nickname"] = userInfo.nickname;
            userJson["status"] = static_cast<uint32_t>(UserStatus::ONLINE);
            
            usersArray.push_back(userJson);
        }
        
        json data;
        data["users"] = usersArray;
        data["count"] = usersArray.size();
        
        session->sendResponse(MessageType::MSG_GET_ONLINE_USERS,
            ResponseCode::SUCCESS, "", data);
    }
    
    // ==================== 聊天记录处理 ====================
    
    // 处理获取聊天记录
    void handleGetHistory(std::shared_ptr<ConnectionSession> session, const json& body) {
        if (!session->isLoggedIn()) {
            session->sendResponse(MessageType::MSG_GET_HISTORY,
                ResponseCode::ERR_USER_NOT_LOGIN, "Please login first");
            return;
        }
        
        uint64_t userId = session->getUserId();
        uint64_t targetUserId = body.value("targetUserId", 0ULL);
        bool isGroup = body.value("isGroup", false);
        uint64_t startTime = body.value("startTime", 0ULL);
        uint64_t endTime = body.value("endTime", 0ULL);
        int limit = body.value("limit", 100);
        
        if (isGroup) {
            // 群聊记录（简化）
            json data;
            data["messages"] = json::array();
            session->sendResponse(MessageType::MSG_GET_HISTORY,
                ResponseCode::SUCCESS, "", data);
            return;
        }
        
        if (targetUserId == 0) {
            session->sendResponse(MessageType::MSG_GET_HISTORY,
                ResponseCode::ERR_UNKNOWN, "Invalid target user");
            return;
        }
        
        std::vector<ChatMessage> messages = m_databaseManager->getPrivateChatHistory(
            userId, targetUserId, startTime, endTime, limit);
        
        json messagesArray = json::array();
        for (const auto& msg : messages) {
            messagesArray.push_back(json(msg));
        }
        
        json data;
        data["messages"] = messagesArray;
        data["count"] = messages.size();
        
        session->sendResponse(MessageType::MSG_GET_HISTORY,
            ResponseCode::SUCCESS, "", data);
    }
    
    // ==================== 辅助函数 ====================
    
    // 广播用户上下线状态
    void broadcastUserStatus(uint64_t userId, const std::string& username, bool isOnline) {
        json body;
        body["userId"] = userId;
        body["username"] = username;
        body["isOnline"] = isOnline;
        body["timestamp"] = getCurrentTimestamp();
        
        MessageType msgType = isOnline ? 
            MessageType::MSG_USER_ONLINE : MessageType::MSG_USER_OFFLINE;
        
        auto msgData = MessageSerializer::createMessage(msgType, body);
        
        // 广播给所有在线用户（除了自己）
        m_connectionManager->broadcastMessage(msgData, userId);
        
        LOG_INFO_F("Broadcast user %s: %s (ID: %lld)",
                  isOnline ? "online" : "offline",
                  username.c_str(), userId);
    }
};

#endif // MESSAGE_HANDLER_H
