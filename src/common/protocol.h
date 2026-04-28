/*
 * 局域网多人即时通讯系统 - 通信协议定义
 * 功能：定义客户端与服务端之间的通信协议和消息格式
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <string>
#include <vector>
#include <cstdint>
#include <cstring>

// ==================== 常量定义 ====================

// 服务端默认端口
constexpr uint16_t DEFAULT_PORT = 8888;

// 最大消息长度
constexpr uint32_t MAX_MESSAGE_SIZE = 1024 * 1024; // 1MB

// 文件传输相关
constexpr uint32_t FILE_CHUNK_SIZE = 64 * 1024; // 64KB 每个文件块
constexpr uint32_t MAX_FILE_SIZE = 100 * 1024 * 1024; // 100MB 最大文件大小

// 缓冲区大小
constexpr uint32_t BUFFER_SIZE = 4096;

// 用户名和密码限制
constexpr uint32_t MAX_USERNAME_LEN = 32;
constexpr uint32_t MAX_PASSWORD_LEN = 32;

// ==================== 消息类型枚举 ====================
enum class MessageType : uint32_t {
    // 基础消息
    MSG_UNKNOWN = 0,
    
    // 用户认证相关
    MSG_REGISTER_REQUEST = 100,      // 注册请求
    MSG_REGISTER_RESPONSE = 101,     // 注册响应
    MSG_LOGIN_REQUEST = 102,         // 登录请求
    MSG_LOGIN_RESPONSE = 103,        // 登录响应
    MSG_LOGOUT_REQUEST = 104,        // 登出请求
    MSG_LOGOUT_RESPONSE = 105,       // 登出响应
    
    // 用户状态相关
    MSG_USER_ONLINE = 200,           // 用户上线通知
    MSG_USER_OFFLINE = 201,          // 用户下线通知
    MSG_GET_ONLINE_USERS = 202,      // 获取在线用户列表
    MSG_ONLINE_USERS_LIST = 203,     // 在线用户列表响应
    
    // 好友管理相关
    MSG_ADD_FRIEND_REQUEST = 300,    // 添加好友请求
    MSG_ADD_FRIEND_RESPONSE = 301,   // 添加好友响应
    MSG_DELETE_FRIEND = 302,         // 删除好友
    MSG_GET_FRIEND_LIST = 303,       // 获取好友列表
    MSG_FRIEND_LIST = 304,           // 好友列表响应
    MSG_CREATE_GROUP = 305,          // 创建分组
    MSG_DELETE_GROUP = 306,          // 删除分组
    MSG_MOVE_FRIEND_TO_GROUP = 307,  // 移动好友到分组
    MSG_ADD_TO_BLACKLIST = 308,      // 添加到黑名单
    MSG_REMOVE_FROM_BLACKLIST = 309, // 从黑名单移除
    MSG_GET_BLACKLIST = 310,          // 获取黑名单
    MSG_BLACKLIST = 311,              // 黑名单响应
    
    // 私聊消息
    MSG_PRIVATE_CHAT = 400,          // 私聊消息
    MSG_PRIVATE_CHAT_ACK = 401,      // 私聊消息确认
    
    // 群聊消息
    MSG_GROUP_CHAT = 450,            // 群聊消息
    MSG_GROUP_CHAT_ACK = 451,        // 群聊消息确认
    MSG_CREATE_CHATROOM = 452,       // 创建聊天室
    MSG_JOIN_CHATROOM = 453,         // 加入聊天室
    MSG_LEAVE_CHATROOM = 454,        // 离开聊天室
    MSG_GET_CHATROOM_LIST = 455,     // 获取聊天室列表
    MSG_CHATROOM_LIST = 456,         // 聊天室列表响应
    
    // 离线消息
    MSG_GET_OFFLINE_MESSAGES = 500,  // 获取离线消息
    MSG_OFFLINE_MESSAGES = 501,      // 离线消息响应
    MSG_OFFLINE_MESSAGE_NOTIFY = 502, // 离线消息通知
    
    // 文件传输
    MSG_FILE_SEND_REQUEST = 600,     // 文件发送请求
    MSG_FILE_SEND_RESPONSE = 601,    // 文件发送响应（接受/拒绝）
    MSG_FILE_DATA = 602,              // 文件数据块
    MSG_FILE_DATA_ACK = 603,          // 文件数据块确认
    MSG_FILE_TRANSFER_COMPLETE = 604, // 文件传输完成
    MSG_FILE_TRANSFER_ERROR = 605,    // 文件传输错误
    
    // 聊天记录
    MSG_GET_HISTORY = 700,            // 获取聊天记录
    MSG_HISTORY_RESPONSE = 701,       // 聊天记录响应
    
    // 权限管理
    MSG_SET_USER_PERMISSION = 800,    // 设置用户权限
    MSG_GET_USER_PERMISSION = 801,    // 获取用户权限
    MSG_BAN_USER = 802,               // 封禁用户
    MSG_UNBAN_USER = 803,             // 解封用户
    
    // 心跳包
    MSG_HEARTBEAT = 900,              // 心跳请求
    MSG_HEARTBEAT_ACK = 901,          // 心跳响应
    
    // 错误响应
    MSG_ERROR = 999                    // 错误消息
};

// ==================== 响应状态码 ====================
enum class ResponseCode : uint32_t {
    SUCCESS = 0,                    // 成功
    
    // 用户认证相关错误
    ERR_USERNAME_EXISTS = 1001,     // 用户名已存在
    ERR_USER_NOT_FOUND = 1002,       // 用户不存在
    ERR_PASSWORD_WRONG = 1003,       // 密码错误
    ERR_USER_ALREADY_ONLINE = 1004,  // 用户已在线
    ERR_USER_NOT_LOGIN = 1005,       // 用户未登录
    ERR_USER_BANNED = 1006,          // 用户被封禁
    
    // 好友管理相关错误
    ERR_FRIEND_ALREADY_EXISTS = 2001, // 好友已存在
    ERR_FRIEND_NOT_FOUND = 2002,       // 好友不存在
    ERR_GROUP_NOT_FOUND = 2003,         // 分组不存在
    ERR_GROUP_ALREADY_EXISTS = 2004,    // 分组已存在
    ERR_CANNOT_ADD_SELF = 2005,         // 不能添加自己为好友
    
    // 消息相关错误
    ERR_MESSAGE_TOO_LONG = 3001,        // 消息过长
    ERR_TARGET_OFFLINE = 3002,           // 目标用户离线
    ERR_TARGET_NOT_FOUND = 3003,         // 目标用户不存在
    ERR_IN_BLACKLIST = 3004,             // 在对方黑名单中
    
    // 文件传输错误
    ERR_FILE_TOO_LARGE = 4001,           // 文件过大
    ERR_FILE_NOT_FOUND = 4002,            // 文件不存在
    ERR_FILE_READ_ERROR = 4003,           // 文件读取错误
    ERR_FILE_WRITE_ERROR = 4004,          // 文件写入错误
    ERR_TRANSFER_CANCELLED = 4005,        // 传输被取消
    
    // 权限错误
    ERR_PERMISSION_DENIED = 5001,        // 权限不足
    
    // 通用错误
    ERR_UNKNOWN = 9999                    // 未知错误
};

// ==================== 用户权限级别 ====================
enum class UserPermission : uint32_t {
    GUEST = 0,        // 访客（未登录）
    NORMAL = 1,       // 普通用户
    VIP = 2,          // VIP用户
    ADMIN = 3,        // 管理员
    SUPER_ADMIN = 4   // 超级管理员
};

// ==================== 用户状态 ====================
enum class UserStatus : uint32_t {
    OFFLINE = 0,      // 离线
    ONLINE = 1,       // 在线
    AWAY = 2,         // 离开
    BUSY = 3,         // 忙碌
    DO_NOT_DISTURB = 4 // 勿扰
};

// ==================== 消息头定义 ====================
// 注意：消息头采用固定大小，便于网络传输
#pragma pack(push, 1)
struct MessageHeader {
    uint32_t magic;           // 魔数，用于验证消息格式 (0x12345678)
    uint32_t version;         // 协议版本
    MessageType type;         // 消息类型
    uint32_t bodyLength;      // 消息体长度
    uint32_t sequence;        // 消息序列号（用于请求响应匹配）
    uint64_t timestamp;       // 时间戳（毫秒）
    uint32_t reserved[4];     // 保留字段
    
    MessageHeader() : 
        magic(0x12345678), 
        version(1), 
        type(MessageType::MSG_UNKNOWN), 
        bodyLength(0), 
        sequence(0), 
        timestamp(0) {
        memset(reserved, 0, sizeof(reserved));
    }
};
#pragma pack(pop)

// ==================== 用户信息结构 ====================
struct UserInfo {
    uint64_t userId;           // 用户ID
    std::string username;      // 用户名
    std::string nickname;      // 昵称
    std::string avatar;        // 头像路径
    UserStatus status;         // 在线状态
    UserPermission permission; // 权限级别
    uint64_t lastLoginTime;    // 最后登录时间
    std::string signature;     // 个性签名
    
    UserInfo() : 
        userId(0), 
        status(UserStatus::OFFLINE), 
        permission(UserPermission::NORMAL), 
        lastLoginTime(0) {}
};

// ==================== 消息内容结构 ====================
struct ChatMessage {
    uint64_t messageId;        // 消息ID
    uint64_t fromUserId;       // 发送者ID
    std::string fromUsername;  // 发送者用户名
    uint64_t toUserId;         // 接收者ID（私聊）或 聊天室ID（群聊）
    std::string content;       // 消息内容
    uint64_t timestamp;        // 发送时间
    bool isGroup;              // 是否为群聊
    bool isRead;               // 是否已读
    
    ChatMessage() : 
        messageId(0), 
        fromUserId(0), 
        toUserId(0), 
        timestamp(0), 
        isGroup(false), 
        isRead(false) {}
};

// ==================== 好友信息结构 ====================
struct FriendInfo {
    uint64_t userId;           // 用户ID
    std::string username;      // 用户名
    std::string nickname;      // 昵称
    std::string groupName;     // 所在分组名称
    UserStatus status;         // 在线状态
    std::string avatar;        // 头像路径
    std::string signature;     // 个性签名
    bool isBlacklisted;        // 是否在黑名单中
    
    FriendInfo() : 
        userId(0), 
        status(UserStatus::OFFLINE), 
        isBlacklisted(false) {}
};

// ==================== 聊天室信息结构 ====================
struct ChatRoomInfo {
    uint64_t roomId;           // 聊天室ID
    std::string roomName;      // 聊天室名称
    std::string description;   // 描述
    uint64_t ownerId;          // 创建者ID
    std::vector<uint64_t> memberIds; // 成员ID列表
    uint32_t maxMembers;       // 最大成员数
    uint64_t createTime;       // 创建时间
    
    ChatRoomInfo() : 
        roomId(0), 
        ownerId(0), 
        maxMembers(100), 
        createTime(0) {}
};

// ==================== 文件传输信息结构 ====================
struct FileTransferInfo {
    std::string transferId;    // 传输ID
    std::string fileName;      // 文件名
    uint64_t fileSize;         // 文件大小
    std::string fileMd5;       // 文件MD5校验
    uint64_t fromUserId;       // 发送者ID
    uint64_t toUserId;         // 接收者ID
    uint32_t currentChunk;     // 当前块编号
    uint32_t totalChunks;      // 总块数
    bool isSender;             // 是否为发送方
    
    FileTransferInfo() : 
        fileSize(0), 
        fromUserId(0), 
        toUserId(0), 
        currentChunk(0), 
        totalChunks(0), 
        isSender(false) {}
};

// ==================== 辅助函数 ====================

// 获取当前时间戳（毫秒）
inline uint64_t getCurrentTimestamp() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(
        system_clock::now().time_since_epoch()
    ).count();
}

// 消息类型转字符串
inline std::string messageTypeToString(MessageType type) {
    switch (type) {
        case MessageType::MSG_REGISTER_REQUEST: return "REGISTER_REQUEST";
        case MessageType::MSG_LOGIN_REQUEST: return "LOGIN_REQUEST";
        case MessageType::MSG_PRIVATE_CHAT: return "PRIVATE_CHAT";
        case MessageType::MSG_GROUP_CHAT: return "GROUP_CHAT";
        case MessageType::MSG_FILE_SEND_REQUEST: return "FILE_SEND_REQUEST";
        default: return "UNKNOWN";
    }
}

// 响应码转字符串
inline std::string responseCodeToString(ResponseCode code) {
    switch (code) {
        case ResponseCode::SUCCESS: return "SUCCESS";
        case ResponseCode::ERR_USERNAME_EXISTS: return "USERNAME_EXISTS";
        case ResponseCode::ERR_PASSWORD_WRONG: return "PASSWORD_WRONG";
        case ResponseCode::ERR_PERMISSION_DENIED: return "PERMISSION_DENIED";
        default: return "UNKNOWN_ERROR";
    }
}

// 用户权限转字符串
inline std::string permissionToString(UserPermission perm) {
    switch (perm) {
        case UserPermission::GUEST: return "GUEST";
        case UserPermission::NORMAL: return "NORMAL";
        case UserPermission::VIP: return "VIP";
        case UserPermission::ADMIN: return "ADMIN";
        case UserPermission::SUPER_ADMIN: return "SUPER_ADMIN";
        default: return "UNKNOWN";
    }
}

#endif // PROTOCOL_H
