#pragma once

#include <memory>
#include <span>

#include <include/task.hpp>

namespace co_async 
{

struct EOFException {};    

template <class Reader>
struct IStreamBase 
{
public:
    explicit IStreamBase(std::size_t bufferSize = 8192) 
        : mBuffer(std::make_unique<char[]>(bufferSize)), mBufferSize(bufferSize) {}

    IStreamBase& operator=(IStreamBase&&) = default;
    IStreamBase(IStreamBase&&) = default;

    Task<char> getchar() 
    {
        if(bufferEmpty()) 
        {
            co_await fillBuffer();   
        }
        char c = mBuffer[mIndex];
        ++mIndex;
        co_return c;
    }

    Task<std::string> getline(char eol = '\n') {
        std::string s;
        while (true) {
            char c = co_await getchar();
            if (c == eol) {
                break;
            }
            s.push_back(c);
        }
        co_return s;
    }

    Task<std::string> getline(std::string_view eol) {
        std::string s;
        while (true) {
            char c = co_await getchar();
            if (c == eol[0]) {
                std::size_t i;
                for (i = 1; i < eol.size(); ++i) {
                    char c = co_await getchar();
                    if (c != eol[i]) {
                        break;
                    }
                }
                if (i == eol.size()) {
                    break;
                }
                for (std::size_t j = 0; j < i; ++j) {
                    s.push_back(eol[j]);
                }
                continue;
            }
            s.push_back(c);
        }
        co_return s;
    }

    Task<std::string> getn(std::size_t n) {
        std::string s;
        for (std::size_t i = 0; i < n; i++) {
            char c = co_await getchar();
            s.push_back(c);
        }
        co_return s;
    }

private:
    Task<> fillBuffer() 
    {
        auto *that = static_cast<Reader*>(this);
        auto len = that->read(std::span<char>(mBuffer.get(), mBufferSize));
        mIndex = 0;
        if(len == 0) [[unlikely]] 
        {
            throw EOFException;
        }
    }

    bool bufferEmpty() 
    {
        return mIndex == mEnd;
    }

private:
    std::unique_ptr<char[]> mBuffer;
    std::size_t mIndex{};
    std::size_t mEnd{};
    std::size_t mBufferSize{};
};
    
template <class Writer> 
struct OStreamBase
{
public:
    explicit OStreamBase(std::size_t bufferSize = 8192)
        : mBuffer(std::make_unique<char[]>(bufferSize)), mBufferSize(bufferSize) {}

    OStreamBase& operator=(OStreamBase) = default;
    OStreamBase(OStreamBase&&) = default;
    
    Task<> putchar(char ch) 
    {
        if(bufferFull()) 
        {
            co_await flush();
        }
        mBuffer[mIndex] = ch;
        ++mIndex;
    }

    Task<> puts(std::string_view s) {
        for (char c: s) {
            co_await putchar(c);
        }
    }
private:
    bool bufferFull() 
    {
        return mIndex == mBufferSize;
    }

    Task<> flush() {
        if (mIndex) [[likely]] {
            auto *that = static_cast<Writer *>(this);
            auto buf = std::span(mBuffer.get(), mIndex);
            auto len = co_await that->write(buf);
            while (len != buf.size()) [[unlikely]] {
                buf = buf.subspan(len);
                len = co_await that->write(buf);
            }
            if (len == 0) [[unlikely]] {
                throw EOFException();
            }
            mIndex = 0;
        }
    }

private:
    std::unique_ptr<char[]> mBuffer;
    std::size_t mIndex{};
    std::size_t mBufferSize{};
};

template <class StreamBuf>
struct IOStreamBase : public IStreamBase<StreamBuf>, OStreamBase<StreamBuf> 
{
    explicit IOStreamBase(std::size_t bufferSize = 8192) 
        : IStreamBase<StreamBuf>(bufferSize), 
          OStreamBase<StreamBuf>(bufferSize) {}
};


/*
    CRTP和多重继承
    IOStream<StreamBuf> ：奇异递归，最为模板参数给到IOSteamBase，这样底层缓冲区管理类就可以使用上层的read和write接口了
    StreamBuf：具体的读写行为（文件读写、网络套接字通信、内存缓冲区）
    requires：确保StreamBuf能够被正确初始化
    std::forward<Args>(args)... 完美转发
*/
template <class StreamBuf>
struct [[nodiscard]] IOStream : IOStreamBase<IOStream<StreamBuf>>, StreamBuf {
    template <class... Args>
        requires std::constructible_from<StreamBuf, Args...> 
    explicit IOStream(Args &&...args)
        : IOStreamBase<IOStream<StreamBuf>>(),
          StreamBuf(std::forward<Args>(args)...) {}

    IOStream() = default;
};

template <class StreamBuf>
struct [[nodiscard]] OStream : OStreamBase<OStream<StreamBuf>>, StreamBuf {
    template <class... Args>
        requires std::constructible_from<StreamBuf, Args...>
    explicit OStream(Args &&...args)
        : OStreamBase<OStream<StreamBuf>>(),
          StreamBuf(std::forward<Args>(args)...) {}

    OStream() = default;
};

template <class StreamBuf>
struct [[nodiscard]] IStream : IStreamBase<OStream<StreamBuf>>, StreamBuf {
    template <class... Args>
        requires std::constructible_from<StreamBuf, Args...>
    explicit IStream(Args &&...args)
        : IStreamBase<IStream<StreamBuf>>(),
          StreamBuf(std::forward<Args>(args)...) {}

    IStream() = default;
};

} // namespace co_async