#include "BitsWorker.h"
#include <iostream>
int main()
{
    try
    {
        bits::Worker worker;
        worker.Stop();
        std::cout << "bits_worker_lifecycle=passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
