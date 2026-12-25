/* align.c - puts the fast code at the start of a line of the cache
 *
 * The functions are in an order that lets those that work together be in the
 * cache at the same time (build/layout.py), and that needs them at a multiple
 * of 16. LoadSeg() gives multiples of 8: when it is not right, the code moves up
 * a few bytes (there is room after it) and the addresses that point to it are
 * changed, all before any of it runs. */
#include <exec/types.h>
#include <proto/exec.h>
#include <string.h>
extern char hot_start[],hot_end[]; extern ULONG hot_table[];
int hot_align(void)
{
    ULONG d=(0-(ULONG)hot_start)&15,*t=hot_table; char *a=hot_start,*b=hot_end;
    if(!d) return 0;
    __asm__ volatile("":"+r"(a),"+r"(b));  /* these two are addresses that change, too */
    while(*t!=~0UL){
        char *p=(*t?(char*)hot_table:a)-t[1]; ULONG n=t[2]; UWORD *w=(UWORD*)(t+3);
        while(n--){ UWORD v=*w++; p+=2UL*v; if(v!=0xffff) *(ULONG*)p+=d; }
        t=(ULONG*)(((ULONG)w+3)&~3UL); }
    memmove(a+d,a,b-a); CacheClearU(); return d;
}
