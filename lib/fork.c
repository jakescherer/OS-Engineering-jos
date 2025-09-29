// implement fork from user space

#include <inc/string.h>
#include <inc/lib.h>

// PTE_COW marks copy-on-write page table entries.
// It is one of the bits explicitly allocated to user processes (PTE_AVAIL).
#define PTE_COW 0x800

//
// Custom page fault handler - if faulting page is copy-on-write,
// map in our own private writable copy.
//
static void
pgfault(struct UTrapframe *utf)
{
	void *addr = (void *)utf->utf_fault_va;
	uint32_t err = utf->utf_err;
	int r;

	// Check that the faulting access was (1) a write, and (2) to a
	// copy-on-write page.  If not, panic.
	// Hint:
	//   Use the read-only page table mappings at uvpt
	//   (see <inc/memlayout.h>).

	// LAB 4: Your code here.
	// LLM prompt: help with understanding how to use uvpt

	if (!(err & FEC_WR)) // FEC_WR bit mask checks if write bit is set
	{
		panic("pgfault: fault was not a write");
	}
	else if (!(uvpt[PGNUM(addr)] & PTE_COW)) // uvpt will get permissions of that particular page
	{
		panic("pgfault: faulting page was not a copy-on-write");
	}

	// Allocate a new page, map it at a temporary location (PFTEMP),
	// copy the data from the old page to the new page, then move the new
	// page to the old page's address.
	// Hint:
	//   You should make three system calls.

	// LAB 4: Your code here.
	if ((r = sys_page_alloc(0, PFTEMP, PTE_U | PTE_W | PTE_P)) < 0)
	{
		panic("page allocation failed");
	}
	memmove(PFTEMP, ROUNDDOWN(addr, PGSIZE), PGSIZE);										  // copy contents of old page to new page
	if ((r = sys_page_map(0, PFTEMP, 0, ROUNDDOWN(addr, PGSIZE), PTE_U | PTE_P | PTE_W)) < 0) // map new page to old address
	{
		panic("page mapping failed");
	}
	if ((r = sys_page_unmap(0, PFTEMP)) < 0)
	{
		panic("unmapping failed");
	}

	// panic("pgfault not implemented");
}

//
// Map our virtual page pn (address pn*PGSIZE) into the target envid
// at the same virtual address.  If the page is writable or copy-on-write,
// the new mapping must be created copy-on-write, and then our mapping must be
// marked copy-on-write as well.  (Exercise: Why do we need to mark ours
// copy-on-write again if it was already copy-on-write at the beginning of
// this function?)
//
// Returns: 0 on success, < 0 on error.
// It is also OK to panic on error.
//
static int
duppage(envid_t envid, unsigned pn)
{
	int r;
	// LAB 4: Your code here.
	// LLM: used to check initial code and see if there are missing conditions
	pte_t pte = uvpt[pn];

	// map page directly if not writable or if it's set as shared page
	if ((!(pte & PTE_W) && !(pte & PTE_COW)) || (pte & PTE_SHARE)) {
		if ((r = sys_page_map(thisenv->env_id,
				      (void *)(pn * PGSIZE),
				      envid,
				      (void *)(pn * PGSIZE),
				      pte & PTE_SYSCALL)) < 0) {
			panic("sys_page_map: %e", r);
		}
		return 0;
	}

	// remove write bit and set copy on write
	pte &= ~PTE_W;
	pte |= PTE_COW;

	if ((r = sys_page_map(thisenv->env_id,
			      (void *)(pn * PGSIZE),
			      envid,
			      (void *)(pn * PGSIZE),
			      pte & PTE_SYSCALL)) < 0) {
		panic("sys_page_map: %e", r);
	}

	// remap our page to have copy on write
	if ((r = sys_page_map(thisenv->env_id,
			      (void *)(pn * PGSIZE),
			      thisenv->env_id,
			      (void *)(pn * PGSIZE),
			      pte & PTE_SYSCALL)) < 0) {
		panic("sys_page_map: %e", r);
	}

	return 0;
}

//
// User-level fork with copy-on-write.
// Set up our page fault handler appropriately.
// Create a child.
// Copy our address space and page fault handler setup to the child.
// Then mark the child as runnable and return.
//
// Returns: child's envid to the parent, 0 to the child, < 0 on error.
// It is also OK to panic on error.
//
// Hint:
//   Use uvpd, uvpt, and duppage.
//   Remember to fix "thisenv" in the child process.
//   Neither user exception stack should ever be marked copy-on-write,
//   so you must allocate a new page for the child's user exception stack.
//
envid_t
fork(void)
{
	// LAB 4: Your code here.
	// LLM prompt: needed help figuring out how to copy address space and when to use duppage 
	extern void _pgfault_upcall(); 
	set_pgfault_handler(pgfault); 
	envid_t envid = sys_exofork(); 
	if (envid == 0)
	{
		thisenv = &envs[ENVX(sys_getenvid())]; // environment of child process 
		return envid; 
	}
	else if (envid < 0) // within child process 
	{
		panic("child creation failed"); 
	}
	for (int i = 0; i < NPDENTRIES; i++)
	{
		if (!(uvpd[i] & PTE_P))
		{
			continue; 
		}
		for (int j = 0; j < NPTENTRIES; j++)
		{
			unsigned pn = i * NPTENTRIES + j; // determine page number 
			if (pn == ((UXSTACKTOP - PGSIZE) >> PGSHIFT)) // skip exception stack page 
			{
				continue; 
			}
			if (pn >= (UTOP >> PGSHIFT))
			{
				break; // don't map pages above UTOP 
			}
			if (uvpt[pn] & PTE_P)
			{
				duppage(envid, pn); // duplicate page for child 
			}
		}
	}

	sys_env_set_pgfault_upcall(envid, _pgfault_upcall); 
	sys_page_alloc(envid, (void *)(UXSTACKTOP - PGSIZE), PTE_W | PTE_U | PTE_P); 
	sys_env_set_status(envid, ENV_RUNNABLE); 
	return envid; 
	//panic("fork not implemented");
}

// Challenge!
int sfork(void)
{
	panic("sfork not implemented");
	return -E_INVAL;
}
