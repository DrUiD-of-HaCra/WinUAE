/* Additional, untimed guest checks for the experimental copy translator. */
#include <exec/interrupts.h>
#include <hardware/intbits.h>

// Run an independently assembled loop and save state before RTS.
extern void edge_copy( UBYTE *dst, UBYTE *src, struct state *s );

// Count vertical blanks in the interrupt server's data word.
extern void edge_vblank( void );

extern volatile UWORD edge_branch;
__asm__(
    ".text\n\t.even\n_edge_copy:\n"
    "movem.l %d2/%a2,-(%sp)\n"
    "movea.l 12(%sp),%a0\n"
    "movea.l 16(%sp),%a1\n"
    "movea.l 20(%sp),%a2\n"
    "move.l #0x12345678,%d0\n"
    "move.l #0xabcdef00,%d1\n"
    "moveq #0,%d2\n"
    "move.w #16,%ccr\n"
    "1: move.b (%a1)+,%d1\n"
    "move.b %d1,(%a0)+\n"
    ".globl _edge_branch\n_edge_branch:\n"
    "bne.s 1b\n"
    "move.w %ccr,%d2\n"
    "movem.l %d0-%d2/%a0-%a1,(%a2)\n"
    "movem.l (%sp)+,%d2/%a2\n"
    "rts\n"
    "_edge_vblank:\n"
    "addq.l #1,(%a1)\n"
    "moveq #0,%d0\n"
    "rts\n" );

// Check a hot branch before, during and after a guest instruction cache flush.
static int edge_invalidation( void )
{
    if ( edge_branch != 0x66fa )
    {
        return 0;
    }
    memset( b, 0x81, 4095 );
    b[4095] = 0;
    for ( unsigned phase = 0; phase < 3; ++phase )
    {
        struct state s;
        const unsigned n = phase == 1 ? 1 : 4096;
        if ( phase )
        {
            edge_branch = phase == 1 ? 0x4e71 : 0x66fa;
            CacheClearU( );
        }
        for ( unsigned i = 0; i < 32; ++i )
        {
            memset( a, 0, 4096 );
            edge_copy( a, b, &s );
            if ( s.a0 != a + n || s.a1 != b + n || s.d0 != 0x12345678UL ||
                 s.d1 != 0xabcdef00UL + b[n - 1] || (s.ccr & 31) != (n == 1 ? 24 : 20) ||
                 memcmp( a, b, n ) || (n == 1 && a[1] != 0) )
            {
                edge_branch = 0x66fa;
                CacheClearU( );
                printf( "FAIL cache %u %u\n", phase, i );
                return 0;
            }
        }
    }
    return 1;
}

// Require at least one vertical blank between the call and return of a long copy.
static int edge_interrupts( void )
{
    const ULONG length = 1024 * 1024;
    UBYTE *dst = AllocMem( length * 2, MEMF_FAST );
    if ( !dst )
    {
        return 0;
    }
    UBYTE *src = dst + length;
    memset( src, 0xa5, length - 1 );
    src[length - 1] = 0;
    volatile ULONG count = 0;
    struct Interrupt server = { 0 };
    server.is_Node.ln_Type = NT_INTERRUPT;
    server.is_Node.ln_Name = (char *) "HyperJIT copy check";
    server.is_Data = (APTR) &count;
    server.is_Code = edge_vblank;
    unsigned hits = 0;
    int ok = 1;
    AddIntServer( INTB_VERTB, &server );
    for ( unsigned i = 0; i < 64; ++i )
    {
        struct state s;
        src[0] = i + 1;
        dst[length - 1] = 0xff;
        ULONG before = count;
        edge_copy( dst, src, &s );
        hits += count != before;
        if ( s.a0 != dst + length || s.a1 != src + length || (s.ccr & 31) != 20 ||
             s.d0 != 0x12345678UL || s.d1 != 0xabcdef00UL || memcmp( dst, src, length ) )
        {
            ok = 0;
            break;
        }
    }
    RemIntServer( INTB_VERTB, &server );
    FreeMem( dst, length * 2 );
    printf( "EDGES 96 64 %u %lu\n", hits, count );
    return ok && hits;
}
