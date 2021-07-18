#include <kernel.h>
#include <klib.h>

int main()
{
    os->init();
    // will be changed when OJ test
    mpe_init(os->run);
    return 1;
}
