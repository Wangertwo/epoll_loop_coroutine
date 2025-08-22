#pragma once

#include "epoll_loop.hpp"
#include "timer_loop.hpp"

#include <thread>

namespace co_async 
{
    struct async_loop 
    {

        bool run() 
        {
            while(true) 
            {
                auto timeout = mTimerLoop.run();
                if(mEpollLoop.hasEvent()) 
                    mEpollLoop.run(timeout);
                else if(timeout) 
                    std::this_thread::sleep_for(*timeout);
                else return false;
            }
        }

        operator EpollLoop&() 
        {
            return mEpollLoop;
        }

        operator TimerLoop&() 
        {
            return mTimerLoop;
        }

    private:
        EpollLoop mEpollLoop;
        TimerLoop mTimerLoop;
    };
} // namespace co_async