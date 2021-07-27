#include <kernel.h>
#include <klib.h>

int main()
{
    ioe_init();
    printf("?\n");
    cte_init(os->trap);  // 指定唯一中断处理程序
    printf("??\n");
    os->init();
    printf("???\n");
    // 以上只有一个处理器在执行（0号CPU）
    mpe_init(os->run);
    return 1;
}
