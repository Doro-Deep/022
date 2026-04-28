/*
 * 局域网多人即时通讯系统 - 命令行客户端（重构版）
 * 功能：提供命令行界面，让用户可以交互使用即时通讯功能
 * 改进：使用跨平台工具类、同步API替代轮询、代码结构更清晰
 * 作者：课程作业项目
 * 日期：2024
 */

#include <iostream>
#include <string>
#include <memory>
#include <csignal>
#include <atomic>

#include "platform_utils.h"
#include "client_manager.h"
#include "../common/protocol.h"
#include "../common/logger.h"
#include "../server/socket_wrapper.h"

// ==================== 信号处理 ====================

std::atomic<bool> g_running(true);

void signalHandler(int signal) {
    if (signal == SIGINT) {
        std::cout << "\n正在退出..." << std::endl;
        g_running = false;
    }
}

// ==================== 客户端应用类 ====================

class ClientApplication {
private:
    ClientManager& m_manager;
    bool m_connected;
    
    // 消息接收线程
    std::thread m_messageThread;
    std::atomic<bool> m_messageThreadRunning;

public:
    ClientApplication() 
        : m_manager(ClientManager::getInstance()),
          m_connected(false),
          m_messageThreadRunning(false) {
        
        // 设置UTF-8编码
        PlatformUtils::setUtf8Encoding();
        
        // 设置消息回调
        m_manager.setChatMessageCallback(
            [this](const ChatMessage& msg) {
                onMessageReceived(msg);
            }
        );
        
        m_manager.setUserStatusCallback(
            [this](uint64_t userId, const std::string& username, bool isOnline) {
                onUserStatusChanged(userId, username, isOnline);
            }
        );
        
        m_manager.setConnectionCallback(
            [this](bool connected, const std::string& message) {
                onConnectionStatus(connected, message);
            }
        );
    }
    
    ~ClientApplication() {
        stopMessageThread();
        if (m_manager.isConnected()) {
            m_manager.disconnect();
        }
    }
    
    // 运行主循环
    void run() {
        printWelcomeMessage();
        
        while (g_running) {
            try {
                if (!m_manager.isLoggedIn()) {
                    showMainMenu();
                } else {
                    showUserMenu();
                }
            }
            catch (const std::exception& e) {
                std::cerr << "错误: " << e.what() << std::endl;
            }
        }
        
        std::cout << "\n感谢使用，再见！" << std::endl;
    }

private:
    // ==================== 菜单显示 ====================
    
    void printWelcomeMessage() {
        std::cout << "========================================" << std::endl;
        std::cout << "  局域网多人即时通讯系统 - 客户端" << std::endl;
        std::cout << "========================================" << std::endl;
        std::cout << "\n提示：" << std::endl;
        std::cout << "  - 默认管理员账户: admin / 123456" << std::endl;
        std::cout << "  - 按 Ctrl+C 退出程序" << std::endl;
    }
    
    void showMainMenu() {
        std::cout << "\n========================================" << std::endl;
        std::cout << "  主菜单" << std::endl;
        std::cout << "========================================" << std::endl;
        std::cout << "  1. 连接服务器" << std::endl;
        std::cout << "  2. 注册新用户" << std::endl;
        std::cout << "  3. 用户登录" << std::endl;
        std::cout << "  4. 断开连接" << std::endl;
        std::cout << "  5. 退出程序" << std::endl;
        std::cout << "\n请输入选项 (1-5): ";
        
        int choice = PlatformUtils::readInt(0);
        
        switch (choice) {
            case 1:
                doConnect();
                break;
            case 2:
                doRegister();
                break;
            case 3:
                doLogin();
                break;
            case 4:
                doDisconnect();
                break;
            case 5:
                g_running = false;
                break;
            default:
                std::cout << "无效的选项，请重新选择。" << std::endl;
        }
    }
    
    void showUserMenu() {
        UserInfo user = m_manager.getCurrentUser();
        
        std::cout << "\n========================================" << std::endl;
        std::cout << "  欢迎, " << user.nickname << " (" << user.username << ")" << std::endl;
        std::cout << "========================================" << std::endl;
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
        
        int choice = PlatformUtils::readInt(0);
        
        switch (choice) {
            case 1:
                doShowFriends();
                break;
            case 2:
                doAddFriend();
                break;
            case 3:
                doDeleteFriend();
                break;
            case 4:
                doSendPrivateMessage();
                break;
            case 5:
                doSendGroupMessage();
                break;
            case 6:
                doViewHistory();
                break;
            case 7:
                doViewOnlineUsers();
                break;
            case 8:
                doLogout();
                break;
            case 9:
                doDisconnect();
                break;
            case 10:
                g_running = false;
                break;
            default:
                std::cout << "无效的选项，请重新选择。" << std::endl;
        }
    }
    
    // ==================== 操作实现 ====================
    
    void doConnect() {
        std::cout << "\n--- 连接服务器 ---" << std::endl;
        
        std::cout << "请输入服务器IP地址 (默认: 127.0.0.1): ";
        std::string ip = PlatformUtils::readString("127.0.0.1");
        
        std::cout << "请输入服务器端口 (默认: 8888): ";
        int port = PlatformUtils::readInt(DEFAULT_PORT);
        
        std::cout << "正在连接到 " << ip << ":" << port << " ..." << std::endl;
        
        if (m_manager.connect(ip, static_cast<uint16_t>(port))) {
            std::cout << "连接成功！" << std::endl;
            m_connected = true;
            startMessageThread();
        } else {
            std::cout << "连接失败！" << std::endl;
        }
    }
    
    void doDisconnect() {
        if (!m_manager.isConnected()) {
            std::cout << "当前未连接到服务器。" << std::endl;
            return;
        }
        
        std::cout << "正在断开连接..." << std::endl;
        stopMessageThread();
        m_manager.disconnect();
        m_connected = false;
        std::cout << "已断开连接。" << std::endl;
    }
    
    void doRegister() {
        if (!m_manager.isConnected()) {
            std::cout << "请先连接服务器！" << std::endl;
            return;
        }
        
        std::cout << "\n--- 用户注册 ---" << std::endl;
        
        std::cout << "请输入用户名: ";
        std::string username = PlatformUtils::readString();
        if (username.empty()) {
            std::cout << "用户名不能为空！" << std::endl;
            return;
        }
        
        std::cout << "请输入密码: ";
        std::string password = PlatformUtils::readPassword();
        if (password.empty()) {
            std::cout << "密码不能为空！" << std::endl;
            return;
        }
        
        std::cout << "请输入昵称 (可选): ";
        std::string nickname = PlatformUtils::readString();
        
        std::cout << "正在注册..." << std::endl;
        
        // 使用同步API，不再需要轮询
        OperationResult result = m_manager.registerUserSync(username, password, nickname);
        
        if (result.success) {
            std::cout << "注册成功！用户ID: " << result.userId << std::endl;
        } else {
            std::cout << "注册失败: " << result.message << std::endl;
        }
    }
    
    void doLogin() {
        if (!m_manager.isConnected()) {
            std::cout << "请先连接服务器！" << std::endl;
            return;
        }
        
        std::cout << "\n--- 用户登录 ---" << std::endl;
        
        std::cout << "请输入用户名: ";
        std::string username = PlatformUtils::readString();
        if (username.empty()) {
            std::cout << "用户名不能为空！" << std::endl;
            return;
        }
        
        std::cout << "请输入密码: ";
        std::string password = PlatformUtils::readPassword();
        if (password.empty()) {
            std::cout << "密码不能为空！" << std::endl;
            return;
        }
        
        std::cout << "正在登录..." << std::endl;
        
        // 使用同步API
        LoginResult result = m_manager.loginSync(username, password);
        
        if (result.success) {
            std::cout << "登录成功！欢迎, " << result.userInfo.nickname << std::endl;
        } else {
            std::cout << "登录失败: " << result.message << std::endl;
        }
    }
    
    void doLogout() {
        if (!m_manager.isLoggedIn()) {
            std::cout << "您还没有登录！" << std::endl;
            return;
        }
        
        std::cout << "正在登出..." << std::endl;
        
        OperationResult result = m_manager.logoutSync();
        
        if (result.success) {
            std::cout << "已登出。" << std::endl;
        } else {
            std::cout << "登出失败: " << result.message << std::endl;
        }
    }
    
    void doShowFriends() {
        if (!m_manager.isLoggedIn()) {
            std::cout << "请先登录！" << std::endl;
            return;
        }
        
        std::cout << "\n--- 好友列表 ---" << std::endl;
        
        // 异步获取好友列表
        bool received = false;
        m_manager.getFriendListAsync(
            [&received](const std::vector<FriendInfo>& friends) {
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
                received = true;
            }
        );
        
        // 短暂等待回调（非轮询，只是给用户反馈）
        std::cout << "正在获取好友列表..." << std::endl;
    }
    
    void doAddFriend() {
        if (!m_manager.isLoggedIn()) {
            std::cout << "请先登录！" << std::endl;
            return;
        }
        
        std::cout << "\n--- 添加好友 ---" << std::endl;
        
        std::cout << "请输入要添加的好友用户名: ";
        std::string friendUsername = PlatformUtils::readString();
        
        if (friendUsername.empty()) {
            std::cout << "用户名不能为空！" << std::endl;
            return;
        }
        
        std::cout << "请输入分组名称 (默认: 我的好友): ";
        std::string groupName = PlatformUtils::readString("我的好友");
        
        std::cout << "正在添加好友..." << std::endl;
        
        m_manager.addFriendAsync(friendUsername, groupName);
        
        std::cout << "添加请求已发送。请稍后查看好友列表确认。" << std::endl;
    }
    
    void doDeleteFriend() {
        if (!m_manager.isLoggedIn()) {
            std::cout << "请先登录！" << std::endl;
            return;
        }
        
        std::cout << "\n--- 删除好友 ---" << std::endl;
        
        std::cout << "请输入要删除的好友ID: ";
        uint64_t friendId = PlatformUtils::readUInt64(0);
        
        if (friendId == 0) {
            std::cout << "无效的ID！" << std::endl;
            return;
        }
        
        std::cout << "确认删除？(y/n): ";
        std::string confirm = PlatformUtils::readString();
        
        if (confirm != "y" && confirm != "Y") {
            std::cout << "已取消删除。" << std::endl;
            return;
        }
        
        m_manager.deleteFriendAsync(friendId);
        std::cout << "删除请求已发送。" << std::endl;
    }
    
    void doSendPrivateMessage() {
        if (!m_manager.isLoggedIn()) {
            std::cout << "请先登录！" << std::endl;
            return;
        }
        
        std::cout << "\n--- 发送私聊消息 ---" << std::endl;
        
        std::cout << "请输入目标用户ID: ";
        uint64_t targetId = PlatformUtils::readUInt64(0);
        
        if (targetId == 0) {
            std::cout << "无效的ID！" << std::endl;
            return;
        }
        
        std::cout << "请输入消息内容 (输入 /quit 取消): ";
        std::string content = PlatformUtils::readString();
        
        if (content == "/quit" || content.empty()) {
            std::cout << "已取消发送。" << std::endl;
            return;
        }
        
        m_manager.sendPrivateMessage(targetId, content);
        std::cout << "消息已发送。" << std::endl;
    }
    
    void doSendGroupMessage() {
        if (!m_manager.isLoggedIn()) {
            std::cout << "请先登录！" << std::endl;
            return;
        }
        
        std::cout << "\n--- 发送群聊消息（广播给所有在线用户） ---" << std::endl;
        
        std::cout << "请输入消息内容 (输入 /quit 取消): ";
        std::string content = PlatformUtils::readString();
        
        if (content == "/quit" || content.empty()) {
            std::cout << "已取消发送。" << std::endl;
            return;
        }
        
        m_manager.sendGroupMessage(content);
        std::cout << "消息已广播。" << std::endl;
    }
    
    void doViewHistory() {
        if (!m_manager.isLoggedIn()) {
            std::cout << "请先登录！" << std::endl;
            return;
        }
        
        std::cout << "\n--- 查看聊天记录 ---" << std::endl;
        
        std::cout << "请输入目标用户ID: ";
        uint64_t targetId = PlatformUtils::readUInt64(0);
        
        if (targetId == 0) {
            std::cout << "无效的ID！" << std::endl;
            return;
        }
        
        std::cout << "正在获取聊天记录..." << std::endl;
        m_manager.getChatHistoryAsync(targetId);
        std::cout << "聊天记录请求已发送。（消息将显示在下方）" << std::endl;
    }
    
    void doViewOnlineUsers() {
        if (!m_manager.isLoggedIn()) {
            std::cout << "请先登录！" << std::endl;
            return;
        }
        
        std::cout << "\n--- 在线用户 ---" << std::endl;
        m_manager.getOnlineUsersAsync();
        std::cout << "请求已发送。" << std::endl;
    }
    
    // ==================== 回调处理 ====================
    
    void onMessageReceived(const ChatMessage& msg) {
        std::string prefix = msg.isGroup ? "[群聊]" : "[私聊]";
        
        std::cout << "\n" << prefix << " " << msg.fromUsername 
                  << " (" << msg.fromUserId << "): " 
                  << msg.content << std::endl;
        std::cout << "请输入选项: ";
        std::cout.flush();
    }
    
    void onUserStatusChanged(uint64_t userId, const std::string& username, bool isOnline) {
        std::string status = isOnline ? "上线了" : "下线了";
        
        std::cout << "\n[通知] 用户 " << username << " (" << userId << ") " << status << std::endl;
        std::cout << "请输入选项: ";
        std::cout.flush();
    }
    
    void onConnectionStatus(bool connected, const std::string& message) {
        if (!connected && m_connected) {
            std::cout << "\n[通知] 连接已断开: " << message << std::endl;
            m_connected = false;
            std::cout << "请输入选项: ";
            std::cout.flush();
        }
    }
    
    // ==================== 消息线程 ====================
    
    void startMessageThread() {
        if (m_messageThreadRunning) return;
        
        m_messageThreadRunning = true;
        m_messageThread = std::thread([this]() {
            // 消息接收由网络线程处理，这里只需保持线程运行
            // 实际消息通过回调传递
            while (m_messageThreadRunning) {
                PlatformUtils::sleepMs(100);
            }
        });
    }
    
    void stopMessageThread() {
        m_messageThreadRunning = false;
        if (m_messageThread.joinable()) {
            m_messageThread.join();
        }
    }
};

// ==================== 主函数 ====================

int main(int argc, char* argv[]) {
    // 初始化Winsock（Windows）
    try {
        WinsockInitializer winsockInit;
    }
    catch (const std::exception& e) {
        std::cerr << "Failed to initialize Winsock: " << e.what() << std::endl;
        return 1;
    }
    
    // 初始化日志（仅输出到控制台）
    Logger::getInstance().init(LogLevel::INFO, LogTarget::CONSOLE);
    
    // 注册信号处理
    signal(SIGINT, signalHandler);
    
    // 创建并运行应用
    try {
        ClientApplication app;
        app.run();
    }
    catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}
