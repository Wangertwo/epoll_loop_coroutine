#pragma once

#include <include/task.hpp>
#include <include/async_loop.hpp>
#include <include/stdio.hpp>
#include <include/generator.hpp>

#include <coroutine>
#include <vector>
#include <iostream>

namespace co_async 
{
 
async_loop loop;    

struct Istream
{
    AsyncFile mFileNo;
    std::vector<char> mBuffer;
    std::size_t mIndex;
    std::size_t mEnd;

    Istream(AsyncFile&& fileNo, std::size_t bufferSize = 1024) 
        : mFileNo(std::move(fileNo)), mBuffer(bufferSize) {}

    Task<> refillBuffer() 
    {
        mEnd = co_await read_file(loop, mFileNo, mBuffer);
        mIndex = 0;
    }

    Task<char> getChar() 
    {
        if(mIndex == mEnd) 
        {
            co_await refillBuffer();
        }
        co_return mBuffer[mIndex++];
    }

    Task<std::string> getLine(char eol = '\n') 
    {
        std::string s;
        while(true) 
        {
            char c = co_await getChar();
            s.push_back(c);
            if(c == eol) break;
        }
        co_return s;
    }

    // Task<std::string> getLine(std::string_view eol) 
    // {
    //     std::string s;
    //     while(true) 
    //     {
    //         char c = co_await getChar();
    //         s.push_back(c);
    //         if(s.ends_with(eol)) break; // 字符串s以eol为结尾
    //     }
    //     co_return s;
    // }

    Generator<char> getLine(std::string_view eol) 
    {
        if(eol.empty()) [[unlikely]] 
            co_return;

        while(true) 
        {
            char ch = co_await getChar();
            if(ch == eol[0]) 
            {
                std::size_t i;
                for(i = 1; i < eol.size(); ++i) 
                {
                    char c = co_await getChar();
                    if(c != eol[i]) 
                        break;
                }

                if(i == eol.size()) 
                    co_return;

                for(std::size_t j = 0; j < i; ++j) 
                    co_yield eol[j];
                continue;    
            }
            co_yield ch;
        }
    }
};

} // namespace co_async

template <class S = std::string, class Chunk> 
co_async::Task<S> string_join(co_async::Generator<Chunk>&& gen) 
{
    S s;
    while(auto c = co_await gen) 
    {
        if(c) s += *c;
    }
    co_return s;
}

template <class S = std::string, class Chunk, class Delim>
co_async::Task<S> string_join(co_async::Generator<Chunk>&& gen, Delim delim)
{
    S s;
    if(auto c = co_await gen) 
    {
        s += *c;
        while(auto c = co_await gen)
        {
            s += delim;
            s += *c;
        }
    }
    co_return s;
}

co_async::Task<> amain() 
{
    auto a = co_async::async_stdin();
    co_async::Istream ain(std::move(a), 32);
    while(true) 
    { // stdin: User_Agent: co_async
        std::string s = co_await string_join(ain.getLine(": "), ',');
        std::cout << "读到了 " << s << std::endl;
        s = co_await string_join(ain.getLine("\n"));
        std::cout << "读到了 " << s << std::endl;
        if(s == "quit\n") break;
    }
    co_return;
}