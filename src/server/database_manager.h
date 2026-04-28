/*
 * 局域网多人即时通讯系统 - 数据库管理类
 * 功能：封装 SQLite 数据库操作，提供用户、好友、消息等数据的持久化存储
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef DATABASE_MANAGER_H
#define DATABASE_MANAGER_H

#include <sqlite3.h>
#include <string>
#include <vector>
#include <mutex>
#include <memory>
#include <functional>
#include "../common/protocol.h"
#include "../common/logger.h"

// ==================== SQLite 语句封装 ====================

class SQLiteStatement {
private:
    sqlite3_stmt* m_stmt;
    sqlite3* m_db;
    int m_bindIndex;

public:
    SQLiteStatement(sqlite3* db, const std::string& sql)
        : m_stmt(nullptr), m_db(db), m_bindIndex(1) {
        int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &m_stmt, nullptr);
        if (rc != SQLITE_OK) {
            LOG_ERROR_F("Failed to prepare statement: %s", sqlite3_errmsg(db));
            throw std::runtime_error("Failed to prepare SQL statement");
        }
    }
    
    ~SQLiteStatement() {
        if (m_stmt) {
            sqlite3_finalize(m_stmt);
        }
    }
    
    // 禁止拷贝
    SQLiteStatement(const SQLiteStatement&) = delete;
    SQLiteStatement& operator=(const SQLiteStatement&) = delete;
    
    // 绑定参数
    SQLiteStatement& bind(int value) {
        sqlite3_bind_int(m_stmt, m_bindIndex++, value);
        return *this;
    }
    
    SQLiteStatement& bind(int64_t value) {
        sqlite3_bind_int64(m_stmt, m_bindIndex++, value);
        return *this;
    }
    
    SQLiteStatement& bind(double value) {
        sqlite3_bind_double(m_stmt, m_bindIndex++, value);
        return *this;
    }
    
    SQLiteStatement& bind(const std::string& value) {
        sqlite3_bind_text(m_stmt, m_bindIndex++, value.c_str(), -1, SQLITE_TRANSIENT);
        return *this;
    }
    
    SQLiteStatement& bind(const char* value) {
        if (value) {
            sqlite3_bind_text(m_stmt, m_bindIndex++, value, -1, SQLITE_TRANSIENT);
        } else {
            sqlite3_bind_null(m_stmt, m_bindIndex++);
        }
        return *this;
    }
    
    SQLiteStatement& bindNull() {
        sqlite3_bind_null(m_stmt, m_bindIndex++);
        return *this;
    }
    
    // 执行语句（返回最后插入的ID）
    int64_t executeInsert() {
        int rc = sqlite3_step(m_stmt);
        if (rc != SQLITE_DONE) {
            LOG_ERROR_F("Insert failed: %s", sqlite3_errmsg(m_db));
            return -1;
        }
        return sqlite3_last_insert_rowid(m_db);
    }
    
    // 执行语句（返回影响的行数）
    int executeUpdate() {
        int rc = sqlite3_step(m_stmt);
        if (rc != SQLITE_DONE) {
            LOG_ERROR_F("Update failed: %s", sqlite3_errmsg(m_db));
            return -1;
        }
        return sqlite3_changes(m_db);
    }
    
    // 执行查询
    bool step() {
        int rc = sqlite3_step(m_stmt);
        if (rc == SQLITE_ROW) {
            return true;
        }
        if (rc != SQLITE_DONE) {
            LOG_ERROR_F("Query failed: %s", sqlite3_errmsg(m_db));
        }
        return false;
    }
    
    // 获取列值
    int getInt(int col) {
        return sqlite3_column_int(m_stmt, col);
    }
    
    int64_t getInt64(int col) {
        return sqlite3_column_int64(m_stmt, col);
    }
    
    double getDouble(int col) {
        return sqlite3_column_double(m_stmt, col);
    }
    
    std::string getString(int col) {
        const unsigned char* text = sqlite3_column_text(m_stmt, col);
        return text ? reinterpret_cast<const char*>(text) : "";
    }
    
    // 重置语句，用于多次执行
    void reset() {
        sqlite3_reset(m_stmt);
        m_bindIndex = 1;
    }
};

// ==================== 数据库管理器类 ====================

class DatabaseManager {
private:
    sqlite3* m_db;
    std::string m_dbPath;
    mutable std::mutex m_mutex;
    bool m_initialized;

public:
    DatabaseManager() : m_db(nullptr), m_initialized(false) {}
    
    ~DatabaseManager() {
        close();
    }
    
    // 禁止拷贝
    DatabaseManager(const DatabaseManager&) = delete;
    DatabaseManager& operator=(const DatabaseManager&) = delete;
    
    // 打开数据库
    bool open(const std::string& dbPath) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        if (m_initialized) {
            return true;
        }
        
        int rc = sqlite3_open(dbPath.c_str(), &m_db);
        if (rc != SQLITE_OK) {
            LOG_ERROR_F("Cannot open database: %s", sqlite3_errmsg(m_db));
            sqlite3_close(m_db);
            m_db = nullptr;
            return false;
        }
        
        m_dbPath = dbPath;
        
        // 启用外键约束
        execute("PRAGMA foreign_keys = ON;");
        
        // 创建表
        if (!createTables()) {
            LOG_ERROR("Failed to create tables");
            sqlite3_close(m_db);
            m_db = nullptr;
            return false;
        }
        
        // 创建默认管理员账户
        createDefaultAdmin();
        
        m_initialized = true;
        LOG_INFO_F("Database opened successfully: %s", dbPath.c_str());
        
        return true;
    }
    
    // 关闭数据库
    void close() {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        if (m_db) {
            sqlite3_close(m_db);
            m_db = nullptr;
        }
        m_initialized = false;
    }
    
    // ==================== 用户管理 ====================
    
    // 创建用户（注册）
    int64_t createUser(
        const std::string& username,
        const std::string& passwordHash,
        const std::string& nickname = "",
        UserPermission permission = UserPermission::NORMAL
    ) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db, 
                "INSERT INTO users (username, password_hash, nickname, permission, status, create_time) "
                "VALUES (?, ?, ?, ?, ?, ?);"
            );
            
            stmt.bind(username)
                .bind(passwordHash)
                .bind(nickname.empty() ? username : nickname)
                .bind(static_cast<int>(permission))
                .bind(static_cast<int>(UserStatus::OFFLINE))
                .bind(static_cast<int64_t>(getCurrentTimestamp()));
            
            int64_t userId = stmt.executeInsert();
            
            if (userId > 0) {
                // 为新用户创建默认分组
                createDefaultGroups(userId);
                LOG_INFO_F("User created: %s (ID: %lld)", username.c_str(), userId);
            }
            
            return userId;
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to create user: %s", e.what());
            return -1;
        }
    }
    
    // 检查用户名是否存在
    bool usernameExists(const std::string& username) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "SELECT COUNT(*) FROM users WHERE username = ?;"
            );
            stmt.bind(username);
            
            if (stmt.step()) {
                return stmt.getInt(0) > 0;
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to check username: %s", e.what());
        }
        
        return false;
    }
    
    // 获取用户密码哈希
    std::string getUserPasswordHash(const std::string& username) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "SELECT password_hash FROM users WHERE username = ?;"
            );
            stmt.bind(username);
            
            if (stmt.step()) {
                return stmt.getString(0);
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to get user password: %s", e.what());
        }
        
        return "";
    }
    
    // 获取用户信息
    UserInfo getUserInfo(uint64_t userId) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        UserInfo user;
        user.userId = userId;
        
        try {
            SQLiteStatement stmt(m_db,
                "SELECT username, nickname, avatar, status, permission, last_login_time, signature "
                "FROM users WHERE id = ?;"
            );
            stmt.bind(static_cast<int64_t>(userId));
            
            if (stmt.step()) {
                user.username = stmt.getString(0);
                user.nickname = stmt.getString(1);
                user.avatar = stmt.getString(2);
                user.status = static_cast<UserStatus>(stmt.getInt(3));
                user.permission = static_cast<UserPermission>(stmt.getInt(4));
                user.lastLoginTime = static_cast<uint64_t>(stmt.getInt64(5));
                user.signature = stmt.getString(6);
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to get user info: %s", e.what());
        }
        
        return user;
    }
    
    // 根据用户名获取用户ID
    uint64_t getUserIdByUsername(const std::string& username) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "SELECT id FROM users WHERE username = ?;"
            );
            stmt.bind(username);
            
            if (stmt.step()) {
                return static_cast<uint64_t>(stmt.getInt64(0));
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to get user ID: %s", e.what());
        }
        
        return 0;
    }
    
    // 更新用户登录时间
    bool updateUserLoginTime(uint64_t userId) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "UPDATE users SET last_login_time = ?, status = ? WHERE id = ?;"
            );
            stmt.bind(static_cast<int64_t>(getCurrentTimestamp()))
                .bind(static_cast<int>(UserStatus::ONLINE))
                .bind(static_cast<int64_t>(userId));
            
            return stmt.executeUpdate() > 0;
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to update login time: %s", e.what());
        }
        
        return false;
    }
    
    // 更新用户状态
    bool updateUserStatus(uint64_t userId, UserStatus status) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "UPDATE users SET status = ? WHERE id = ?;"
            );
            stmt.bind(static_cast<int>(status))
                .bind(static_cast<int64_t>(userId));
            
            return stmt.executeUpdate() > 0;
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to update user status: %s", e.what());
        }
        
        return false;
    }
    
    // 检查用户权限
    bool checkUserPermission(uint64_t userId, UserPermission requiredPermission) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "SELECT permission FROM users WHERE id = ?;"
            );
            stmt.bind(static_cast<int64_t>(userId));
            
            if (stmt.step()) {
                UserPermission userPerm = static_cast<UserPermission>(stmt.getInt(0));
                return static_cast<int>(userPerm) >= static_cast<int>(requiredPermission);
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to check permission: %s", e.what());
        }
        
        return false;
    }
    
    // ==================== 好友管理 ====================
    
    // 添加好友
    bool addFriend(uint64_t userId, uint64_t friendId, const std::string& groupName = "我的好友") {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            // 检查分组是否存在，不存在则创建
            int64_t groupId = getOrCreateGroup(userId, groupName);
            if (groupId < 0) return false;
            
            SQLiteStatement stmt(m_db,
                "INSERT INTO friends (user_id, friend_id, group_id, create_time) "
                "VALUES (?, ?, ?, ?);"
            );
            stmt.bind(static_cast<int64_t>(userId))
                .bind(static_cast<int64_t>(friendId))
                .bind(groupId)
                .bind(static_cast<int64_t>(getCurrentTimestamp()));
            
            return stmt.executeInsert() > 0;
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to add friend: %s", e.what());
        }
        
        return false;
    }
    
    // 删除好友
    bool deleteFriend(uint64_t userId, uint64_t friendId) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "DELETE FROM friends WHERE user_id = ? AND friend_id = ?;"
            );
            stmt.bind(static_cast<int64_t>(userId))
                .bind(static_cast<int64_t>(friendId));
            
            return stmt.executeUpdate() > 0;
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to delete friend: %s", e.what());
        }
        
        return false;
    }
    
    // 获取好友列表
    std::vector<FriendInfo> getFriendList(uint64_t userId) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        std::vector<FriendInfo> friends;
        
        try {
            SQLiteStatement stmt(m_db,
                "SELECT f.friend_id, g.group_name, u.nickname, u.status, u.avatar, u.signature "
                "FROM friends f "
                "JOIN friend_groups g ON f.group_id = g.id "
                "JOIN users u ON f.friend_id = u.id "
                "WHERE f.user_id = ?;"
            );
            stmt.bind(static_cast<int64_t>(userId));
            
            while (stmt.step()) {
                FriendInfo info;
                info.userId = static_cast<uint64_t>(stmt.getInt64(0));
                info.groupName = stmt.getString(1);
                info.nickname = stmt.getString(2);
                info.status = static_cast<UserStatus>(stmt.getInt(3));
                info.avatar = stmt.getString(4);
                info.signature = stmt.getString(5);
                info.isBlacklisted = false;
                
                friends.push_back(info);
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to get friend list: %s", e.what());
        }
        
        return friends;
    }
    
    // 检查是否为好友
    bool isFriend(uint64_t userId, uint64_t friendId) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "SELECT COUNT(*) FROM friends WHERE user_id = ? AND friend_id = ?;"
            );
            stmt.bind(static_cast<int64_t>(userId))
                .bind(static_cast<int64_t>(friendId));
            
            if (stmt.step()) {
                return stmt.getInt(0) > 0;
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to check friend: %s", e.what());
        }
        
        return false;
    }
    
    // ==================== 黑名单管理 ====================
    
    // 添加到黑名单
    bool addToBlacklist(uint64_t userId, uint64_t targetId) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "INSERT OR REPLACE INTO blacklist (user_id, blocked_user_id, create_time) "
                "VALUES (?, ?, ?);"
            );
            stmt.bind(static_cast<int64_t>(userId))
                .bind(static_cast<int64_t>(targetId))
                .bind(static_cast<int64_t>(getCurrentTimestamp()));
            
            return stmt.executeInsert() > 0;
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to add to blacklist: %s", e.what());
        }
        
        return false;
    }
    
    // 从黑名单移除
    bool removeFromBlacklist(uint64_t userId, uint64_t targetId) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "DELETE FROM blacklist WHERE user_id = ? AND blocked_user_id = ?;"
            );
            stmt.bind(static_cast<int64_t>(userId))
                .bind(static_cast<int64_t>(targetId));
            
            return stmt.executeUpdate() > 0;
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to remove from blacklist: %s", e.what());
        }
        
        return false;
    }
    
    // 检查是否在黑名单中
    bool isInBlacklist(uint64_t userId, uint64_t targetId) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "SELECT COUNT(*) FROM blacklist WHERE user_id = ? AND blocked_user_id = ?;"
            );
            stmt.bind(static_cast<int64_t>(userId))
                .bind(static_cast<int64_t>(targetId));
            
            if (stmt.step()) {
                return stmt.getInt(0) > 0;
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to check blacklist: %s", e.what());
        }
        
        return false;
    }
    
    // ==================== 聊天记录管理 ====================
    
    // 保存聊天消息
    int64_t saveMessage(const ChatMessage& message) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "INSERT INTO chat_messages (from_user_id, to_user_id, content, timestamp, is_group, is_read) "
                "VALUES (?, ?, ?, ?, ?, ?);"
            );
            stmt.bind(static_cast<int64_t>(message.fromUserId))
                .bind(static_cast<int64_t>(message.toUserId))
                .bind(message.content)
                .bind(static_cast<int64_t>(message.timestamp))
                .bind(message.isGroup ? 1 : 0)
                .bind(message.isRead ? 1 : 0);
            
            return stmt.executeInsert();
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to save message: %s", e.what());
        }
        
        return -1;
    }
    
    // 获取私聊历史记录
    std::vector<ChatMessage> getPrivateChatHistory(
        uint64_t user1Id, 
        uint64_t user2Id,
        uint64_t startTime = 0,
        uint64_t endTime = 0,
        int limit = 100
    ) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        std::vector<ChatMessage> messages;
        
        try {
            std::string sql = 
                "SELECT m.id, m.from_user_id, u.username, m.to_user_id, m.content, m.timestamp, m.is_group, m.is_read "
                "FROM chat_messages m "
                "JOIN users u ON m.from_user_id = u.id "
                "WHERE ((m.from_user_id = ? AND m.to_user_id = ?) OR (m.from_user_id = ? AND m.to_user_id = ?)) "
                "AND m.is_group = 0 ";
            
            if (startTime > 0) {
                sql += "AND m.timestamp >= ? ";
            }
            if (endTime > 0) {
                sql += "AND m.timestamp <= ? ";
            }
            
            sql += "ORDER BY m.timestamp DESC LIMIT ?;";
            
            SQLiteStatement stmt(m_db, sql);
            stmt.bind(static_cast<int64_t>(user1Id))
                .bind(static_cast<int64_t>(user2Id))
                .bind(static_cast<int64_t>(user2Id))
                .bind(static_cast<int64_t>(user1Id));
            
            if (startTime > 0) {
                stmt.bind(static_cast<int64_t>(startTime));
            }
            if (endTime > 0) {
                stmt.bind(static_cast<int64_t>(endTime));
            }
            stmt.bind(limit);
            
            while (stmt.step()) {
                ChatMessage msg;
                msg.messageId = static_cast<uint64_t>(stmt.getInt64(0));
                msg.fromUserId = static_cast<uint64_t>(stmt.getInt64(1));
                msg.fromUsername = stmt.getString(2);
                msg.toUserId = static_cast<uint64_t>(stmt.getInt64(3));
                msg.content = stmt.getString(4);
                msg.timestamp = static_cast<uint64_t>(stmt.getInt64(5));
                msg.isGroup = stmt.getInt(6) != 0;
                msg.isRead = stmt.getInt(7) != 0;
                
                messages.push_back(msg);
            }
            
            // 反转顺序（按时间正序）
            std::reverse(messages.begin(), messages.end());
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to get chat history: %s", e.what());
        }
        
        return messages;
    }
    
    // ==================== 离线消息管理 ====================
    
    // 保存离线消息
    bool saveOfflineMessage(uint64_t userId, const ChatMessage& message) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "INSERT INTO offline_messages (user_id, message_id, create_time) "
                "VALUES (?, ?, ?);"
            );
            stmt.bind(static_cast<int64_t>(userId))
                .bind(static_cast<int64_t>(message.messageId))
                .bind(static_cast<int64_t>(getCurrentTimestamp()));
            
            return stmt.executeInsert() > 0;
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to save offline message: %s", e.what());
        }
        
        return false;
    }
    
    // 获取离线消息
    std::vector<ChatMessage> getOfflineMessages(uint64_t userId, bool deleteAfterGet = true) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        std::vector<ChatMessage> messages;
        
        try {
            SQLiteStatement stmt(m_db,
                "SELECT m.id, m.from_user_id, u.username, m.to_user_id, m.content, m.timestamp, m.is_group, m.is_read "
                "FROM offline_messages om "
                "JOIN chat_messages m ON om.message_id = m.id "
                "JOIN users u ON m.from_user_id = u.id "
                "WHERE om.user_id = ? "
                "ORDER BY m.timestamp ASC;"
            );
            stmt.bind(static_cast<int64_t>(userId));
            
            while (stmt.step()) {
                ChatMessage msg;
                msg.messageId = static_cast<uint64_t>(stmt.getInt64(0));
                msg.fromUserId = static_cast<uint64_t>(stmt.getInt64(1));
                msg.fromUsername = stmt.getString(2);
                msg.toUserId = static_cast<uint64_t>(stmt.getInt64(3));
                msg.content = stmt.getString(4);
                msg.timestamp = static_cast<uint64_t>(stmt.getInt64(5));
                msg.isGroup = stmt.getInt(6) != 0;
                msg.isRead = stmt.getInt(7) != 0;
                
                messages.push_back(msg);
            }
            
            // 删除已获取的离线消息
            if (deleteAfterGet && !messages.empty()) {
                SQLiteStatement deleteStmt(m_db,
                    "DELETE FROM offline_messages WHERE user_id = ?;"
                );
                deleteStmt.bind(static_cast<int64_t>(userId));
                deleteStmt.executeUpdate();
                
                LOG_INFO_F("Retrieved and deleted %zu offline messages for user %lld",
                          messages.size(), userId);
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to get offline messages: %s", e.what());
        }
        
        return messages;
    }
    
    // 检查是否有离线消息
    bool hasOfflineMessages(uint64_t userId) {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        try {
            SQLiteStatement stmt(m_db,
                "SELECT COUNT(*) FROM offline_messages WHERE user_id = ?;"
            );
            stmt.bind(static_cast<int64_t>(userId));
            
            if (stmt.step()) {
                return stmt.getInt(0) > 0;
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to check offline messages: %s", e.what());
        }
        
        return false;
    }

private:
    // 执行SQL语句
    bool execute(const std::string& sql) {
        char* errMsg = nullptr;
        int rc = sqlite3_exec(m_db, sql.c_str(), nullptr, nullptr, &errMsg);
        
        if (rc != SQLITE_OK) {
            LOG_ERROR_F("SQL error: %s", errMsg);
            sqlite3_free(errMsg);
            return false;
        }
        
        return true;
    }
    
    // 创建表
    bool createTables() {
        // 用户表
        const char* usersTable = R"(
            CREATE TABLE IF NOT EXISTS users (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                username TEXT UNIQUE NOT NULL,
                password_hash TEXT NOT NULL,
                nickname TEXT,
                avatar TEXT,
                status INTEGER DEFAULT 0,
                permission INTEGER DEFAULT 1,
                last_login_time INTEGER DEFAULT 0,
                create_time INTEGER NOT NULL,
                signature TEXT DEFAULT ''
            );
        )";
        
        // 好友分组表
        const char* groupsTable = R"(
            CREATE TABLE IF NOT EXISTS friend_groups (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                user_id INTEGER NOT NULL,
                group_name TEXT NOT NULL,
                sort_order INTEGER DEFAULT 0,
                create_time INTEGER NOT NULL,
                UNIQUE(user_id, group_name),
                FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
            );
        )";
        
        // 好友关系表
        const char* friendsTable = R"(
            CREATE TABLE IF NOT EXISTS friends (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                user_id INTEGER NOT NULL,
                friend_id INTEGER NOT NULL,
                group_id INTEGER,
                create_time INTEGER NOT NULL,
                UNIQUE(user_id, friend_id),
                FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,
                FOREIGN KEY (friend_id) REFERENCES users(id) ON DELETE CASCADE,
                FOREIGN KEY (group_id) REFERENCES friend_groups(id) ON DELETE SET NULL
            );
        )";
        
        // 黑名单表
        const char* blacklistTable = R"(
            CREATE TABLE IF NOT EXISTS blacklist (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                user_id INTEGER NOT NULL,
                blocked_user_id INTEGER NOT NULL,
                create_time INTEGER NOT NULL,
                UNIQUE(user_id, blocked_user_id),
                FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,
                FOREIGN KEY (blocked_user_id) REFERENCES users(id) ON DELETE CASCADE
            );
        )";
        
        // 聊天室表
        const char* chatRoomsTable = R"(
            CREATE TABLE IF NOT EXISTS chat_rooms (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                room_name TEXT NOT NULL,
                description TEXT,
                owner_id INTEGER NOT NULL,
                max_members INTEGER DEFAULT 100,
                create_time INTEGER NOT NULL,
                FOREIGN KEY (owner_id) REFERENCES users(id) ON DELETE CASCADE
            );
        )";
        
        // 聊天室成员表
        const char* roomMembersTable = R"(
            CREATE TABLE IF NOT EXISTS chat_room_members (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                room_id INTEGER NOT NULL,
                user_id INTEGER NOT NULL,
                join_time INTEGER NOT NULL,
                UNIQUE(room_id, user_id),
                FOREIGN KEY (room_id) REFERENCES chat_rooms(id) ON DELETE CASCADE,
                FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
            );
        )";
        
        // 聊天消息表
        const char* messagesTable = R"(
            CREATE TABLE IF NOT EXISTS chat_messages (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                from_user_id INTEGER NOT NULL,
                to_user_id INTEGER NOT NULL,
                content TEXT NOT NULL,
                timestamp INTEGER NOT NULL,
                is_group INTEGER DEFAULT 0,
                is_read INTEGER DEFAULT 0,
                FOREIGN KEY (from_user_id) REFERENCES users(id),
                FOREIGN KEY (to_user_id) REFERENCES users(id)
            );
        )";
        
        // 离线消息表
        const char* offlineMessagesTable = R"(
            CREATE TABLE IF NOT EXISTS offline_messages (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                user_id INTEGER NOT NULL,
                message_id INTEGER NOT NULL,
                create_time INTEGER NOT NULL,
                FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,
                FOREIGN KEY (message_id) REFERENCES chat_messages(id) ON DELETE CASCADE
            );
        )";
        
        // 创建索引
        const char* createIndexes[] = {
            "CREATE INDEX IF NOT EXISTS idx_users_username ON users(username);",
            "CREATE INDEX IF NOT EXISTS idx_friends_user ON friends(user_id);",
            "CREATE INDEX IF NOT EXISTS idx_blacklist_user ON blacklist(user_id);",
            "CREATE INDEX IF NOT EXISTS idx_messages_from ON chat_messages(from_user_id);",
            "CREATE INDEX IF NOT EXISTS idx_messages_to ON chat_messages(to_user_id);",
            "CREATE INDEX IF NOT EXISTS idx_messages_timestamp ON chat_messages(timestamp);",
            "CREATE INDEX IF NOT EXISTS idx_offline_user ON offline_messages(user_id);",
            nullptr
        };
        
        // 执行建表语句
        if (!execute(usersTable)) return false;
        if (!execute(groupsTable)) return false;
        if (!execute(friendsTable)) return false;
        if (!execute(blacklistTable)) return false;
        if (!execute(chatRoomsTable)) return false;
        if (!execute(roomMembersTable)) return false;
        if (!execute(messagesTable)) return false;
        if (!execute(offlineMessagesTable)) return false;
        
        // 创建索引
        for (int i = 0; createIndexes[i] != nullptr; ++i) {
            execute(createIndexes[i]);
        }
        
        LOG_INFO("All tables created successfully");
        return true;
    }
    
    // 创建默认分组
    bool createDefaultGroups(uint64_t userId) {
        int64_t now = static_cast<int64_t>(getCurrentTimestamp());
        
        try {
            SQLiteStatement stmt(m_db,
                "INSERT INTO friend_groups (user_id, group_name, sort_order, create_time) "
                "VALUES (?, ?, ?, ?);"
            );
            
            // 默认分组：我的好友
            stmt.bind(static_cast<int64_t>(userId))
                .bind("我的好友")
                .bind(0)
                .bind(now);
            stmt.executeInsert();
            stmt.reset();
            
            // 家人
            stmt.bind(static_cast<int64_t>(userId))
                .bind("家人")
                .bind(1)
                .bind(now);
            stmt.executeInsert();
            stmt.reset();
            
            // 同事
            stmt.bind(static_cast<int64_t>(userId))
                .bind("同事")
                .bind(2)
                .bind(now);
            stmt.executeInsert();
            
            return true;
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to create default groups: %s", e.what());
        }
        
        return false;
    }
    
    // 获取或创建分组
    int64_t getOrCreateGroup(uint64_t userId, const std::string& groupName) {
        try {
            // 先尝试获取
            SQLiteStatement selectStmt(m_db,
                "SELECT id FROM friend_groups WHERE user_id = ? AND group_name = ?;"
            );
            selectStmt.bind(static_cast<int64_t>(userId))
                .bind(groupName);
            
            if (selectStmt.step()) {
                return selectStmt.getInt64(0);
            }
            
            // 不存在则创建
            SQLiteStatement insertStmt(m_db,
                "INSERT INTO friend_groups (user_id, group_name, sort_order, create_time) "
                "VALUES (?, ?, 0, ?);"
            );
            insertStmt.bind(static_cast<int64_t>(userId))
                .bind(groupName)
                .bind(static_cast<int64_t>(getCurrentTimestamp()));
            
            return insertStmt.executeInsert();
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to get or create group: %s", e.what());
        }
        
        return -1;
    }
    
    // 创建默认管理员账户
    void createDefaultAdmin() {
        // 检查是否已有管理员
        try {
            SQLiteStatement stmt(m_db,
                "SELECT COUNT(*) FROM users WHERE permission >= ?;"
            );
            stmt.bind(static_cast<int>(UserPermission::ADMIN));
            
            if (stmt.step() && stmt.getInt(0) > 0) {
                return; // 已有管理员
            }
            
            // 创建默认管理员：admin / admin123
            // 注意：实际使用时应该修改密码，这里使用简单的哈希
            const std::string defaultPasswordHash = "e10adc3949ba59abbe56e057f20f883e"; // "123456"的MD5
            
            SQLiteStatement insertStmt(m_db,
                "INSERT INTO users (username, password_hash, nickname, permission, status, create_time) "
                "VALUES (?, ?, ?, ?, ?, ?);"
            );
            insertStmt.bind("admin")
                .bind(defaultPasswordHash)
                .bind("系统管理员")
                .bind(static_cast<int>(UserPermission::SUPER_ADMIN))
                .bind(static_cast<int>(UserStatus::OFFLINE))
                .bind(static_cast<int64_t>(getCurrentTimestamp()));
            
            int64_t adminId = insertStmt.executeInsert();
            
            if (adminId > 0) {
                LOG_INFO("Default admin account created: admin / 123456");
            }
        }
        catch (const std::exception& e) {
            LOG_ERROR_F("Failed to create default admin: %s", e.what());
        }
    }
};

#endif // DATABASE_MANAGER_H
