/*
 * 局域网多人即时通讯系统 - 消息序列化工具
 * 功能：提供消息结构体与字节流之间的序列化和反序列化功能
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef MESSAGE_SERIALIZER_H
#define MESSAGE_SERIALIZER_H

#include "protocol.h"
#include <vector>
#include <cstring>
#include <stdexcept>
#include <nlohmann/json.hpp>

// 使用 nlohmann/json 库进行 JSON 序列化
using json = nlohmann::json;

// ==================== JSON 序列化宏定义 ====================
// 这些宏用于简化结构体的 JSON 序列化/反序列化代码

#define JSON_SERIALIZE(type, ...) \
    inline void to_json(json& j, const type& obj) { \
        j = json{__VA_ARGS__}; \
    } \
    inline void from_json(const json& j, type& obj) { \
        using T = type; \
        if (j.contains("userId")) j.at("userId").get_to(obj.userId); \
        if (j.contains("username")) j.at("username").get_to(obj.username); \
        if (j.contains("nickname")) j.at("nickname").get_to(obj.nickname); \
        if (j.contains("avatar")) j.at("avatar").get_to(obj.avatar); \
        if (j.contains("status")) j.at("status").get_to(obj.status); \
        if (j.contains("permission")) j.at("permission").get_to(obj.permission); \
        if (j.contains("lastLoginTime")) j.at("lastLoginTime").get_to(obj.lastLoginTime); \
        if (j.contains("signature")) j.at("signature").get_to(obj.signature); \
        if (j.contains("messageId")) j.at("messageId").get_to(obj.messageId); \
        if (j.contains("fromUserId")) j.at("fromUserId").get_to(obj.fromUserId); \
        if (j.contains("fromUsername")) j.at("fromUsername").get_to(obj.fromUsername); \
        if (j.contains("toUserId")) j.at("toUserId").get_to(obj.toUserId); \
        if (j.contains("content")) j.at("content").get_to(obj.content); \
        if (j.contains("timestamp")) j.at("timestamp").get_to(obj.timestamp); \
        if (j.contains("isGroup")) j.at("isGroup").get_to(obj.isGroup); \
        if (j.contains("isRead")) j.at("isRead").get_to(obj.isRead); \
        if (j.contains("groupName")) j.at("groupName").get_to(obj.groupName); \
        if (j.contains("isBlacklisted")) j.at("isBlacklisted").get_to(obj.isBlacklisted); \
        if (j.contains("roomId")) j.at("roomId").get_to(obj.roomId); \
        if (j.contains("roomName")) j.at("roomName").get_to(obj.roomName); \
        if (j.contains("description")) j.at("description").get_to(obj.description); \
        if (j.contains("ownerId")) j.at("ownerId").get_to(obj.ownerId); \
        if (j.contains("memberIds")) j.at("memberIds").get_to(obj.memberIds); \
        if (j.contains("maxMembers")) j.at("maxMembers").get_to(obj.maxMembers); \
        if (j.contains("createTime")) j.at("createTime").get_to(obj.createTime); \
        if (j.contains("transferId")) j.at("transferId").get_to(obj.transferId); \
        if (j.contains("fileName")) j.at("fileName").get_to(obj.fileName); \
        if (j.contains("fileSize")) j.at("fileSize").get_to(obj.fileSize); \
        if (j.contains("fileMd5")) j.at("fileMd5").get_to(obj.fileMd5); \
        if (j.contains("currentChunk")) j.at("currentChunk").get_to(obj.currentChunk); \
        if (j.contains("totalChunks")) j.at("totalChunks").get_to(obj.totalChunks); \
        if (j.contains("isSender")) j.at("isSender").get_to(obj.isSender); \
    }

// ==================== 枚举类型的 JSON 序列化 ====================

// UserStatus 序列化
inline void to_json(json& j, const UserStatus& status) {
    j = static_cast<uint32_t>(status);
}

inline void from_json(const json& j, UserStatus& status) {
    status = static_cast<UserStatus>(j.get<uint32_t>());
}

// UserPermission 序列化
inline void to_json(json& j, const UserPermission& perm) {
    j = static_cast<uint32_t>(perm);
}

inline void from_json(const json& j, UserPermission& perm) {
    perm = static_cast<UserPermission>(j.get<uint32_t>());
}

// MessageType 序列化
inline void to_json(json& j, const MessageType& type) {
    j = static_cast<uint32_t>(type);
}

inline void from_json(const json& j, MessageType& type) {
    type = static_cast<MessageType>(j.get<uint32_t>());
}

// ResponseCode 序列化
inline void to_json(json& j, const ResponseCode& code) {
    j = static_cast<uint32_t>(code);
}

inline void from_json(const json& j, ResponseCode& code) {
    code = static_cast<ResponseCode>(j.get<uint32_t>());
}

// ==================== 结构体的 JSON 序列化 ====================

// UserInfo 序列化
JSON_SERIALIZE(UserInfo,
    {"userId", obj.userId},
    {"username", obj.username},
    {"nickname", obj.nickname},
    {"avatar", obj.avatar},
    {"status", obj.status},
    {"permission", obj.permission},
    {"lastLoginTime", obj.lastLoginTime},
    {"signature", obj.signature}
)

// ChatMessage 序列化
JSON_SERIALIZE(ChatMessage,
    {"messageId", obj.messageId},
    {"fromUserId", obj.fromUserId},
    {"fromUsername", obj.fromUsername},
    {"toUserId", obj.toUserId},
    {"content", obj.content},
    {"timestamp", obj.timestamp},
    {"isGroup", obj.isGroup},
    {"isRead", obj.isRead}
)

// FriendInfo 序列化
JSON_SERIALIZE(FriendInfo,
    {"userId", obj.userId},
    {"username", obj.username},
    {"nickname", obj.nickname},
    {"groupName", obj.groupName},
    {"status", obj.status},
    {"avatar", obj.avatar},
    {"signature", obj.signature},
    {"isBlacklisted", obj.isBlacklisted}
)

// ChatRoomInfo 序列化
JSON_SERIALIZE(ChatRoomInfo,
    {"roomId", obj.roomId},
    {"roomName", obj.roomName},
    {"description", obj.description},
    {"ownerId", obj.ownerId},
    {"memberIds", obj.memberIds},
    {"maxMembers", obj.maxMembers},
    {"createTime", obj.createTime}
)

// FileTransferInfo 序列化
JSON_SERIALIZE(FileTransferInfo,
    {"transferId", obj.transferId},
    {"fileName", obj.fileName},
    {"fileSize", obj.fileSize},
    {"fileMd5", obj.fileMd5},
    {"fromUserId", obj.fromUserId},
    {"toUserId", obj.toUserId},
    {"currentChunk", obj.currentChunk},
    {"totalChunks", obj.totalChunks},
    {"isSender", obj.isSender}
)

// ==================== 消息序列化器类 ====================

class MessageSerializer {
public:
    // ==================== 消息头序列化 ====================
    
    // 将消息头序列化为字节流
    static std::vector<uint8_t> serializeHeader(const MessageHeader& header) {
        std::vector<uint8_t> buffer(sizeof(MessageHeader));
        std::memcpy(buffer.data(), &header, sizeof(MessageHeader));
        return buffer;
    }
    
    // 从字节流反序列化消息头
    static MessageHeader deserializeHeader(const std::vector<uint8_t>& buffer) {
        if (buffer.size() < sizeof(MessageHeader)) {
            throw std::runtime_error("Buffer too small for MessageHeader");
        }
        
        MessageHeader header;
        std::memcpy(&header, buffer.data(), sizeof(MessageHeader));
        
        // 验证魔数
        if (header.magic != 0x12345678) {
            throw std::runtime_error("Invalid message magic number");
        }
        
        return header;
    }
    
    // ==================== JSON 消息体序列化 ====================
    
    // 将 JSON 对象序列化为字节流
    static std::vector<uint8_t> serializeJson(const json& j) {
        std::string jsonStr = j.dump();
        return std::vector<uint8_t>(jsonStr.begin(), jsonStr.end());
    }
    
    // 从字节流反序列化 JSON 对象
    static json deserializeJson(const std::vector<uint8_t>& buffer) {
        std::string jsonStr(buffer.begin(), buffer.end());
        return json::parse(jsonStr);
    }
    
    // ==================== 完整消息序列化 ====================
    
    // 创建完整的消息包（消息头 + 消息体）
    static std::vector<uint8_t> createMessage(MessageType type, const json& body, uint32_t sequence = 0) {
        MessageHeader header;
        header.type = type;
        header.sequence = sequence;
        header.timestamp = getCurrentTimestamp();
        
        // 序列化消息体
        std::vector<uint8_t> bodyData = serializeJson(body);
        header.bodyLength = static_cast<uint32_t>(bodyData.size());
        
        // 序列化消息头
        std::vector<uint8_t> headerData = serializeHeader(header);
        
        // 合并消息头和消息体
        std::vector<uint8_t> fullMessage;
        fullMessage.reserve(headerData.size() + bodyData.size());
        fullMessage.insert(fullMessage.end(), headerData.begin(), headerData.end());
        fullMessage.insert(fullMessage.end(), bodyData.begin(), bodyData.end());
        
        return fullMessage;
    }
    
    // ==================== 常用消息创建函数 ====================
    
    // 创建注册请求消息
    static std::vector<uint8_t> createRegisterRequest(
        const std::string& username, 
        const std::string& password,
        const std::string& nickname = ""
    ) {
        json body;
        body["username"] = username;
        body["password"] = password;
        body["nickname"] = nickname.empty() ? username : nickname;
        return createMessage(MessageType::MSG_REGISTER_REQUEST, body);
    }
    
    // 创建登录请求消息
    static std::vector<uint8_t> createLoginRequest(
        const std::string& username, 
        const std::string& password
    ) {
        json body;
        body["username"] = username;
        body["password"] = password;
        return createMessage(MessageType::MSG_LOGIN_REQUEST, body);
    }
    
    // 创建私聊消息
    static std::vector<uint8_t> createPrivateChat(
        uint64_t fromUserId,
        const std::string& fromUsername,
        uint64_t toUserId,
        const std::string& content
    ) {
        ChatMessage msg;
        msg.messageId = generateMessageId();
        msg.fromUserId = fromUserId;
        msg.fromUsername = fromUsername;
        msg.toUserId = toUserId;
        msg.content = content;
        msg.timestamp = getCurrentTimestamp();
        msg.isGroup = false;
        msg.isRead = false;
        
        return createMessage(MessageType::MSG_PRIVATE_CHAT, json(msg));
    }
    
    // 创建群聊消息
    static std::vector<uint8_t> createGroupChat(
        uint64_t fromUserId,
        const std::string& fromUsername,
        uint64_t roomId,
        const std::string& content
    ) {
        ChatMessage msg;
        msg.messageId = generateMessageId();
        msg.fromUserId = fromUserId;
        msg.fromUsername = fromUsername;
        msg.toUserId = roomId;
        msg.content = content;
        msg.timestamp = getCurrentTimestamp();
        msg.isGroup = true;
        msg.isRead = false;
        
        return createMessage(MessageType::MSG_GROUP_CHAT, json(msg));
    }
    
    // 创建响应消息
    static std::vector<uint8_t> createResponse(
        MessageType requestType,
        ResponseCode code,
        const std::string& message = "",
        const json& data = json::object()
    ) {
        // 根据请求类型确定响应类型
        MessageType responseType;
        switch (requestType) {
            case MessageType::MSG_REGISTER_REQUEST:
                responseType = MessageType::MSG_REGISTER_RESPONSE;
                break;
            case MessageType::MSG_LOGIN_REQUEST:
                responseType = MessageType::MSG_LOGIN_RESPONSE;
                break;
            case MessageType::MSG_LOGOUT_REQUEST:
                responseType = MessageType::MSG_LOGOUT_RESPONSE;
                break;
            default:
                responseType = MessageType::MSG_ERROR;
        }
        
        json body;
        body["code"] = code;
        body["message"] = message;
        body["data"] = data;
        
        return createMessage(responseType, body);
    }
    
    // ==================== 辅助函数 ====================
    
    // 生成唯一消息ID（简单实现，实际项目可能需要更复杂的算法）
    static uint64_t generateMessageId() {
        static std::atomic<uint64_t> idCounter(0);
        return getCurrentTimestamp() * 1000000 + (++idCounter);
    }
    
    // 生成唯一传输ID
    static std::string generateTransferId() {
        return "TX_" + std::to_string(getCurrentTimestamp()) + "_" + 
               std::to_string(rand() % 10000);
    }
};

// ==================== 消息解析器类 ====================

class MessageParser {
public:
    // 解析接收到的原始数据
    // 返回值：是否解析成功，以及解析出的消息类型和消息体
    static std::tuple<bool, MessageType, json> parseMessage(const std::vector<uint8_t>& data) {
        try {
            // 检查数据长度是否至少包含消息头
            if (data.size() < sizeof(MessageHeader)) {
                return {false, MessageType::MSG_UNKNOWN, json()};
            }
            
            // 解析消息头
            MessageHeader header;
            std::memcpy(&header, data.data(), sizeof(MessageHeader));
            
            // 验证魔数
            if (header.magic != 0x12345678) {
                return {false, MessageType::MSG_UNKNOWN, json()};
            }
            
            // 检查消息体长度
            if (data.size() < sizeof(MessageHeader) + header.bodyLength) {
                return {false, MessageType::MSG_UNKNOWN, json()};
            }
            
            // 解析消息体
            std::vector<uint8_t> bodyData(
                data.begin() + sizeof(MessageHeader),
                data.begin() + sizeof(MessageHeader) + header.bodyLength
            );
            
            json body = MessageSerializer::deserializeJson(bodyData);
            
            return {true, header.type, body};
            
        } catch (const std::exception& e) {
            // 解析失败
            return {false, MessageType::MSG_UNKNOWN, json()};
        }
    }
    
    // 检查数据是否包含完整的消息
    // 返回值：是否完整，以及完整消息的长度
    static std::tuple<bool, size_t> checkCompleteMessage(const std::vector<uint8_t>& buffer) {
        if (buffer.size() < sizeof(MessageHeader)) {
            return {false, 0};
        }
        
        MessageHeader header;
        std::memcpy(&header, buffer.data(), sizeof(MessageHeader));
        
        // 验证魔数
        if (header.magic != 0x12345678) {
            return {false, 0};
        }
        
        size_t totalSize = sizeof(MessageHeader) + header.bodyLength;
        
        if (buffer.size() >= totalSize) {
            return {true, totalSize};
        }
        
        return {false, totalSize};
    }
};

#endif // MESSAGE_SERIALIZER_H
