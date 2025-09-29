#include <inc/types.h>
#ifndef JOS_INC_SYSCALL_H
#define JOS_INC_SYSCALL_H


/* system call numbers */
enum {
	SYS_cputs = 0,
	SYS_cgetc,
	SYS_getenvid,
	SYS_env_destroy,
	SYS_page_alloc,
	SYS_page_map,
	SYS_page_unmap,
	SYS_exofork,
	SYS_env_set_status,
	SYS_env_set_trapframe,
	SYS_env_set_pgfault_upcall,
	SYS_yield,
	SYS_ipc_try_send,
	SYS_ipc_recv,
	NSYSCALLS
};

int32_t syscall_fast(uint32_t num, uint32_t a1, uint32_t a2,
	uint32_t a3, uint32_t a4);


#endif /* !JOS_INC_SYSCALL_H */
