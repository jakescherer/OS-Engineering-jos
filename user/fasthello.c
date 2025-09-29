#include <inc/lib.h>
#include <inc/syscall.h>  // Ensure this is included so that syscall_fast is declared
#include <inc/string.h>

void
umain(int argc, char **argv)
{
    syscall_fast(SYS_cputs, (uint32_t)"hello, world via fast syscall\n",
                 (uint32_t)strlen("hello, world via fast syscall\n"), 0, 0);
    int32_t envid = syscall_fast(SYS_getenvid, 0, 0, 0, 0);
    cprintf("fast syscall: i am environment %08x\n", envid);
}
