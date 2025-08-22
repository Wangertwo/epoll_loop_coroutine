#pragma once

#include <include/task.hpp>
#include <include/generator.hpp>
#include <include/error_handling.hpp>
#include <include/epoll_loop.hpp>

#include <variant>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <netdb.h>
#include <cstring>


namespace co_async 
{

/* ip地址封装（ipv4、ipv6）*/
struct IpAddress 
{
    IpAddress(in_addr addr) : mAddr(addr) {}
    IpAddress(in6_addr addr) : mAddr(addr) {}
    IpAddress() = default;

    std::variant<in_addr, in6_addr> mAddr;
};    

/* ip地址解析 */
inline IpAddress ip_address(const char* ip) 
{
    in_addr ipv4 = {};
    in6_addr ipv6 = {};

    // 尝试字符串ip地址转二进制ip地址   
    if(checkError(inet_pton(AF_INET, ip, &ipv4))) 
    {
        return ipv4;
    }
    if(checkError(inet_pton(AF_INET6, ip,&ipv6))) 
    {
        return ipv6;
    }

    // 尝试域名解析
    hostent* hent = gethostbyname(ip);
    for(int i = 0; hent->h_addr_list[i]; ++i) 
    {
        if(hent->h_addrtype == AF_INET) 
        {
            std::memcpy(&ipv4, hent->h_addr_list[i], sizeof(in_addr));
            return ipv4;
        }
        if(hent->h_addrtype == AF_INET6) 
        {
            std::memcpy(&ipv6, hent->h_addr_list[i], sizeof(in6_addr));
            return ipv6;
        }
    }
    throw std::invalid_argument("invalid domain name or ip address");
}


/* 网络地址封装类，用于统一存储并表示 Unix 域套接字地址、IPv4 地址 和 IPv6 地址 */
/*
    sockaddr_in：ipv4地址结构体
    1、sin_family：地址族，固定为 AF_INET。
    2、sin_port：16 位端口号，网络字节序（big-endian）。
    3、sin_addr：IPv4 地址，struct in_addr，包含 4 字节 IPv4 地址。

    sockaddr_in6：ipv6地址结构体
    1、sin6_family：地址族，固定为 AF_INET6。
    2、sin6_port：16 位端口号，网络字节序。
    3、sin6_addr：IPv6 地址，struct in6_addr，包含 16 字节 IPv6 地址。

    sockaddr_un：Unix域套接字地址结构体
    1、sun_family：地址簇，AF_UNIX
    2、sun_path：地址
*/
struct SocketAddress 
{
    SocketAddress() = default;

    // Unix
    explicit SocketAddress(const char* path) 
    {
        sockaddr_un saddr = {};
        saddr.sun_family = AF_UNIX;
        std::strncpy(saddr.sun_path, path, sizeof(saddr.sun_path) - 1);
        std::memcpy(&mAddr, &saddr, sizeof(saddr));
        mAddrLen = static_cast<socklen_t>(sizeof(saddr));
    }

    // Ipv4
    explicit SocketAddress(in_addr host, int port) 
    {
        sockaddr_in saddr = {};
        saddr.sin_family = AF_INET;
        std::memcpy(&saddr.sin_addr, &host, sizeof(saddr.sin_addr));
        saddr.sin_port = htons(port);
        std::memcpy(&mAddr, &saddr, sizeof(saddr));
        mAddrLen = static_cast<socklen_t>(sizeof(saddr));
    }

    // Ipv6
    explicit SocketAddress(in6_addr host, int port) 
    {
        sockaddr_in6 saddr = {};
        saddr.sin6_family = AF_INET6;
        std::memcpy(&saddr.sin6_addr, &host, sizeof(saddr.sin6_addr));
        saddr.sin6_port = htons(port);
        std::memcpy(&mAddr, &saddr, sizeof(saddr));
        mAddrLen = static_cast<socklen_t>(sizeof(saddr));
    }

    sockaddr_storage mAddr{}; // 足够大且对齐，容纳任意类型的套接字地址
    socklen_t mAddrLen = 0;
};

/* 创建udp socket */
inline AsyncFile create_udp_socket(const SocketAddress& saddr) 
{
    AsyncFile sock(socket(saddr.mAddr.ss_family, SOCK_DGRAM, 0));
    return sock;
} 

/* std::visit(visitor = lambda, std::variant) */
inline SocketAddress socket_address(IpAddress ip, int port) 
{
    std::visit([&](const auto& addr) 
    {
        return SocketAddress(addr, port);
    }, ip.mAddr);
}

/* 通过文件描述符拿到SocketAddress */ 
inline SocketAddress SocketGetAddress(AsyncFile& file) 
{
    SocketAddress sa;
    sa.mAddrLen = sizeof(sa.mAddr);
    checkError(getsockname(file.fileNo(), (sockaddr*)&sa.mAddr, &sa.mAddrLen));
    return sa;
}

/**
 * @brief 获取指定 socket 选项的值
 * 
 * 通过调用 getsockopt 系统接口，从指定 socket 上读取指定层级和选项的当前值，
 * 并返回对应类型的值。
 * 
 * @tparam T 选项值的类型，通常是基础类型（如 int）或结构体
 * @param sock 管理 socket 文件描述符的 AsyncFile 对象
 * @param level 选项所在协议层，例如 SOL_SOCKET、IPPROTO_TCP 等
 * @param optId 具体选项标识符，如 SO_REUSEADDR、TCP_NODELAY 等
 * @return T 返回读取到的选项值
 * 
 * @throws std::system_error 当 getsockopt 调用失败时抛出异常
 */
template <class T>
inline T socketGetOption(AsyncFile& sock, int level, int optId) 
{
    T optVal;
    socklen_t optLen = (optVal);
    checkError(getsockopt(sock, level, optId, (sockaddr*)&optVal, &optLen));
    return optVal;
}

template <class T>
inline void socketSetOption(AsyncFile& sock, int level, int opt, const T& optVal) 
{
    checkError(setsockopt(sock.fileNo(), level, opt, (sockaddr*)&optVal, sizeof(optVal)));
}


/*
1、调用非阻塞 connect()，立即返回。
2、如果立即成功，res != -1，函数直接返回。
3、如果返回 -1 且 errno 是 EINPROGRESS，说明连接正在进行，需要异步等待。
4、挂起协程，等待 EPOLLOUT 事件。
5、事件触发后，通过 getsockopt 查询连接结果。
6、如果失败，抛异常；否则连接成功，恢复协程继续执行。
*/
inline Task<void> socket_connect(EpollLoop& loop, AsyncFile& sock, const SocketAddress& addr) 
{
    sock.setNonblock(); // 设置为非阻塞模式
    int res = checkErrorNonBlock(connect(sock.fileNo(), (sockaddr*)&addr, addr.mAddrLen), -1, EINPROGRESS);
    if(res == -1) [[unlikely]] 
    {
        co_await wait_file_event(loop, sock, EPOLLOUT); // 挂起协程，等待EPOLLOUT
        int err = socketGetOption<int>(sock, SOL_SOCKET, SO_ERROR); // 查询连接结果
        if(err != 0) [[unlikely]]
        {
            throw std::system_error(err, std::system_category(), "connect");
        }
    }
}

/* 创建tcp客户端 */
inline Task<AsyncFile> create_tcp_client(EpollLoop& loop, const SocketAddress& addr) 
{
    AsyncFile sock(socket(addr.mAddr.ss_family, SOCK_STREAM, 0));
    co_await socket_connect(loop, sock, addr);
    co_return sock;
}

/* 绑定 */
inline Task<void> socket_bind(EpollLoop& loop, AsyncFile& sock, const auto& addr, int backlog = SOMAXCONN) 
{
    sock.setNonblock();
    checkErrorNonBlock(bind(sock.fileNo(), (sockaddr const *)&addr.mAddr, addr.mAddrLen));
    co_await wait_file_event(loop, sock, EPOLLOUT);
    int err = socketGetOption<int>(sock, SOL_SOCKET, SO_ERROR);
    if(err != 0) [[unlikely]] 
    {
        throw std::system_error(err, std::system_category(), "connect");
    }
} 

/* 创建tcp服务器 */
inline Task<AsyncFile> create_tcp_server(EpollLoop &loop,
                                         SocketAddress const &addr) {
    AsyncFile sock(socket(addr.mAddr.ss_family, SOCK_STREAM, 0));
    co_await socket_bind(loop, sock, addr);
    co_return sock;
}

/* 监听 */
inline void socket_lieten(AsyncFile& sock, int backlog = SOMAXCONN) 
{
    checkError(listen(sock.fileNo(), backlog));
}

/* 关闭 */
inline void socket_shutdown(AsyncFile& sock, int flags = SHUT_RDWR) 
{
    checkError(shutdown(sock.fileNo(), flags));
}

/**
 * @brief 异步接受客户端连接并获取客户端地址
 * 
 * 该协程函数在指定的事件循环中，等待监听套接字可读（即有新的客户端连接请求），
 * 调用非阻塞的 accept4 接口接收客户端连接，并返回封装后的客户端套接字和客户端 IP 地址。
 * 支持 IPv4 和 IPv6 地址。
 * 
 * @tparam AddrType 表示客户端地址类型，通常为 in_addr (IPv4) 或 in6_addr (IPv6)
 * 
 * @param loop 事件循环对象，用于等待套接字事件
 * @param sock 监听套接字的 AsyncFile 封装对象
 * 
 * @return Task<std::tuple<AsyncFile, AddrType>> 协程任务，返回值包含：
 *         - AsyncFile：表示新接收的客户端套接字（非阻塞）
 *         - AddrType：客户端的 IP 地址
 * 
 * @throws std::system_error 当系统调用 accept4 失败时抛出异常
 * @throws std::runtime_error 当客户端地址族未知时抛出异常
 */
template <class AddrType>
inline Task<std::tuple<AsyncFile, AddrType>> socket_accept(EpollLoop &loop,
                                                           AsyncFile &sock) {
    struct sockaddr_storage sockAddr;
    socklen_t addrLen = sizeof(sockAddr);
    co_await wait_file_event(loop, sock, EPOLLIN); // 等待有新的客户端连接请求
    int res = checkError(accept4(sock.fileNo(), (struct sockaddr *)&sockAddr,
                                 &addrLen, SOCK_NONBLOCK));
    AddrType addr;
    if (sockAddr.ss_family == AF_INET) {
        addr = ((struct sockaddr_in *)&sockAddr)->sin_addr;
    } else if (sockAddr.ss_family == AF_INET6) {
        addr = ((struct sockaddr_in6 *)&sockAddr)->sin6_addr;
    } else [[unlikely]] {
        throw std::runtime_error("unknown address family");
    }
    co_return {AsyncFile(res), addr};
}

} // namespace co_async
