#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <vector>
#include <queue>
#include <memory>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <future>
#include <functional>
#include <stdexcept>

class ThreadPool {
public:
    // 构造函数：启动指定数量的工作线程
    explicit ThreadPool(size_t threads);
    
    // 核心接口：向线程池提交任意任务
    // 使用 C++14 的泛型特性与 trailing return type
    template<class F, class... Args>
    auto enqueue(F&& f, Args&&... args) 
        -> std::future<typename std::result_of<F(Args...)>::type>;
        
    // 析构函数：安全退出所有线程
    ~ThreadPool();

private:
    // 工作线程数组
    std::vector<std::thread> workers;
    // 任务队列（存储封装好的无参无返回值的通用函数）
    std::queue<std::function<void()>> tasks;
    
    // 同步机制
    std::mutex queue_mutex;
    std::condition_variable condition;
    bool stop;
};

// --- 以下为内联实现 ---

inline ThreadPool::ThreadPool(size_t threads) : stop(false) {
    for(size_t i = 0; i < threads; ++i) {
        workers.emplace_back(
            [this] {
                for(;;) {
                    std::function<void()> task;
                    {
                        // 加锁获取任务
                        std::unique_lock<std::mutex> lock(this->queue_mutex);
                        this->condition.wait(lock,
                            [this]{ return this->stop || !this->tasks.empty(); });
                            
                        // 如果线程池停止且任务队列为空，则线程安全退出
                        if(this->stop && this->tasks.empty()) {
                            return;
                        }
                        
                        // 取出任务
                        task = std::move(this->tasks.front());
                        this->tasks.pop();
                    }
                    // 执行任务（不占用锁）
                    task();
                }
            }
        );
    }
}

template<class F, class... Args>
auto ThreadPool::enqueue(F&& f, Args&&... args) 
    -> std::future<typename std::result_of<F(Args...)>::type> 
{
    // 推导任务的返回值类型
    using return_type = typename std::result_of<F(Args...)>::type;

    // 将任务封装为 std::packaged_task，用于异步获取返回值
    // 使用 std::make_shared 管理生命周期，配合 C++14 完美转发 std::forward
    auto task = std::make_shared< std::packaged_task<return_type()> >(
            std::bind(std::forward<F>(f), std::forward<Args>(args)...)
        );
        
    // 获取异步结果的凭证 future
    std::future<return_type> res = task->get_future();
    
    {
        std::unique_lock<std::mutex> lock(queue_mutex);
        if(stop) {
            throw std::runtime_error("不能向已停止的线程池提交任务 (enqueue on stopped ThreadPool)");
        }
        // 将任务包装为 std::function<void()> 并推入队列
        // 这里的 Lambda 捕获了 task 智能指针，并在执行时调用其解引用
        tasks.emplace([task](){ (*task)(); });
    }
    
    // 唤醒一个阻塞的工作线程
    condition.notify_one();
    return res;
}

inline ThreadPool::~ThreadPool() {
    {
        std::unique_lock<std::mutex> lock(queue_mutex);
        stop = true;
    }
    // 唤醒所有线程，让它们检查 stop 标志并退出
    condition.notify_all();
    for(std::thread &worker: workers) {
        worker.join(); // 阻塞等待线程安全结束
    }
}

#endif // THREAD_POOL_H
