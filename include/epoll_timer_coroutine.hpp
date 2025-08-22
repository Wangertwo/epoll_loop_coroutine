#pragma

#include <cstring>
#include <source_location>
#include <system_error>
#include <cerrno>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <thread>
#include <iostream>
#include <filesystem>

#include <include/timer_loop.hpp>
#include <include/task.hpp>
#include <include/return_previous.hpp>
#include <include/concepts.hpp>
#include <include/when_any.hpp>

using namespace std::chrono_literals;
using EpollFileMask = std::uint32_t;

namespace co_async {

auto checkError(auto res, std::source_location const &loc = std::source_location::current()) {
    if (res == -1) [[unlikely]] {
        throw std::system_error(errno, std::system_category(),
                                (std::string)loc.file_name() + ":" + std::to_string(loc.line()));
    }
    return res;
}

struct EpollFilePromise : Promise<void> {
    auto get_return_object() {
        return std::coroutine_handle<EpollFilePromise>::from_promise(*this);
    }

    EpollFilePromise &operator=(EpollFilePromise &&) = delete;

    inline ~EpollFilePromise();

    struct EpollLoop *mLoop;
    int mFileNo;
    uint32_t mEvents;
};

struct EpollLoop {
    void addListener(EpollFilePromise &promise) {
        struct epoll_event event;
        event.events = promise.mEvents;
        event.data.ptr = &promise;
        checkError(epoll_ctl(mEpoll, EPOLL_CTL_ADD, promise.mFileNo, &event));
    }

    void removeListener(int fileNo) {
        checkError(epoll_ctl(mEpoll, EPOLL_CTL_DEL, fileNo, NULL));
    }

    void tryRun(int timeout) {
        int res = checkError(epoll_wait(mEpoll, mEventBuf, std::size(mEventBuf), timeout));
        for (int i = 0; i < res; i++) {
            auto &event = mEventBuf[i];
            auto &promise = *(EpollFilePromise *)event.data.ptr;
            std::coroutine_handle<EpollFilePromise>::from_promise(promise).resume();
        }
    }

    EpollLoop &operator=(EpollLoop &&) = delete;
    ~EpollLoop() {
        close(mEpoll);
    }

    int mEpoll = checkError(epoll_create1(0));
    struct epoll_event mEventBuf[64];
};

EpollFilePromise::~EpollFilePromise() {
    if (mLoop) {
        mLoop->removeListener(mFileNo);
    }
}

struct EpollFileAwaiter {
    bool await_ready() const noexcept {
        return false;
    }

    void await_suspend(std::coroutine_handle<EpollFilePromise> coroutine) const {
        auto &promise = coroutine.promise();
        promise.mLoop = &mLoop;
        promise.mFileNo = mFileNo;
        promise.mEvents = mEvents;
        mLoop.addListener(promise);
    }

    void await_resume() const noexcept {}

    using ClockType = std::chrono::system_clock;

    int mFileNo;
    uint32_t mEvents;
    EpollLoop &mLoop;
};

}

co_async::EpollLoop epoll_loop;
co_async::TimerLoop timer_loop;

inline co_async::Task<void, co_async::EpollFilePromise> 
wait_file(co_async::EpollLoop& loop, co_async::AsyncFile& file, EpollFileMask events) 
{
    co_await co_async::EpollFileAwaiter{.mFileNo = file.fileNo(), .mEvents = events | EPOLLONESHOT, .mLoop = loop};
}

inline co_async::Task<void, co_async::EpollFilePromise> 
wait_file(co_async::EpollLoop& loop, int fileNo, EpollFileMask events) 
{
    co_await co_async::EpollFileAwaiter{.mFileNo = fileNo, .mEvents = events | EPOLLONESHOT, .mLoop = loop};
}


co_async::Task<std::string> reader() 
{
    auto which = co_await when_any(wait_file(epoll_loop, 0, EPOLLIN), sleep_for(timer_loop, 1s));
    if(which.index() != 0)
    {
        co_return "超过1秒没有收到任何输入";
    }
    std::string s;
    while (true) {
        char c;
        ssize_t len = read(0, &c, 1);
        if (len == -1) {
            if (errno != EWOULDBLOCK) [[unlikely]] {
                throw std::system_error(errno, std::system_category());
            }
            break;
        }
        s.push_back(c);
    }
    co_return s;
}

// 分块读取，从小到大
co_async::Task<std::string> file_reader(int fileNo) 
{
    co_await wait_file(epoll_loop, fileNo, EPOLLIN);
    std::string s;
    size_t chunk = 8;
    while (true) {
        char c;
        size_t exist = s.size();
        s.resize(exist + chunk);
        ssize_t len = read(fileNo, s.data() + exist, chunk);
        if (len == -1) {
            if (errno != EWOULDBLOCK) [[unlikely]] {
                throw std::system_error(errno, std::system_category());
            }
        }
        if (len != chunk) {
            s.resize(exist + len);
            break;
        }
        if (chunk < 65536)
            chunk *= 4;
    }
    co_return s;
}

// 读字符串
co_async::Task<std::string> read_string(co_async::AsyncFile& file) 
{
    co_await wait_file(epoll_loop, file, EPOLLIN);
    std::string s;
    std::size_t chunk = 8;
    while(true) 
    {
        std::size_t exist = s.size();
        s.resize(exist + chunk);
        std::span<char> buffer(s.data() + exist, chunk);
        auto len = read(file.fileNo(), buffer.data(), buffer.size());
        if(len != chunk) 
        {
            s.resize(exist + len);
            break;
        }
        if(chunk < 65563) 
        {
            chunk *= 4;
        }
    }
}

co_async::Task<void> async_main() 
{
    while(true) 
    {
        std::string s = co_await reader();
        std::cout << s << std::endl;
        if(s == "quit\n") break;
    }
}

co_async::Task<void> async_file_reader_main() 
{
    int file = co_async::checkError(open("/dev/stdin", O_RDONLY | O_NONBLOCK));
    while (true) {
        std::string s = co_await file_reader(file);
        std::cout << "读到了" << s;
        if (s == "quit\n") break;
    }
}

co_async::Task<void> async_file_main() 
{
    co_async::AsyncFile file(STDIN_FILENO);
    while(true) 
    {
        std::string s = co_await read_string(file);
        std::cout << "读到了 " << s;
        if(s == "quit\n") break;
    }

}