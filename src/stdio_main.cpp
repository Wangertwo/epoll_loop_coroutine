#include <include/istream.hpp>
#include <include/stdio.hpp>

int main()  
{
    co_async::run_task(co_async::loop, amain());
    return 0;
}