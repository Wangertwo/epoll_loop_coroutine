#pragma once

#include <span>
#include <utility>
#include <string>

#include <include/stream_base.hpp>
#include <include/epoll_loop.hpp>
#include <include/stdio.hpp>

namespace co_async 
{

struct FileBuf 
{
    AsyncFile mFileNo;
    EpollLoop* mLoop;

    explicit FileBuf(EpollLoop& loop, AsyncFile&& fileNo) 
        : mLoop(&loop), mFileNo(std::move(fileNo)) {}

    FileBuf() noexcept : mLoop(nullptr) {}

    Task<std::size_t> read(std::span<char> buffer) 
    {
        return read_file(*mLoop, mFileNo, buffer);
    }

    Task<std::size_t> write(std::span<const char> buffer) 
    {
        return write_file(*mLoop, mFileNo, buffer);
    }
};

struct StdioBuf {
    EpollLoop *mLoop;
    AsyncFile mFileIn;
    AsyncFile mFileOut;

    StdioBuf(EpollLoop &loop)
        : mLoop(&loop),
          mFileIn(async_stdin(true)),
          mFileOut(async_stdout()) {}

    StdioBuf(EpollLoop &loop, AsyncFile &&fileIn, AsyncFile &&fileOut)
        : mLoop(&loop),
          mFileIn(std::move(fileIn)),
          mFileOut(std::move(fileOut)) {}

    StdioBuf() noexcept : mLoop(nullptr) {}

    Task<std::size_t> read(std::span<char> buffer) {
        return read_file(*mLoop, mFileIn, buffer);
    }

    Task<std::size_t> write(std::span<char const> buffer) {
        return write_file(*mLoop, mFileOut, buffer);
    }
};

struct StringReadBuf 
{
    std::string_view mStringView;
    std::size_t mPosition;
    
    StringReadBuf() noexcept : mPosition(0) {}

    StringReadBuf(std::string_view stringView) 
        : mStringView(stringView), mPosition(0) {}

    Task<std::size_t> read(std::span<char> buffer) 
    {
        std::size_t size = std::min(buffer.size(), mStringView.size() - mPosition);
        std::copy_n(mStringView.begin() + mPosition, size, buffer.begin());
        mPosition += size;
        co_return size;
    }
};

struct StringWriteBuf 
{
    std::string mString;

    StringWriteBuf() noexcept {}

    StringWriteBuf(std::string&& string)
        : mString(std::move(string)) {} 
    
    Task<std::size_t> write(std::span<const char> buffer) 
    {
        mString.append(buffer.data(), buffer.size());
        co_return buffer.size();
    }
};

using FileIStream = IStream<FileBuf>;
using FileOStream = OStream<FileBuf>;
using FileStream  = IOStream<FileBuf>;
using StdioStream = IOStream<StdioBuf>;
using StringIStream = IStream<StringReadBuf>;
using StringOStream = OStream<StringWriteBuf>;

} // co_async