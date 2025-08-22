#pragma once

#include <include/task.hpp>
#include <include/error_handling.hpp>

#include <unistd.h>
#include <termios.h>

namespace co_async 
{

/* 异步非阻塞 */
inline AsyncFile asyncStdFile(int fileNo) 
{
    AsyncFile file(checkError(dup(fileNo)));
    file.setNonblock();
    return file;
}

/* 标准输入 */
inline AsyncFile async_stdin(bool noCanon = false, bool noEcho = false) 
{
    AsyncFile file = asyncStdFile(STDIN_FILENO);
    if ((noCanon || noEcho) && isatty(file.fileNo())) {
        struct termios tc;
        tcgetattr(file.fileNo(), &tc);
        if (noCanon) tc.c_lflag &= ~ICANON; // 规范模式
        if (noEcho) tc.c_lflag &= ~ECHO; // 回显模式
        tcsetattr(file.fileNo(), TCSANOW, &tc);
    }
    return file;
}

/* 标准输出 */
inline AsyncFile async_stdout() 
{
    return asyncStdFile(STDOUT_FILENO);
}

/* 标准错误 */
inline AsyncFile async_stderr()
{
    return asyncStdFile(STDERR_FILENO);
}

} // namespace co_async