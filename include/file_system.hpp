#pragma once

#include <filesystem>
#include <unistd.h>
#include <fcntl.h>

#include <include/epoll_loop.hpp>

namespace co_async 
{

enum class OpenMode : int {
    Read = O_RDONLY,
    Write = O_WRONLY | O_TRUNC | O_CREAT,
    ReadWrite = O_RDWR | O_CREAT,
    Append = O_WRONLY | O_APPEND | O_CREAT,
};

Task<AsyncFile> open_fs_file(EpollLoop& loop, std::filesystem::path path, OpenMode mode, mode_t access = 0644) 
{
    int flags = (int)mode;
    auto res = checkError(open(path.c_str(), flags, access));
    AsyncFile file(res);
    co_return file;
}

} // namespace co_async