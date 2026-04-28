/*
 * 局域网多人即时通讯系统 - 命令行客户端
 * 功能：提供命令行界面，让用户可以交互使用即时通讯功能
 * 作者：课程作业项目
 * 日期：2024
 */

#include <iostream>
#include <string>
#include <thread>
#include <atomic>
#include <csignal>
#include <conio.h>

#include "client_manager.h"
#include "../common/logger.h"

// 全局变量
std::shared_ptr<ClientManager> g_clientManager;
std::atomic<bool> g_running(true);
std::atomic<bool> g_loggedIn(false);
UserInfo g_currentUser;

// 信号处理
void signalHandler(int signal) {
    if (signal == SIGINT) {
        std::cout << "\n正在退出..." << std::endl;
        g_running = false;
    }
}

// ==================== 辅助函数 ====================

// 清除输入缓冲区
void clearInputBuffer() {
    std::cin.clear();
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
}

// 读取密码（不显示输入）
std::string readPassword() {
    std::string password;
    char ch;
    
    while (true) {
        ch = _getch();
        if (ch == '\r') { // 回车键
            std::cout << std::endl;
            break;
        }
        if (ch == '\b') { // 退格键
            if (!password.empty()) {
                password.pop_back();
                std::cout << "\b \b";
            }
        } else {
            password.push_back(ch);
            std::cout << '*';
        }
    }
    
    return password;
}

// ==================== 打印菜单 ====================

void printMainMenu() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "  局域网多人即时通讯系统 - 客户端" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "\n请选择操作：" << std::endl;
    std::cout << "  1. 连接服务器" << std::endl;
    std::cout << "  2. 注册新用户" << std::endl;
    std::cout << "  3. 用户登录" << std::endl;
    std::cout << "  4. 退出程序" << std::endl;
    std::cout << "\n请输入选项 (1-4): ";
}

void printUserMenu() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "  欢迎, " << g_currentUser.nickname << " (" << g_currentUser.username << ")" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "\n请选择操作：" << std::endl;
    std::cout << "  1. 查看好友列表" << std::endl;
    std::cout << "  2. 添加好友" << std::endl;
    std::cout << "  3. 删除好友" << std::endl;
    std::cout << "  4. 发送私聊消息" << std::endl;
    std::cout << "  5. 发送群聊消息（广播）" << std::endl;
    std::cout << "  6. 查看聊天记录" << std::endl;
    std::cout << "  7. 查看在线用户" << std::endl;
    std::cout << "  8. 用户登出" << std::endl;
    std::cout << "  9. 断开连接" << std::endl;
    std::cout << "  10. 退出程序" << std::endl;
    std::cout << "\n请输入选项 (1-10): ";
}

// ==================== 操作函数 ====================

void connectToServer() {
    std::string ip;
    uint16_t port;
    
    std::cout << "\n--- 连接服务器 ---" << std::endl;
    std::cout << "请输入服务器IP地址 (默认: 127.0.0.1): ";
    std::getline(std::cin, ip);
    
    if (ip.empty()) {
        ip = "127.0.0.1";
    }
    
    std::cout << "请输入服务器端口 (默认: 8888): ";
    std::string portStr;
    std::getline(std::cin, portStr);
    
    if (portStr.empty()) {
        port = DEFAULT_PORT;
    } else {
        try {
            port = static_cast<uint16_t>(std::stoi(portStr));
        } catch (...) {
            port = DEFAULT_PORT;
        }
    }
    
    std::cout << "正在连接到 " << ip << ":" << port << " ..." << std::endl;
    
    if (g_clientManager->connect(ip, port)) {
        std::cout << "连接成功！" << std::endl;
    } else {
        std::cout << "连接失败！" << std::endl;
    }
}

void registerUser() {
    if (!g_clientManager->isConnected()) {
        std::cout << "请先连接服务器！" << std::endl;
        return;
    }
    
    std::cout << "\n--- 用户注册 ---" << std::endl;
    
    std::string username, password, nickname;
    
    std::cout << "请输入用户名: ";
    std::getline(std::cin, username);
    
    std::cout << "请输入密码: ";
    password = readPassword();
    
    std::cout << "请输入昵称 (可选): ";
    std::getline(std::cin, nickname);
    
    std::cout << "正在注册..." << std::endl;
    
    bool done = false;
    bool success = false;
    std::string resultMsg;
    
    g_clientManager->registerUser(username, password, nickname,
        [&](bool s, const std::string& msg, uint64_t userId) {
            success = s;
            resultMsg = msg;
            done = true;
        }
    );
    
    // 等待结果
    while (!done && g_running) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    if (success) {
        std::cout << "注册成功！" << std::endl;
    } else {
        std::cout << "注册失败: " << resultMsg << std::endl;
    }
}

void loginUser() {
    if (!g_clientManager->isConnected()) {
        std::cout << "请先连接服务器！" << std::endl;
        return;
    }
    
    if (g_loggedIn) {
        std::cout << "您已经登录了！" << std::endl;
        return;
    }
    
    std::cout << "\n--- 用户登录 ---" << std::endl;
    
    std::string username, password;
    
    std::cout << "请输入用户名: ";
    std::getline(std::cin, username);
    
    std::cout << "请输入密码: ";
    password = readPassword();
    
    std::cout << "正在登录..." << std::endl;
    
    bool done = false;
    bool success = false;
    std::string resultMsg;
    
    g_clientManager->login(username, password,
        [&](bool s, const std::string& msg, const UserInfo& user) {
            success = s;
            resultMsg = msg;
            if (s) {
                g_currentUser = user;
                g_loggedIn = true;
            }
            done = true;
        }
    );
    
    // 等待结果
    while (!done && g_running) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    if (success) {
        std::cout << "登录成功！欢迎, " << g_currentUser.nickname << std::endl;
    } else {
        std::cout << "登录失败: " << resultMsg << std::endl;
    }
}

void showFriendList() {
    if (!g_loggedIn) {
        std::cout << "请先登录！" << std::endl;
        return;
    }
    
    std::cout << "\n--- 好友列表 ---" << std::endl;
    
    bool done = false;
    std::vector<FriendInfo> friends;
    
    g_clientManager->getFriendList(
        [&](const std::vector<FriendInfo>& f) {
            friends = f;
            done = true;
        }
    );
    
    // 等待结果
    while (!done && g_running) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    if (friends.empty()) {
        std::cout << "您还没有好友。" << std::endl;
    } else {
        std::cout << "共 " << friends.size() << " 位好友：" << std::endl;
        std::cout << "----------------------------------------" << std::endl;
        for (const auto& f : friends) {
            std::string statusStr = f.status == UserStatus::ONLINE ? "[在线]" : "[离线]";
            std::cout << "ID: " << f.userId << std::endl;
            std::cout << "  用户名: " << f.username << std::endl;
            std::cout << "  昵称: " << f.nickname << std::endl;
            std::cout << "  分组: " << f.groupName << std::endl;
            std::cout << "  状态: " << statusStr << std::endl;
            std::cout << "----------------------------------------" << std::endl;
        }
    }
}

void addFriend() {
    if (!g_loggedIn) {
        std::cout << "请先登录！" << std::endl;
        return;
    }
    
    std::cout << "\n--- 添加好友 ---" << std::endl;
    
    std::string friendUsername, groupName;
    
    std::cout << "请输入要添加的好友用户名: ";
    std::getline(std::cin, friendUsername);
    
    if (friendUsername.empty()) {
        std::cout << "用户名不能为空！" << std::endl;
        return;
    }
    
    std::cout << "请输入分组名称 (默认: 我的好友): ";
    std::getline(std::cin, groupName);
    
    if (groupName.empty()) {
        groupName = "我的好友";
    }
    
    std::cout << "正在添加好友..." << std::endl;
    
    g_clientManager->addFriend(friendUsername, groupName);
    
    std::cout << "添加请求已发送。请稍后查看好友列表确认。" << std::endl;
}

void deleteFriend() {
    if (!g_loggedIn) {
        std::cout << "请先登录！" << std::endl;
        return;
    }
    
    std::cout << "\n--- 删除好友 ---" << std::endl;
    
    std::string idStr;
    std::cout << "请输入要删除的好友ID: ";
    std::getline(std::cin, idStr);
    
    if (idStr.empty()) {
        std::cout << "ID不能为空！" << std::endl;
        return;
    }
    
    uint64_t friendId;
    try {
        friendId = std::stoull(idStr);
    } catch (...) {
        std::cout << "无效的ID格式！" << std::endl;
        return;
    }
    
    std::cout << "确认删除？(y/n): ";
    std::string confirm;
    std::getline(std::cin, confirm);
    
    if (confirm != "y" && confirm != "Y") {
        std::cout << "已取消删除。" << std::endl;
        return;
    }
    
    g_clientManager->deleteFriend(friendId);
    std::cout << "删除请求已发送。" << std::endl;
}

void sendPrivateMessage() {
    if (!g_loggedIn) {
        std::cout << "请先登录！" << std::endl;
        return;
    }
    
    std::cout << "\n--- 发送私聊消息 ---" << std::endl;
    
    std::string idStr;
    std::cout << "请输入目标用户ID: ";
    std::getline(std::cin, idStr);
    
    if (idStr.empty()) {
        std::cout << "ID不能为空！" << std::endl;
        return;
    }
    
    uint64_t targetId;
    try {
        targetId = std::stoull(idStr);
    } catch (...) {
        std::cout << "无效的ID格式！" << std::endl;
        return;
    }
    
    std::cout << "请输入消息内容 (输入 /quit 取消): ";
    std::string content;
    std::getline(std::cin, content);
    
    if (content == "/quit" || content.empty()) {
        std::cout << "已取消发送。" << std::endl;
        return;
    }
    
    g_clientManager->sendPrivateMessage(targetId, content);
    std::cout << "消息已发送。" << std::endl;
}

void sendGroupMessage() {
    if (!g_loggedIn) {
        std::cout << "请先登录！" << std::endl;
        return;
    }
    
    std::cout << "\n--- 发送群聊消息（广播给所有在线用户） ---" << std::endl;
    
    std::cout << "请输入消息内容 (输入 /quit 取消): ";
    std::string content;
    std::getline(std::cin, content);
    
    if (content == "/quit" || content.empty()) {
        std::cout << "已取消发送。" << std::endl;
        return;
    }
    
    g_clientManager->sendGroupMessage(content);
    std::cout << "消息已广播。" << std::endl;
}

void viewChatHistory() {
    if (!g_loggedIn) {
        std::cout << "请先登录！" << std::endl;
        return;
    }
    
    std::cout << "\n--- 查看聊天记录 ---" << std::endl;
    
    std::string idStr;
    std::cout << "请输入目标用户ID: ";
    std::getline(std::cin, idStr);
    
    if (idStr.empty()) {
        std::cout << "ID不能为空！" << std::endl;
        return;
    }
    
    uint64_t targetId;
    try {
        targetId = std::stoull(idStr);
    } catch (...) {
        std::cout << "无效的ID格式！" << std::endl;
        return;
    }
    
    std::cout << "正在获取聊天记录..." << std::endl;
    g_clientManager->getChatHistory(targetId);
    std::cout << "聊天记录请求已发送。（消息将显示在下方）" << std::endl;
}

void viewOnlineUsers() {
    if (!g_loggedIn) {
        std::cout << "请先登录！" << std::endl;
        return;
    }
    
    std::cout << "\n--- 在线用户 ---" << std::endl;
    g_clientManager->getOnlineUsers();
    std::cout << "请求已发送。" << std::endl;
}

void logout() {
    if (!g_loggedIn) {
        std::cout << "您还没有登录！" << std::endl;
        return;
    }
    
    std::cout << "正在登出..." << std::endl;
    g_clientManager->logout();
    g_loggedIn = false;
    g_currentUser = UserInfo();
    std::cout << "已登出。" << std::endl;
}

void disconnect() {
    std::cout << "正在断开连接..." << std::endl;
    g_clientManager->disconnect();
    g_loggedIn = false;
    g_currentUser = UserInfo();
    std::cout << "已断开连接。" << std::endl;
}

// ==================== 消息回调 ====================

void onChatMessage(const ChatMessage& msg) {
    std::string prefix;
    if (msg.isGroup) {
        prefix = "[群聊]";
    } else {
        prefix = "[私聊]";
    }
    
    std::cout << "\n" << prefix << " " << msg.fromUsername << " (" << msg.fromUserId << "): ";
    std::cout << msg.content << std::endl;
    std::cout << "请输入选项: ";
    std::cout.flush();
}

void onUserStatus(uint64_t userId, const std::string& username, bool isOnline) {
    std::string status = isOnline ? "上线了" : "下线了";
    std::cout << "\n[通知] 用户 " << username << " (" << userId << ") " << status << std::endl;
    std::cout << "请输入选项: ";
    std::cout.flush();
}

void onConnectionStatus(bool connected, const std::string& message) {
    if (!connected) {
        std::cout << "\n[通知] 连接已断开: " << message << std::endl;
        g_loggedIn = false;
        std::cout << "请输入选项: ";
        std::cout.flush();
    }
}

// ==================== 主函数 ====================

int main(int argc, char* argv[]) {
    // 初始化Winsock
    try {
        WinsockInitializer winsockInit;
    }
    catch (const std::exception& e) {
        std::cerr << "Failed to initialize Winsock: " << e.what() << std::endl;
        return 1;
    }
    
    // 初始化日志（仅输出到控制台）
    Logger::getInstance().init(LogLevel::INFO, LogTarget::CONSOLE);
    
    // 创建客户端管理器
    g_clientManager = std::make_shared<ClientManager>();
    
    // 设置回调
    g_clientManager->setChatMessageCallback(onChatMessage);
    g_clientManager->setUserStatusCallback(onUserStatus);
    g_clientManager->setConnectionCallback(onConnectionStatus);
    
    // 注册信号处理
    signal(SIGINT, signalHandler);
    
    std::cout << "========================================" << std::endl;
    std::cout << "  局域网多人即时通讯系统 - 客户端" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "\n提示：" << std::endl;
    std::cout << "  - 默认管理员账户: admin / 123456" << std::endl;
    std::cout << "  - 按 Ctrl+C 退出程序" << std::endl;
    
    // 主循环
    while (g_running) {
        try {
            if (!g_loggedIn) {
                printMainMenu();
                
                std::string choice;
                std::getline(std::cin, choice);
                
                if (choice == "1") {
                    connectToServer();
                } else if (choice == "2") {
                    registerUser();
                } else if (choice == "3") {
                    loginUser();
                } else if (choice == "4") {
                    g_running = false;
                } else {
                    std::cout << "无效的选项，请重新选择。" << std::endl;
                }
            } else {
                printUserMenu();
                
                std::string choice;
                std::getline(std::cin, choice);
                
                if (choice == "1") {
                    showFriendList();
                } else if (choice == "2") {
                    addFriend();
                } else if (choice == "3") {
                    deleteFriend();
                } else if (choice == "4") {
                    sendPrivateMessage();
                } else if (choice == "5") {
                    sendGroupMessage();
                } else if (choice == "6") {
                    viewChatHistory();
                } else if (choice == "7") {
                    viewOnlineUsers();
                } else if (choice == "8") {
                    logout();
                } else if (choice == "9") {
                    disconnect();
                } else if (choice == "10") {
                    g_running = false;
                } else {
                    std::cout << "无效的选项，请重新选择。" << std::endl;
                }
            }
        }
        catch (const std::exception& e) {
            std::cerr << "Error: " << e.what() << std::endl;
        }
    }
    
    // 清理
    if (g_clientManager) {
        g_clientManager->disconnect();
    }
    
    std::cout << "\n感谢使用，再见！" << std::endl;
    
    return 0;
}
