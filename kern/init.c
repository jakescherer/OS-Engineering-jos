/* See COPYRIGHT for copyright information. */

#include <inc/stdio.h>
#include <inc/string.h>
#include <inc/assert.h>

#include <kern/monitor.h>
#include <kern/console.h>
#include <kern/pmap.h>
#include <kern/kclock.h>
#include <kern/env.h>

#include <kern/trap.h>

#include <kern/sched.h>
#include <kern/picirq.h>
#include <kern/cpu.h>
#include <kern/spinlock.h>

static void boot_aps(void);
#include <inc/x86.h>


#define MSR_IA32_SYSENTER_CS    0x174
#define MSR_IA32_SYSENTER_ESP   0x175
#define MSR_IA32_SYSENTER_EIP   0x176


//LLM Prompt: Input the directions and asked for a template / broken down instructions

void sysenter_init(void) {
    // Set sysenter CS to kernel code segment (GD_KT)

    wrmsr(MSR_IA32_SYSENTER_CS, GD_KT, 0);

    // Set sysenter ESP to the top of the kernel stack (e.g., KSTACKTOP)
    wrmsr(MSR_IA32_SYSENTER_ESP, KSTACKTOP, 0);

    // Set sysenter EIP to our sysenter handler
    extern void sysenter_handler(void);
    wrmsr(MSR_IA32_SYSENTER_EIP, (uint32_t) sysenter_handler, 0);

    cprintf("sysenter initialized\n");
}


void
i386_init(void)
{
    extern char edata[], end[];

    // Clear the BSS section.
    memset(edata, 0, end - edata);

    // Initialize the console (needed before any cprintf).
    cons_init();

    cprintf("i386_init: 444544 decimal is %o octal!\n", 444544);

    // Initialize memory management.
    mem_init();

    // Initialize user environments and trap handling.
    env_init();
    trap_init();

    // Initialize sysenter for fast system calls.
    // sysenter_init();

    // Initialize multiprocessor support.
    mp_init();
    lapic_init();

    // Initialize the PIC for interrupts.
    pic_init();
	lock_kernel();

    // Acquire the big kernel lock (if needed) before waking up APs.
    // (Insert any kernel lock acquisition code here if required.)

    // Boot non-boot (AP) processors.
    boot_aps();

	// Start fs.
	ENV_CREATE(fs_fs, ENV_TYPE_FS);

#if defined(TEST)
    // Don't touch -- used by grading script!
    ENV_CREATE(TEST, ENV_TYPE_USER);
    // cprintf("i386_init: TEST environment created\n");
#else
	// Touch all you want.
	cprintf("i386_init: creating user_icode...\n");
	ENV_CREATE(user_icode, ENV_TYPE_USER);
	cprintf("i386_init: created user_icode, calling sched_yield\n");
#endif // TEST*

	// Should not be necessary - drains keyboard because interrupt has given up.
	kbd_intr();

    sched_yield();

}

// While boot_aps is booting a given CPU, it communicates the per-core
// stack pointer that should be loaded by mpentry.S to that CPU in
// this variable.
void *mpentry_kstack;

// Start the non-boot (AP) processors.
static void
boot_aps(void)
{
	extern unsigned char mpentry_start[], mpentry_end[];
	void *code;
	struct CpuInfo *c;

	// Write entry code to unused memory at MPENTRY_PADDR
	code = KADDR(MPENTRY_PADDR);
	memmove(code, mpentry_start, mpentry_end - mpentry_start);

	// Boot each AP one at a time
	for (c = cpus; c < cpus + ncpu; c++) {
		if (c == cpus + cpunum())  // We've started already.
			continue;

		// Tell mpentry.S what stack to use 
		mpentry_kstack = percpu_kstacks[c - cpus] + KSTKSIZE;
		// Start the CPU at mpentry_start
		lapic_startap(c->cpu_id, PADDR(code));
		// Wait for the CPU to finish some basic setup in mp_main()
		while(c->cpu_status != CPU_STARTED)
			;
	}
}

// Setup code for APs
void
mp_main(void)
{
	// We are in high EIP now, safe to switch to kern_pgdir 
	lcr3(PADDR(kern_pgdir));
	cprintf("SMP: CPU %d starting\n", cpunum());

	lapic_init();
	env_init_percpu();
	trap_init_percpu();
	xchg(&thiscpu->cpu_status, CPU_STARTED); // tell boot_aps() we're up

	// Now that we have finished some basic setup, call sched_yield()
	// to start running processes on this CPU.  But make sure that
	// only one CPU can enter the scheduler at a time!
	//
	// Your code here:

	lock_kernel();
	sched_yield();

}

/*
 * Variable panicstr contains argument to first call to panic; used as flag
 * to indicate that the kernel has already called panic.
 */
const char *panicstr;

/*
 * Panic is called on unresolvable fatal errors.
 * It prints "panic: mesg", and then enters the kernel monitor.
 */
void
_panic(const char *file, int line, const char *fmt,...)
{
	va_list ap;

	if (panicstr)
		goto dead;
	panicstr = fmt;

	// Be extra sure that the machine is in as reasonable state
	asm volatile("cli; cld");

	va_start(ap, fmt);
	cprintf("kernel panic on CPU %d at %s:%d: ", cpunum(), file, line);
	vcprintf(fmt, ap);
	cprintf("\n");
	va_end(ap);

dead:
	/* break into the kernel monitor */
	while (1)
		monitor(NULL);
}

/* like panic, but don't */
void
_warn(const char *file, int line, const char *fmt,...)
{
	va_list ap;

	va_start(ap, fmt);
	cprintf("kernel warning at %s:%d: ", file, line);
	vcprintf(fmt, ap);
	cprintf("\n");
	va_end(ap);
}

