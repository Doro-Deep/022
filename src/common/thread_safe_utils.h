/*
 * 局域网多人即时通讯系统 - 线程安全工具类
 * 功能：提供线程安全的队列、互斥锁封装等工具
 * 作者：课程作业项目
 * 日期：2024
 */

#ifndef THREAD_SAFE_UTILS_H
#define THREAD_SAFE_UTILS_H

#include <mutex>
#include <condition_variable>
#include <queue>
#include <memory>
#include <atomic>
#include <chrono>
#include <thread>

// ==================== 线程安全队列 ====================
// 用于多线程环境下的消息传递

template<typename T>
class ThreadSafeQueue {
private:
    mutable std::mutex m_mutex;
    std::queue<T> m_queue;
    std::condition_variable m_cond;
    std::atomic<bool> m_stopped;

public:
    ThreadSafeQueue() : m_stopped(false) {}
    
    // 禁止拷贝
    ThreadSafeQueue(const ThreadSafeQueue&) = delete;
    ThreadSafeQueue& operator=(const ThreadSafeQueue&) = delete;
    
    // 压入元素
    void push(T value) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_stopped) return;
        m_queue.push(std::move(value));
        m_cond.notify_one();
    }
    
    // 尝试弹出元素（非阻塞）
    bool tryPop(T& value) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_queue.empty() || m_stopped) {
            return false;
        }
        value = std::move(m_queue.front());
        m_queue.pop();
        return true;
    }
    
    // 等待并弹出元素（阻塞）
    bool waitAndPop(T& value, int timeoutMs = -1) {
        std::unique_lock<std::mutex> lock(m_mutex);
        
        if (timeoutMs < 0) {
            // 无限等待
            m_cond.wait(lock, [this]() {
                return !m_queue.empty() || m_stopped;
            });
        } else {
            // 带超时等待
            if (!m_cond.wait_for(lock, std::chrono::milliseconds(timeoutMs), [this]() {
                return !m_queue.empty() || m_stopped;
            })) {
                return false; // 超时
            }
        }
        
        if (m_stopped || m_queue.empty()) {
            return false;
        }
        
        value = std::move(m_queue.front());
        m_queue.pop();
        return true;
    }
    
    // 检查队列是否为空
    bool empty() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queue.empty();
    }
    
    // 获取队列大小
    size_t size() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_queue.size();
    }
    
    // 停止队列（唤醒所有等待线程）
    void stop() {
        m_stopped = true;
        m_cond.notify_all();
    }
    
    // 检查是否已停止
    bool isStopped() const {
        return m_stopped;
    }
    
    // 清空队列
    void clear() {
        std::lock_guard<std::mutex> lock(m_mutex);
        while (!m_queue.empty()) {
            m_queue.pop();
        }
    }
};

// ==================== 读写锁封装 ====================
// 用于读多写少的场景

class ReadWriteLock {
private:
    std::mutex m_mutex;
    std::condition_variable m_readCond;
    std::condition_variable m_writeCond;
    int m_readers;
    int m_writers;
    bool m_writing;

public:
    ReadWriteLock() : m_readers(0), m_writers(0), m_writing(false) {}
    
    // 获取读锁
    void lockRead() {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_readCond.wait(lock, [this]() {
            return m_writers == 0 && !m_writing;
        });
        ++m_readers;
    }
    
    // 释放读锁
    void unlockRead() {
        std::lock_guard<std::mutex> lock(m_mutex);
        --m_readers;
        if (m_readers == 0 && m_writers > 0) {
            m_writeCond.notify_one();
        }
    }
    
    // 获取写锁
    void lockWrite() {
        std::unique_lock<std::mutex> lock(m_mutex);
        ++m_writers;
        m_writeCond.wait(lock, [this]() {
            return m_readers == 0 && !m_writing;
        });
        m_writing = true;
    }
    
    // 释放写锁
    void unlockWrite() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_writing = false;
        --m_writers;
        if (m_writers > 0) {
            m_writeCond.notify_one();
        } else {
            m_readCond.notify_all();
        }
    }
};

// ==================== RAII 锁守卫 ====================

// 读锁守卫
class ReadLockGuard {
private:
    ReadWriteLock& m_lock;

public:
    explicit ReadLockGuard(ReadWriteLock& lock) : m_lock(lock) {
        m_lock.lockRead();
    }
    
    ~ReadLockGuard() {
        m_lock.unlockRead();
    }
};

// 写锁守卫
class WriteLockGuard {
private:
    ReadWriteLock& m_lock;

public:
    explicit WriteLockGuard(ReadWriteLock& lock) : m_lock(lock) {
        m_lock.lockWrite();
    }
    
    ~WriteLockGuard() {
        m_lock.unlockWrite();
    }
};

// ==================== 单例模式模板 ====================

template<typename T>
class Singleton {
protected:
    Singleton() = default;
    ~Singleton() = default;

public:
    // 禁止拷贝
    Singleton(const Singleton&) = delete;
    Singleton& operator=(const Singleton&) = delete;
    
    // 获取单例实例
    static T& getInstance() {
        static T instance;
        return instance;
    }
};

// ==================== 计数器 ====================
// 线程安全的计数器

class AtomicCounter {
private:
    std::atomic<uint64_t> m_value;

public:
    explicit AtomicCounter(uint64_t initial = 0) : m_value(initial) {}
    
    // 递增并返回新值
    uint64_t increment() {
        return ++m_value;
    }
    
    // 递减并返回新值
    uint64_t decrement() {
        return --m_value;
    }
    
    // 获取当前值
    uint64_t get() const {
        return m_value.load();
    }
    
    // 设置值
    void set(uint64_t value) {
        m_value.store(value);
    }
};

// ==================== 定时器 ====================
// 简单的定时器实现

class Timer {
private:
    std::atomic<bool> m_running;
    std::thread m_thread;

public:
    Timer() : m_running(false) {}
    
    ~Timer() {
        stop();
    }
    
    // 启动定时器
    // intervalMs: 间隔时间（毫秒）
    // callback: 回调函数
    void start(int intervalMs, std::function<void()> callback) {
        if (m_running) return;
        
        m_running = true;
        m_thread = std::thread([this, intervalMs, callback]() {
            while (m_running) {
                std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
                if (m_running && callback) {
                    callback();
                }
            }
        });
    }
    
    // 停止定时器
    void stop() {
        m_running = false;
        if (m_thread.joinable()) {
            m_thread.join();
        }
    }
    
    // 检查是否运行
    bool isRunning() const {
        return m_running;
    }
};

// ==================== 线程池 ====================
// 简单的固定大小线程池

class ThreadPool {
private:
    std::vector<std::thread> m_workers;
    ThreadSafeQueue<std::function<void()>> m_tasks;
    std::atomic<bool> m_stopped;

public:
    explicit ThreadPool(size_t numThreads = std::thread::hardware_concurrency()) 
        : m_stopped(false) {
        for (size_t i = 0; i < numThreads; ++i) {
            m_workers.emplace_back([this]() {
                while (!m_stopped) {
                    std::function<void()> task;
                    if (m_tasks.waitAndPop(task, 100)) {
                        if (task) {
                            task();
                        }
                    }
                }
            });
        }
    }
    
    ~ThreadPool() {
        stop();
    }
    
    // 提交任务
    template<typename F, typename... Args>
    void submit(F&& f, Args&&... args) {
        auto task = std::bind(std::forward<F>(f), std::forward<Args>(args)...);
        m_tasks.push(task);
    }
    
    // 停止线程池
    void stop() {
        m_stopped = true;
        m_tasks.stop();
        
        for (auto& worker : m_workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
    }
    
    // 获取队列中的任务数
    size_t getQueueSize() const {
        return m_tasks.size();
    }
    
    // 获取线程数
    size_t getThreadCount() const {
        return m_workers.size();
    }
};

#endif // THREAD_SAFE_UTILS_H
