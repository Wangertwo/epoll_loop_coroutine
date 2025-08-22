#include <include/epoll_loop.hpp>
#include <include/task.hpp>
#include <include/timer_loop.hpp>

#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <iostream>
#include <span>
#include <cstring>

using namespace std::chrono_literals;

int main() 
{
    int attr = 1;
    ioctl(0, FIONBIO, &attr);

    int epfd = epoll_create1(0);

    struct epoll_event event;
    event.events = EPOLLIN;
    event.data.ptr = 0;

    epoll_ctl(epfd, EPOLL_CTL_ADD, 0, &event);

    while(true)  
    {
        struct epoll_event epbuf[10];
        int res = epoll_wait(epfd, epbuf, 10, 1000);
        if (res == -1) {
            std::cout << "epoll出错了:" << strerror(errno) << std::endl;
        }
        if (res == 0) {
            std::cout << "epoll等待1s~" << std::endl;
        }
        for(int i = 0; i < res; ++i) 
        {
            int fd = epbuf[i].data.fd;
            char c;
            while(true) 
            {
                int len = read(fd, &c, 1);
                if(len <= 0) 
                {
                    if(errno == EWOULDBLOCK) // 阻塞
                    {
                        std::cout << "read阻塞了" << std::endl; 
                        break;
                    }
                    std::cout << "read出错了:" << strerror(errno) << std::endl;
                }
                std::cout << c << std::endl;
            }
        }
    }
    return 0;
}