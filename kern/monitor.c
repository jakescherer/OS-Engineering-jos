// Simple command-line kernel monitor useful for
// controlling the kernel and exploring the system interactively.

#include <inc/stdio.h>
#include <inc/string.h>
#include <inc/memlayout.h>
#include <inc/assert.h>
#include <inc/x86.h>
#include <inc/mmu.h>

#include <kern/console.h>
#include <kern/monitor.h>
#include <kern/kdebug.h>
#include <kern/pmap.h>
#include <kern/trap.h>

#include <kern/env.h>

#define CMDBUF_SIZE	80	// enough for one VGA text line


struct Command {
	const char *name;
	const char *desc;
	// return -1 to force monitor to exit
	int (*func)(int argc, char** argv, struct Trapframe* tf);
};

// LAB 1: add your command to here...
static struct Command commands[] = {
	{ "help", "Display this list of commands", mon_help },
	{ "kerninfo", "Display information about the kernel", mon_kerninfo },
	{ "showmappings", "Display page mappings", mon_showmappings },
    { "backtrace", "Display stack trace", mon_backtrace },
    { "setperm", "Set page permissions", mon_setperm },
    { "dumpmem", "Dump memory contents", mon_dumpmem },
	{ "showpgdir", "Print kern_pgdir address", mon_showpgdir },
	{ "showpdir" , "Print page mapping info", mon_showpdir},
    { "si", "Single step one instruction", mon_si },
};


/***** Implementations of basic kernel monitor commands *****/

int
mon_help(int argc, char **argv, struct Trapframe *tf)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(commands); i++)
		cprintf("%s - %s\n", commands[i].name, commands[i].desc);
	return 0;
}

int
mon_kerninfo(int argc, char **argv, struct Trapframe *tf)
{
	extern char _start[], entry[], etext[], edata[], end[];

	cprintf("Special kernel symbols:\n");
	cprintf("  _start                  %08x (phys)\n", _start);
	cprintf("  entry  %08x (virt)  %08x (phys)\n", entry, entry - KERNBASE);
	cprintf("  etext  %08x (virt)  %08x (phys)\n", etext, etext - KERNBASE);
	cprintf("  edata  %08x (virt)  %08x (phys)\n", edata, edata - KERNBASE);
	cprintf("  end    %08x (virt)  %08x (phys)\n", end, end - KERNBASE);
	cprintf("Kernel executable memory footprint: %dKB\n",
		ROUNDUP(end - entry, 1024) / 1024);
	return 0;
}

int mon_backtrace(int argc, char **argv, struct Trapframe *tf) {
	// LAB 1: Your code here.
    // HINT 1: use read_ebp().
    // HINT 2: print the current ebp on the first line (not current_ebp[0])
	uintptr_t *baseptr = (uintptr_t *)read_ebp();
	struct Eipdebuginfo info;
  	cprintf("Stack backtrace:\n");
	while (baseptr != 0) {
		// Print the current stack frame
		cprintf("  ebp %08x  eip %08x  args %08x %08x %08x %08x %08x\n",
				baseptr,     // Current base pointer
				baseptr[1],  // Return address (eip)
				baseptr[2],  // Argument 1
				baseptr[3],  // Argument 2
				baseptr[4],  // Argument 3
				baseptr[5],  // Argument 4
				baseptr[6]); // Argument 5
		if (debuginfo_eip(baseptr[1], &info) == 0) {
		cprintf("         %s:%d: %.*s+%d\n",
				info.eip_file,                  // File name
				info.eip_line,                  // Line number
				info.eip_fn_namelen,            // Function name length
				info.eip_fn_name,               // Function name
				baseptr[1] - info.eip_fn_addr); // Offset in function
		}

		// Move to the previous stack frame
		baseptr = (uintptr_t *)baseptr[0];
	}
	
	return 0;
}



/***** Kernel monitor command interpreter *****/

#define WHITESPACE "\t\r\n "
#define MAXARGS 16

static int
runcmd(char *buf, struct Trapframe *tf)
{
	int argc;
	char *argv[MAXARGS];
	int i;

	// Parse the command buffer into whitespace-separated arguments
	argc = 0;
	argv[argc] = 0;
	while (1) {
		// gobble whitespace
		while (*buf && strchr(WHITESPACE, *buf))
			*buf++ = 0;
		if (*buf == 0)
			break;

		// save and scan past next arg
		if (argc == MAXARGS-1) {
			cprintf("Too many arguments (max %d)\n", MAXARGS);
			return 0;
		}
		argv[argc++] = buf;
		while (*buf && !strchr(WHITESPACE, *buf))
			buf++;
	}
	argv[argc] = 0;

	// Lookup and invoke the command
	if (argc == 0)
		return 0;
	for (i = 0; i < ARRAY_SIZE(commands); i++) {
		if (strcmp(argv[0], commands[i].name) == 0)
			return commands[i].func(argc, argv, tf);
	}
	cprintf("Unknown command '%s'\n", argv[0]);
	return 0;
}

void
monitor(struct Trapframe *tf)
{
	char *buf;

	cprintf("Welcome to the JOS kernel monitor!\n");
	cprintf("Type 'help' for a list of commands.\n");

	if (tf != NULL)
		print_trapframe(tf);

	while (1) {
		buf = readline("K> ");
		if (buf != NULL)
			if (runcmd(buf, tf) < 0)
				break;
	}
}

extern pde_t *kern_pgdir;


// LLM Prompt: Write a function that shows the mappings between two VA. Show Not Mapped if they don't exist
static int mon_showmappings(int argc, char **argv, struct Trapframe *tf) {
    if (argc != 3) {
        cprintf("Usage: showmappings <start_va> <end_va>\n");
        return 0;
    }

    uintptr_t start = strtol(argv[1], NULL, 0);
    uintptr_t end = strtol(argv[2], NULL, 0);
    if (start > end) {
        cprintf("Invalid range: start address must be <= end address.\n");
        return 0;
    }

    for (uintptr_t va = ROUNDDOWN(start, PGSIZE); va <= end; va += PGSIZE) {
        pde_t *pde = &kern_pgdir[PDX(va)];

        if (!(*pde & PTE_P)) {
            cprintf("VA 0x%08x: Not mapped (PDE not present)\n", va);
            continue;
        }

        if (*pde & PTE_PS) {
            // 4MB page mapping
            uintptr_t pa = PTE_ADDR(*pde) | (va & 0x3FFFFF);
            cprintf("VA 0x%08x -> PA 0x%08x | Perms: %c%c%c (4MB Page)\n",
                    va, pa,
                    (*pde & PTE_U) ? 'U' : '-',
                    (*pde & PTE_W) ? 'W' : '-',
                    (*pde & PTE_P) ? 'P' : '-');
            continue;
        }

        // Normal 4KB page mapping
        pte_t *pte = pgdir_walk(kern_pgdir, (void *)va, 0);
        if (!pte || !(*pte & PTE_P)) {
            cprintf("VA 0x%08x: Not mapped (PTE not present)\n", va);
        } else {
            cprintf("VA 0x%08x -> PA 0x%08x | Perms: %c%c%c\n",
                    va, PTE_ADDR(*pte),
                    (*pte & PTE_U) ? 'U' : '-',
                    (*pte & PTE_W) ? 'W' : '-',
                    (*pte & PTE_P) ? 'P' : '-');
        }
    }

    return 0;
}


// LLM Prompt: Write a function that allows me to change the permissions of mapped pages in memory
static int mon_setperm(int argc, char **argv, struct Trapframe *tf) {
    if (argc != 3) {
        cprintf("Usage: setperm <va> <perm_bits>\n");
        cprintf("Perm bits: R (read), W (write), U (user)\n");
        return 0;
    }

    uintptr_t va = strtol(argv[1], NULL, 0);
    char *perm_str = argv[2];

    pte_t *pte = pgdir_walk(kern_pgdir, (void *)va, 0);
    if (!pte || !(*pte & PTE_P)) {
        cprintf("VA 0x%08x: Not mapped\n", va);
        return 0;
    }

    int perm = 0;
    perm |= PTE_P;  // Always keep page present
    if (strchr(perm_str, 'W')) perm |= PTE_W;
    if (strchr(perm_str, 'U')) perm |= PTE_U;

    // Validate permissions input
    if (!strchr(perm_str, 'R') && !strchr(perm_str, 'W') && !strchr(perm_str, 'U')) {
        cprintf("Error: Invalid permission bits. Use R, W, U.\n");
        return 0;
    }

    // Preserve other PTE bits while updating RWU bits
    *pte = (*pte & ~(PTE_W | PTE_U)) | perm;

    // Flush TLB for the updated address
    invlpg((void *)va);

    cprintf("Updated VA 0x%08x -> PA 0x%08x with perms: %c%c%c\n",
            va, PTE_ADDR(*pte),
            (perm & PTE_U) ? 'U' : '-',
            (perm & PTE_W) ? 'W' : '-',
            'R'); // Always readable if mapped

    return 0;
}


// LLM Prompt: Write a function outline that dumps the memory associated with a start addr & end addr with option to select virtual or physical memory
static int mon_dumpmem(int argc, char **argv, struct Trapframe *tf) {
    if (argc != 4) {
        cprintf("Usage: dumpmem <V|P> <start_addr> <end_addr>\n");
        return 0;
    }

    uintptr_t start = strtol(argv[2], NULL, 0);
    uintptr_t end = strtol(argv[3], NULL, 0);
    if (start > end) {
        cprintf("Invalid range.\n");
        return 0;
    }

    bool is_virtual = (*argv[1] == 'V');

    for (uintptr_t addr = start; addr <= end; addr += 4) {
        uint32_t *ptr = (uint32_t *)addr;

        if (is_virtual) {
            if (!pgdir_walk(kern_pgdir, (void *)addr, 0)) {
                cprintf("VA 0x%08x: Not mapped\n", addr);
                continue;
            }
            cprintf("VA 0x%08x: 0x%08x\n", addr, *ptr);
        } else {
            cprintf("PA 0x%08x: 0x%08x\n", addr, *(uint32_t *)KADDR(addr));
        }
    }

    return 0;
}


static int mon_showpgdir(int argc, char **argv, struct Trapframe *tf) {
    cprintf("kern_pgdir = 0x%x\n", kern_pgdir);
    return 0;
}

// LLM Prompt: Write a function outline to print the page directory from VA to PA and the perm bits
// Worked with it a few times, then filled in myself as it was not understanding
static int mon_showpdir(int argc, char **argv, struct Trapframe *tf) {
    cprintf("Page Directory Dump:\n");

    for (int i = 1023; i >= 0; i--) {
        pde_t entry = kern_pgdir[i];

        if (!(entry & PTE_P)) {
            continue;  // Skip non-present PDEs
        }

        uintptr_t virt_addr = i * 0x400000; // Each PDE maps 4MB
        uintptr_t phys_addr = PTE_ADDR(entry);
        
        // Extract permissions correctly
        char user_bit = (entry & PTE_U) ? 'U' : '-';
        char write_bit = (entry & PTE_W) ? 'W' : '-';
        char present_bit = (entry & PTE_P) ? 'P' : '-';

        // If a large 4MB page is mapped (PTE_PS bit set)
        if (entry & PTE_PS) {
            cprintf("PDE %4d | VA: 0x%08x -> PA: 0x%08x | Perms: %c%c%c (4MB Page) | Raw: 0x%08x\n",
                    i, virt_addr, phys_addr, user_bit, write_bit, present_bit, entry);
        } else {
            cprintf("PDE %4d | VA: 0x%08x -> PA: 0x%08x | Perms: %c%c%c | Raw: 0x%08x\n",
                    i, virt_addr, phys_addr, user_bit, write_bit, present_bit, entry);
        }

        // Sanity check: If a kernel PDE (above 0xF0000000) has PTE_U set, print a warning
        if (virt_addr >= 0xF0000000 && (entry & PTE_U)) {
            cprintf("  [ERROR] Kernel memory at VA 0x%08x incorrectly has PTE_U set!\n", virt_addr);
        }
    }
    
    return 0;
}



//LLM prompt: asked how implement the command with eflags and about general function setup 
// Get the value of the EFLAGS register
static inline uint32_t get_eflags(void) {
    uint32_t eflags;
	// pushes current value of EFLAGS onto the stack and then pops the value into variable eflags 
    __asm__ __volatile__("pushfl; popl %0" : "=r"(eflags));
    return eflags;
}

// Set the value of the EFLAGS register
static inline void set_eflags(uint32_t eflags) {
	// pushes eflags value onto stack and pops the value into the EFLAGS register 
    __asm__ __volatile__("pushl %0; popfl" : : "r"(eflags));
}

// Function to enable single-stepping by setting the Trap Flag (TF) in EFLAGS
static void enable_single_step(void) {
    uint32_t eflags;

    // Get the current EFLAGS register
    eflags = get_eflags();

    // Set the Trap Flag (TF) to enable single-stepping
    eflags |= FL_TF;  // FL_TF is typically defined as 0x100

    // Set the EFLAGS register back with the updated value
    set_eflags(eflags);
	env_run(curenv); 
	
}


// Command handler for the 'si' (single-step) command
int mon_si(int argc, char **argv, struct Trapframe *tf) {
    // Enable single-stepping by setting the Trap Flag
    enable_single_step();

    // Return to the kernel; the next instruction will automatically trigger a trap
    // and invoke the monitor again due to the Trap Flag being set.
    return 0;
}
