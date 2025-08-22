#pragma once

#include <coroutine>
#include <include/task.hpp>

namespace co_async 
{

struct ReturnPreviousPromise 
{
    auto get_return_object() 
    {
        return std::coroutine_handle<ReturnPreviousPromise>::from_promise(*this);
    }

    auto initial_suspend() noexcept
    {
        return std::suspend_always();
    }

    auto final_suspend() noexcept 
    {
        return PreviousAwaiter(mPrevious); // 恢复到调用者协程
    }

    void return_value(std::coroutine_handle<> previous) noexcept // co_return 拿到下一个要恢复的协程句柄
    {
        mPrevious = previous;
    }

    void unhandled_exception() {
        throw;
    }

    std::coroutine_handle<> mPrevious;

    ReturnPreviousPromise& operator=(ReturnPreviousPromise&&) = delete;
};    

struct [[nodiscard]] ReturnPreviousTask 
{
    using promise_type = ReturnPreviousPromise;

    ReturnPreviousTask(std::coroutine_handle<promise_type> coroutine) 
        : mCoroutine(coroutine) {}

    ~ReturnPreviousTask() 
    {
        mCoroutine.destroy();
    }

    ReturnPreviousTask& operator=(ReturnPreviousTask&&) = delete;
    std::coroutine_handle<promise_type> mCoroutine;
};


} // namespace co_async