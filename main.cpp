#include <chrono>
#include <atomic>
#include <memory>
#include <thread>
#include <functional>
#include <iostream>
#include <exception>

using namespace std::chrono_literals;

void StartThread(
    std::thread& thread,
    std::atomic<bool>& running,
    std::function<bool(void)> Process,             // take by value so I can move it into the thread
    const std::chrono::seconds timeout)
{
    // Capture a pointer to the atomic and move the Process into the thread closure.
    thread = std::thread(
        [running_ptr = &running, proc = std::move(Process), timeout]()
        {
            try
            {
                auto start = std::chrono::high_resolution_clock::now();
                while (running_ptr->load(std::memory_order_acquire))
                {
                    bool aborted = proc();

                    auto now = std::chrono::high_resolution_clock::now();
                    if (aborted || (now - start) > timeout)
                    {
                        running_ptr->store(false, std::memory_order_release);
                        break;
                    }
                }
            }
            catch (const std::exception& ex)
            {
                std::cerr << "Thread caught exception: " << ex.what() << '\n';
                running_ptr->store(false, std::memory_order_release);
            }
            catch (...)
            {
                std::cerr << "Thread caught unknown exception\n";
                running_ptr->store(false, std::memory_order_release);
            }
        });
}

int main(int argc, char **argv)
{
    std::atomic<bool> my_running = true;
    std::thread my_thread1, my_thread2;
    // Use atomic counters if you might read them concurrently; here I read after join so plain ints are OK.
    std::atomic<int> loop_counter1{0}, loop_counter2{0};

    // start actions in separate threads and wait for them

    StartThread(
        my_thread1,
        my_running,
        [&]()
        {
            // "some actions" simulated with waiting
            std::this_thread::sleep_for(std::chrono::milliseconds(2000));
            loop_counter1.fetch_add(1, std::memory_order_relaxed);
            return false;
        },
        10s); // loop timeout

    StartThread(
        my_thread2,
        my_running,
        [&]()
        {
            // "some actions" simulated with waiting
            static int local = 0; // or capture an outer variable; here I use atomic loop_counter2 instead
            if (loop_counter2.load(std::memory_order_relaxed) < 5)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1000));
                loop_counter2.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
            return true;
        },
        10s); // loop timeout


    my_thread1.join();
    my_thread2.join();

    // print execution loop counters
    std::cout << "C1: " << loop_counter1.load() << " C2: " << loop_counter2.load() << std::endl;
    return 0;
}