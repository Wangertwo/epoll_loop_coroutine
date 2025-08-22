#pragma once 

#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <coroutine>
#include <iostream>
#include <chrono>

#include <include/task.hpp>

using EpollFileMask = std::uint32_t;

namespace co_async {
    
struct EpollFilePromise : Promise<void> {
    auto get_return_object() {
        return std::coroutine_handle<EpollFilePromise>::from_promise(*this);
    }

    EpollFilePromise &operator=(EpollFilePromise &&) = delete;

    int mFileNo;
    EpollFileMask mEvents;
};

struct EpollLoop {
    void addListener(EpollFilePromise &promise) {
        struct epoll_event event;
        event.events = promise.mEvents;
        event.data.ptr = &promise;
        checkError(epoll_ctl(mEpoll, EPOLL_CTL_ADD, promise.mFileNo, &event));
    }

    void tryRun() {
        struct epoll_event ebuf[10];
        int res = checkError(epoll_wait(mEpoll, ebuf, 10, -1)); // 在这里阻塞等待输入
        for (int i = 0; i < res; i++) {
            auto &event = ebuf[i];
            auto &promise = *(EpollFilePromise *)event.data.ptr;
            checkError(epoll_ctl(mEpoll, EPOLL_CTL_DEL, promise.mFileNo, NULL));
            std::coroutine_handle<EpollFilePromise>::from_promise(promise).resume();
        }
    }

    EpollLoop &operator=(EpollLoop &&) = delete;
    ~EpollLoop() {
        close(mEpoll);
    }

    int mEpoll = checkError(epoll_create1(0));
};

struct EpollFileAwaiter {
    bool await_ready() const noexcept {
        return false;
    }

    void await_suspend(std::coroutine_handle<EpollFilePromise> coroutine) const {
        auto &promise = coroutine.promise();
        promise.mFileNo = mFileNo;
        promise.mEvents = mEvents;
        loop.addListener(promise);
        std::cout << "here await_suspend" << std::endl;
    }

    void await_resume() const noexcept {}

    using ClockType = std::chrono::system_clock;

    EpollLoop &loop;
    int mFileNo;
    EpollFileMask mEvents;
};

inline Task<void, EpollFilePromise>
wait_file(EpollLoop &loop, int fileNo, EpollFileMask events) {
    std::cout << "here wait_file" << std::endl;
    co_await EpollFileAwaiter(loop, fileNo, events);
}

} // namespace co_async

co_async::EpollLoop loop;

co_async::Task<std::string> reader() {
    co_await wait_file(loop, 0, EPOLLIN);
    std::cout << "here reader" << std::endl;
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

co_async::Task<void> async_main() {
    while (true) {
        auto s = co_await reader();
        std::cout << "读到了" << s << std::endl;
        if (s == "quit\n") break;
    }
}


