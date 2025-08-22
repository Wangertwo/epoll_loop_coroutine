#include <iostream>
#include <coroutine>
#include <deque>
#include <chrono>
#include <queue>
#include <thread>

struct RepeatAwaiter
{
	bool await_ready() const noexcept { return false; }

	std::coroutine_handle<> await_suspend(std::coroutine_handle<> coroutine) const noexcept
	{
		if (coroutine.done())

			return std::noop_coroutine();
		else
			return coroutine;
	}

	void await_resume() const noexcept {}
};

struct PreviousAwaiter
{
	bool await_ready() const noexcept { return false; }

	std::coroutine_handle<> await_suspend(std::coroutine_handle<> coroutine) const noexcept
	{
		if (mPrevious)
			return mPrevious;
		else
			return std::noop_coroutine();
	}

	void await_resume() const noexcept {}

	std::coroutine_handle<>	mPrevious;
};

// 协程约定
template <class T>
struct Promise
{
	auto initial_suspend() noexcept
	{
		return std::suspend_always();
	}

	auto final_suspend() noexcept
	{
		return PreviousAwaiter(mPrevious);
	}

	auto unhandled_exception() noexcept
	{
		mException = std::current_exception();
	}

	auto yield_value(T ret) noexcept
	{
		new (&mResult) T(std::move(ret));
		return std::suspend_always();
	}

	void return_value(T ret) noexcept
	{
		new (&mResult) T(std::move(ret));
	}

	T result()
	{
		if (mException) [[unlikely]]
		{
			std::rethrow_exception(mException);
		}
		T ret = std::move(mResult);
		mResult.~T();
		return ret;
	}


	std::coroutine_handle<Promise> get_return_object()
	{
		return std::coroutine_handle<Promise>::from_promise(*this);
	}

	std::coroutine_handle<> mPrevious{};
	std::exception_ptr mException{};
	union
	{
		T mResult;
	};

	Promise() = default;
	Promise(Promise&&) = delete;
	~Promise() {};
};

template <>
struct Promise<void>
{
	auto initial_suspend() noexcept
	{
		return std::suspend_always();
	}

	auto final_suspend() noexcept
	{
		return PreviousAwaiter(mPrevious);
	}

	auto unhandled_exception() noexcept
	{
		mException = std::current_exception();
	}

	void return_void() noexcept
	{
	}

	void result()
	{
		if (mException) [[unlikely]]
		{
			std::rethrow_exception(mException);
		}
	}

	std::coroutine_handle<Promise> get_return_object()
	{
		return std::coroutine_handle<Promise>::from_promise(*this);
	}

	std::coroutine_handle<> mPrevious{};
	std::exception_ptr mException{};

	Promise() = default;
	Promise(Promise&&) = delete;
	~Promise() = default;
};

// 协程任务
template <class T = void>
struct Task
{
	using promise_type = Promise<T>;

	Task(std::coroutine_handle<promise_type> coroutine) noexcept
		: mCoroutine(coroutine)
	{
	}

	Task(Task&&) = delete;

	~Task()
	{
		mCoroutine.destroy();
	}

	struct Awaiter
	{
		bool await_ready() const noexcept
		{
			return false;
		}

		std::coroutine_handle<promise_type> await_suspend(std::coroutine_handle<> caller) const noexcept
		{
			mCoroutine.promise().mPrevious = caller;
			return mCoroutine;
		}

		void await_resume() const noexcept
		{
			return mCoroutine.promise().result();
		}

		std::coroutine_handle<promise_type> mCoroutine;
	};

	auto operator co_await() const noexcept
	{
		return Awaiter(mCoroutine);
	}

	operator std::coroutine_handle<>() const noexcept {
		return mCoroutine;
	}

	std::coroutine_handle<promise_type> mCoroutine;
};

// 基于超时机制的事件循环
struct Loop
{
	struct TimeEntry
	{
		std::chrono::system_clock::time_point expireTime;
		std::coroutine_handle<> coroutine;

		bool operator<(TimeEntry const& that) const noexcept {
			return expireTime > that.expireTime;
		}
	};

	std::deque<std::coroutine_handle<>>	mReadyQueue;
	std::priority_queue<TimeEntry> mTimerQueue;

	void addTask(std::coroutine_handle<> coroutine)
	{
		mReadyQueue.push_front(coroutine);
	}

	void addTimer(std::chrono::system_clock::time_point expireTime, std::coroutine_handle<> coroutine)
	{
		mTimerQueue.push({ expireTime, coroutine });
	}

	void runAll()
	{
		while (!mReadyQueue.empty() || !mTimerQueue.empty())
		{
			while (!mReadyQueue.empty())
			{
				auto task = mReadyQueue.front();
				mReadyQueue.pop_front();
				task.resume();
			}
			if (!mTimerQueue.empty())
			{
				auto nowTime = std::chrono::system_clock::now();
				auto timer = std::move(mTimerQueue.top());
				if (timer.expireTime < nowTime)
				{
					mTimerQueue.pop();
					timer.coroutine.resume();
				}
				else
				{
					std::this_thread::sleep_until(timer.expireTime);
				}
			}
		}
	}

	Loop& operator=(Loop&&) = delete;
};

// 单例
Loop& getLoop()
{
	static Loop loop;
	return loop;
}

struct SleepAwaiter
{
	bool await_ready() const noexcept { return false; }

	void await_suspend(std::coroutine_handle<> coroutine) const noexcept
	{
		getLoop().addTimer(mExpireTime, coroutine);
	}

	void await_resume() const noexcept {}

	std::chrono::system_clock::time_point mExpireTime;
};

Task<void> sleep_until(std::chrono::system_clock::time_point expireTime)
{
	co_await SleepAwaiter(expireTime);
	co_return;
}

Task<void> sleep_for(std::chrono::system_clock::duration duration)
{
	co_await SleepAwaiter(std::chrono::system_clock::now() + duration);
	co_return;
}


Task<int> hello1() {
	std::cout << "hello1 睡着了" << std::endl;
	co_await sleep_for(std::chrono::seconds(1));
	std::cout << "hello1 睡醒了" << std::endl;
	co_return 1;
}

Task<int> hello2() {
	std::cout << "hello2 睡着了" << std::endl;
	co_await sleep_for(std::chrono::seconds(2));
	std::cout << "hello2 睡醒了" << std::endl;
	co_return 2;
}

int main() {
	auto t1 = hello1();
	auto t2 = hello2();
	getLoop().addTask(t1);
	getLoop().addTask(t2);
	getLoop().runAll();
	std::cout << "主函数中得到hello1结果:" << t1.mCoroutine.promise().result() << "\n";
	std::cout << "主函数中得到hello2结果:" << t2.mCoroutine.promise().result();
	return 0;
}
