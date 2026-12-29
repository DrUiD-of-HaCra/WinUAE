/* 040/060 address dependency probe. Only the 060 path accesses PCR.
 * Add -DTEST_MOVE040 for the indexed MOVE load and store suite.
 * m68k-amigaos-gcc -m68040 -O2 -mcrt=nix20 -o StallTiming amiga-stall-timing.c
 */
#include <exec/types.h>
#include <exec/io.h>
#include <exec/execbase.h>
#include <devices/timer.h>
#include <clib/alib_protos.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <stdio.h>

struct Device *TimerBase;

// Read the branch cache enable bit without modifying CACR.
extern ULONG read_cacr( void );

__asm__( ".text\n\t.even\n_read_cacr:\n\tmovec %cacr,%d0\n\trte\n" );

// Read the 060 processor configuration register.
extern ULONG read_pcr( void );

__asm__( ".text\n\t.even\n_read_pcr:\n\t.word 0x4e7a,0x0808\n\trte\n" );

// Enable superscalar dispatch without changing the FPU state.
extern ULONG enable_ess( void );

__asm__( ".text\n\t.even\n_enable_ess:\n\t.word 0x4e7a,0x0808\n\tbset #0,%d0\n\t.word 0x4e7b,0x0808\n\trte\n" );

// Disable superscalar dispatch without changing the FPU state.
extern ULONG disable_ess( void );

__asm__( ".text\n\t.even\n_disable_ess:\n\t.word 0x4e7a,0x0808\n\tbclr #0,%d0\n\t.word 0x4e7b,0x0808\n\trte\n" );

// Verify that only ESS changed.
static int dispatch( int enabled )
{
    const ULONG old = Supervisor( read_pcr );
    Supervisor( enabled ? enable_ess : disable_ess );
    const ULONG current = Supervisor( read_pcr );
    printf( "PCR %08lx -> %08lx\n", old, current );
    return current == ((old & ~1UL) | (enabled ? 1UL : 0UL));
}

// Run one sequence per iteration, with DBRA as the common loop control.
#define STALL_LOOP( name, body ) \
static unsigned long name( void ) \
{ \
    unsigned long result; \
    unsigned long data[2] __attribute__((aligned( 16 ))) = { 7, 9 }; \
    unsigned long *pointer = data; \
    __asm__ volatile ( \
        "move.l %1,%%a0\n\tmove.l %1,%%a1\n\tmove.l %2,%%a2\n\t" \
        "moveq #0,%0\n\tmoveq #0,%%d2\n\tmoveq #0,%%d4\n\tmoveq #0,%%d5\n\t" \
        "move.l #49999,%%d3\n" \
        "1: " body "\n\tdbra %%d3,1b" \
        : "=&d"( result ) : "a"( data ), "a"( &pointer ) \
        : "d2", "d3", "d4", "d5", "a0", "a1", "a2", "cc", "memory" ); \
    return result; \
}

// Measure empty.
STALL_LOOP( empty, "" )

#ifdef TEST_MOVE040

// Read back a different longword after every store. The last case encodes
// MOVE.L D4,(A0,D2.L) with a full extension and null base displacement.
// Measure load_b.
STALL_LOOP( load_b, "move.b 3(%%a0,%%d2.w),%0" )

// Measure load_w.
STALL_LOOP( load_w, "move.w 2(%%a0,%%d2.l*2),%0" )

// Measure load_l.
STALL_LOOP( load_l, "move.l (%%a0,%%d2.l*4),%0" )

// Measure store_b.
STALL_LOOP( store_b, "moveq #11,%%d4\n\tmove.b %%d4,3(%%a0,%%d2.w)\n\tmove.l (%%a0),%0" )

// Measure store_w.
STALL_LOOP( store_w, "moveq #11,%%d4\n\tmove.w %%d4,2(%%a0,%%d2.l*2)\n\tmove.l (%%a0),%0" )

// Measure store_l.
STALL_LOOP( store_l, "moveq #11,%%d4\n\tmove.l %%d4,(%%a0,%%d2.l*4)\n\tmove.l (%%a0),%0" )

// Measure plain.
STALL_LOOP( plain, "moveq #11,%%d4\n\tmove.l %%d4,(%%a0)\n\tmove.l (%%a0),%0" )

// Measure full.
STALL_LOOP( full, "moveq #11,%%d4\n\t .word 0x2184,0x2910\n\tmove.l (%%a0),%0" )

#else

// Measure other.
STALL_LOOP( other, "move.l %%a0,%%a1\n\tmove.l (%%a0),%0" )

// Measure base.
STALL_LOOP( base, "move.l %%a0,%%a1\n\tmove.l (%%a1),%0" )

// Measure pointer.
STALL_LOOP( pointer, "move.l (%%a2),%%a1\n\tmove.l (%%a1),%0" )

// Measure lea.
STALL_LOOP( lea, "lea (%%a0),%%a1\n\tmove.l (%%a1),%0" )

// Measure gap1.
STALL_LOOP( gap1, "move.l %%a0,%%a1\n\tswap %%d5\n\tmove.l (%%a1),%0" )

// Measure gap2.
STALL_LOOP( gap2, "move.l %%a0,%%a1\n\tswap %%d5\n\tswap %%d5\n\tmove.l (%%a1),%0" )

// Measure index1.
STALL_LOOP( index1, "add.l %%d4,%%d2\n\tmove.l (%%a0,%%d2.l*1),%0" )

// Measure index4.
STALL_LOOP( index4, "add.l %%d4,%%d2\n\tmove.l (%%a0,%%d2.l*4),%0" )

// Measure index2.
STALL_LOOP( index2, "add.l %%d4,%%d2\n\tmove.l (%%a0,%%d2.l*2),%0" )

// Measure index8.
STALL_LOOP( index8, "add.l %%d4,%%d2\n\tmove.l (%%a0,%%d2.l*8),%0" )

// Measure word.
STALL_LOOP( word, "add.l %%d4,%%d2\n\tmove.l (%%a0,%%d2.w),%0" )

// Measure quick.
STALL_LOOP( quick, "moveq #0,%%d2\n\tmove.l (%%a0,%%d2.l*4),%0" )

// Measure quick2.
STALL_LOOP( quick2, "moveq #0,%%d2\n\tmove.l (%%a0,%%d2.l*2),%0" )

// Measure clear.
STALL_LOOP( clear, "clr.l %%d2\n\tmove.l (%%a0,%%d2.l*1),%0" )

// Measure mul.
STALL_LOOP( mul, "muls.l #7,%%d2\n\tmove.l (%%a0,%%d2.l*4),%0" )

// Measure pair gap.
STALL_LOOP( pair_gap, "add.l %%d4,%%d2\n\taddq.l #1,%%d5\n\tmove.l (%%a0,%%d2.l*1),%0" )

// Measure word gap.
STALL_LOOP( word_gap, "add.l %%d4,%%d2\n\tswap %%d5\n\tswap %%d5\n\tmove.l (%%a0,%%d2.w),%0" )

// Measure word free.
STALL_LOOP( word_free, "add.l %%d4,%%d2\n\tswap %%d5\n\tswap %%d5\n\tswap %%d5\n\tmove.l (%%a0,%%d2.w),%0" )

#endif

// Warm the loop and validate the arithmetic before recording five samples.
static int measure( const char *name, unsigned long (*loop)( void ), unsigned long expected )
{
    if ( loop( ) != expected )
    {
        return 0;
    }
    for ( int i = 0; i < 5; ++i )
    {
        struct EClockVal start, end;
        unsigned long hz = ReadEClock( &start );
        unsigned long result = loop( );
        ReadEClock( &end );
        if ( result != expected || !hz )
        {
            return 0;
        }
        printf( "%s: %lu EClock ticks at %lu Hz\n", name, (unsigned long)(end.ev_lo-start.ev_lo), hz );
    }
    return 1;
}

// Check the result of each loop before accepting its timings.
static int run_probes( void )
{
#ifdef TEST_MOVE040
    return measure( "empty", empty, 0 ) &&
           measure( "load_b", load_b, 7 ) &&
           measure( "load_w", load_w, 7 ) &&
           measure( "load_l", load_l, 7 ) &&
           measure( "store_b", store_b, 11 ) &&
           measure( "store_w", store_w, 11 ) &&
           measure( "store_l", store_l, 11 ) &&
           measure( "plain", plain, 11 ) &&
           measure( "full", full, 11 );
#else
    return measure( "empty", empty, 0 ) &&
           measure( "other", other, 7 ) &&
           measure( "base", base, 7 ) &&
           measure( "pointer", pointer, 7 ) &&
           measure( "lea", lea, 7 ) &&
           measure( "gap1", gap1, 7 ) &&
           measure( "gap2", gap2, 7 ) &&
           measure( "index1", index1, 7 ) &&
           measure( "index4", index4, 7 ) &&
           measure( "index2", index2, 7 ) &&
           measure( "index8", index8, 7 ) &&
           measure( "word", word, 7 ) &&
           measure( "quick", quick, 7 ) &&
           measure( "quick2", quick2, 7 ) &&
           measure( "clear", clear, 7 ) &&
           measure( "mul", mul, 7 ) &&
           measure( "pair_gap", pair_gap, 7 ) &&
           measure( "word_gap", word_gap, 7 ) &&
           measure( "word_free", word_free, 7 );
#endif
}

// Preserve PCR across scalar and superscalar measurements.
int main( void )
{
    if ( !(SysBase->AttnFlags & (AFF_68040 | AFF_68060)) )
    {
        return 10;
    }
    const ULONG enabled = CACRF_EnableI | CACRF_EnableD;
    if ( (CacheControl( 0, 0 ) & enabled) != enabled )
    {
        puts( "Enable both caches before running this test" );
        return 1;
    }
    struct MsgPort *port = CreateMsgPort( );
    if ( !port )
    {
        return 2;
    }
    struct timerequest *req = (struct timerequest *)CreateIORequest( port, sizeof( *req ) );
    if ( !req )
    {
        DeleteMsgPort( port );
        return 3;
    }
    if ( OpenDevice( TIMERNAME, UNIT_ECLOCK, (struct IORequest *)req, 0 ) )
    {
        DeleteIORequest( req );
        DeleteMsgPort( port );
        return 4;
    }
    TimerBase = req->tr_node.io_Device;
    printf( "CACR %08lx\n", (unsigned long)Supervisor( read_cacr ) );
    int ok;
    if ( SysBase->AttnFlags & AFF_68060 )
    {
        const ULONG original = Supervisor( read_pcr );
        ok = dispatch( 0 ) && run_probes( ) && dispatch( 1 ) && run_probes( );
        const int restored = dispatch( original & 1 );
        ok = ok && restored && Supervisor( read_pcr ) == original;
    }
    else
    {
        ok = run_probes( );
    }
    CloseDevice( (struct IORequest *)req );
    DeleteIORequest( req );
    DeleteMsgPort( port );
    puts( ok ? "PASS stall timing" : "FAIL stall timing" );
    return ok ? 0 : 5;
}
