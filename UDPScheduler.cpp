// UDPScheduler.cpp
// Simple UDP scheduler (Linux, C++14)
//
// Compile:
//   g++ -std=c++14 -pthread UDPScheduler.cpp -o udp_sched
//
// Usage: see main() at bottom for a small example.

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

class UDPScheduler {
public:
    using task_id_t = uint64_t;

    UDPScheduler()
    {
        sockfd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (sockfd_ < 0) {
            throw std::runtime_error("Failed to create UDP socket");
        }
    }

    ~UDPScheduler()
    {
        std::unordered_map<task_id_t, std::shared_ptr<TaskInfo>> tasks_copy;
        {
            std::lock_guard<std::mutex> lk(tasks_mutex_);
            tasks_copy = tasks_;
        }

        for (auto &p : tasks_copy) {
            auto &t = p.second;
            {
                std::lock_guard<std::mutex> lk(t->mtx);
                t->cancelled.store(true);
            }
            t->cv.notify_one();
        }

        for (auto &p : tasks_copy) {
            auto &t = p.second;
            if (t->th.joinable()) t->th.join();
        }

        ::close(sockfd_);
    }

    // Send immediately (blocking). Returns true on success.
    bool send_now(const std::string& ip, uint16_t port, const std::string& message)
    {
        sockaddr_in dest;
        if (!make_sockaddr(ip, port, dest)) return false;

        std::lock_guard<std::mutex> lk(socket_mutex_);
        ssize_t sent = ::sendto(sockfd_, message.data(), static_cast<int>(message.size()), 0,
                                reinterpret_cast<sockaddr*>(&dest), sizeof(dest));
        return sent == static_cast<ssize_t>(message.size());
    }

    // Schedule a one-shot send after seconds(1..255) Non-blocking.
    // Returns non-zero task id on success, 0 on error.
    task_id_t send_after(const std::string& ip, uint16_t port, const std::string& message, uint8_t seconds)
    {
        if (seconds < 1 || seconds > 255) return 0;
        return schedule(ip, port, message, seconds, /*periodic=*/false);
    }

    // Schedule periodic send every econds(1..255) Non-blocking.
    // Returns non-zero task id on success, 0 on error.
    task_id_t send_periodic(const std::string& ip, uint16_t port, const std::string& message, uint8_t seconds)
    {
        if (seconds < 1 || seconds > 255) return 0;
        return schedule(ip, port, message, seconds, /*periodic=*/true);
    }

    // Cancel a scheduled task. Returns true if task was found and cancelled.
    bool cancel(task_id_t id)
    {
        std::shared_ptr<TaskInfo> t;
        {
            std::lock_guard<std::mutex> lk(tasks_mutex_);
            auto it = tasks_.find(id);
            if (it == tasks_.end()) return false;
            t = it->second;
            // remove from map so new cancels won't race; thread will still be joined below
            tasks_.erase(it);
        }

        {
            std::lock_guard<std::mutex> lk(t->mtx);
            t->cancelled.store(true);
        }
        t->cv.notify_one();

        if (t->th.joinable()) t->th.join();
        return true;
    }

private:
    struct TaskInfo {
        std::atomic<bool> cancelled{false};
        std::mutex mtx;
        std::condition_variable cv;
        std::thread th;

        // payload
        bool periodic;
        uint8_t seconds;
        std::string message;
        sockaddr_in dest;
    };

    task_id_t schedule(const std::string& ip, uint16_t port, const std::string& message, uint8_t seconds, bool periodic)
    {
        sockaddr_in dest;
        if (!make_sockaddr(ip, port, dest)) return 0;

        auto t = std::make_shared<TaskInfo>();
        t->periodic = periodic;
        t->seconds = seconds;
        t->message = message;
        t->dest = dest;

        task_id_t id = ++id_counter_;

        // create thread
        t->th = std::thread([this, t, id]() {
            std::unique_lock<std::mutex> lk(t->mtx);
            if (!t->periodic) {
                // one-shot: wait for seconds or cancellation
                auto dur = std::chrono::seconds(t->seconds);
                if (t->cv.wait_for(lk, dur, [&]{ return t->cancelled.load(); })) {
                    // cancelled
                    return;
                }
                // time reached -> send once
                send_with_lock(t->dest, t->message);
                return;
            } else {
                // periodic: loop until cancelled
                while (!t->cancelled.load()) {
                    auto dur = std::chrono::seconds(t->seconds);
                    if (t->cv.wait_for(lk, dur, [&]{ return t->cancelled.load(); })) {
                        break; // cancelled
                    }
                    send_with_lock(t->dest, t->message);
                }
                return;
            }
        });

        // store in map
        {
            std::lock_guard<std::mutex> lk(tasks_mutex_);
            tasks_.emplace(id, t);
        }

        return id;
    }

    // Helper to send while holding socket_mutex_ inside
    void send_with_lock(const sockaddr_in& dest, const std::string& msg)
    {
        std::lock_guard<std::mutex> lk(socket_mutex_);
        ssize_t sent = ::sendto(sockfd_, msg.data(), static_cast<int>(msg.size()), 0,
                                reinterpret_cast<const sockaddr*>(&dest), sizeof(dest));
        (void)sent; // ignore in this simple implementation; could log failures
    }

    bool make_sockaddr(const std::string& ip, uint16_t port, sockaddr_in& out)
    {
        std::memset(&out, 0, sizeof(out));
        out.sin_family = AF_INET;
        out.sin_port = htons(port);
        int rv = inet_pton(AF_INET, ip.c_str(), &out.sin_addr);
        return rv == 1;
    }

private:
    int sockfd_{-1};
    std::mutex socket_mutex_; // protect sendto on the socket

    std::mutex tasks_mutex_;
    std::unordered_map<task_id_t, std::shared_ptr<TaskInfo>> tasks_;
    std::atomic<task_id_t> id_counter_{0};
};

// ---------------------------
// Example usage
// ---------------------------
int main()
{
    try {
        UDPScheduler sched;

        std::string ip = "127.0.0.1";
        uint16_t port = 9000;

        std::cout << "Send immediate...\n";
        bool ok = sched.send_now(ip, port, "Hello immediate\n");
        std::cout << "Immediate send: " << (ok ? "ok" : "failed") << "\n";

        std::cout << "Schedule one-shot after 3s\n";
        auto id1 = sched.send_after(ip, port, "Hello after 3s\n", 3);
        std::cout << "one-shot id: " << id1 << "\n";

        std::cout << "Schedule periodic every 2s\n";
        auto idp = sched.send_periodic(ip, port, "Periodic every 2s\n", 2);
        std::cout << "periodic id: " << idp << "\n";

        std::this_thread::sleep_for(std::chrono::seconds(8));

        std::cout << "Cancel periodic\n";
        sched.cancel(idp);

        std::this_thread::sleep_for(std::chrono::seconds(2));
        std::cout << "Exiting\n";
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }
    return 0;
}