#include <include/epoll_timer_coroutine.hpp>

int main() 
{
    int attr = 1;
    ioctl(0, FIONBIO, &attr);

    auto t = async_file_reader_main();
    t.mCoroutine.resume();
    while (!t.mCoroutine.done()) {
        if (auto delay = timer_loop.run()) {
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(*delay).count();
            epoll_loop.tryRun(ms);
        } else {
            epoll_loop.tryRun(-1);
        }
    }

    return 0;
}

