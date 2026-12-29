/* 68060-only timing probe for an isolated emulator, with EBC enabled.
 * m68k-amigaos-gcc -m68060 -O2 -mcrt=nix20 -o IssueTiming amiga-issue-timing.c
 * The normal test restores PCR. The explicit on/off commands persist for
 * comparisons of other programs in the same private session.
 */
#include <string.h>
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

// Keep the same DBRA loop in all cases. Each sample has 200000 pairs.
#define ISSUE_LOOP( name, first, second ) \
static unsigned long name( void ) \
{ \
    unsigned long result; \
    unsigned long data[2] __attribute__((aligned( 16 ))) = { 7, 9 }; \
    __asm__ volatile ( \
        "move.l %1,%%a0\n\tmove.l %1,%%a1\n\t" \
        "moveq #1,%0\n\tsub.l %%d1,%%d1\n\tmoveq #1,%%d2\n\t" \
        "move.l #24999,%%d3\n" \
        "1: .rept 8\n\t" first "\n\t" second "\n\t.endr\n\t" \
        "dbra %%d3,1b\n\tadd.l %%d1,%0" \
        : "=&d"( result ) : "a"( data ) \
        : "d1", "d2", "d3", "a0", "a1", "cc", "memory" ); \
    return result; \
}

// Measure empty.
ISSUE_LOOP( empty, "", "" )

// Measure independent.
ISSUE_LOOP( independent, "addq.l #1,%0", "addq.l #1,%%d1" )

// Measure dependent.
ISSUE_LOOP( dependent, "addq.l #1,%0", "addq.l #1,%0" )

// Measure shift add.
ISSUE_LOOP( shift_add, "lsl.l #1,%0", "addq.l #1,%%d1" )

// Measure shift chain.
ISSUE_LOOP( shift_chain, "lsl.l #1,%0", "addq.l #1,%0" )

// Measure rotate.
ISSUE_LOOP( rotate, "rol.l #1,%0", "ror.l #1,%%d1" )

// Measure swap add.
ISSUE_LOOP( swap_add, "swap %0", "addq.l #1,%%d1" )

// Measure roxl add.
ISSUE_LOOP( roxl_add, "roxl.l #1,%%d1", "addq.l #1,%0" )

// Measure immediate.
ISSUE_LOOP( immediate, "andi.l #0x55555555,%0", "eori.l #0xaaaaaaaa,%%d1" )

// Measure move bypass.
ISSUE_LOOP( move_bypass, "move.l %%d2,%0", "add.l %0,%%d2" )

// Measure move word.
ISSUE_LOOP( move_word, "move.w %%d2,%0", "add.w %0,%%d2" )

// Measure load add.
ISSUE_LOOP( load_add, "move.l (%%a0),%0", "addq.l #1,%%d1" )

// Measure load bypass.
ISSUE_LOOP( load_bypass, "move.l (%%a0),%0", "add.l %0,%%d1" )

// Measure two loads.
ISSUE_LOOP( two_loads, "move.l (%%a0),%0", "move.l 4(%%a0),%%d1" )

// Measure store long.
ISSUE_LOOP( store_long, "addq.l #1,%0", "move.l %0,(%%a0)" )

// Measure copy mask.
ISSUE_LOOP( copy_mask, "move.l %0,%%d1", "and.l %%d2,%0" )

// Measure addr independent.
ISSUE_LOOP( addr_independent, "lea (%%a0),%%a1", "move.l (%%a0),%0" )

// Measure a base dependency followed by a possible pair with the next LEA.
ISSUE_LOOP( addr_conflict, "lea (%%a0),%%a1", "move.l (%%a1),%0" )

// Measure add addr.
ISSUE_LOOP( add_addr, "addq.l #1,%%a1", "addq.l #1,%0" )

// Measure two stores.
ISSUE_LOOP( two_stores, "move.l %0,(%%a0)", "move.l %%d1,4(%%a0)" )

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

// Check arithmetic for each pair before accepting its timing.
static int run_probes( void )
{
    return measure( "empty", empty, 1 ) &&
           measure( "independent", independent, 400001 ) &&
           measure( "dependent", dependent, 400001 ) &&
           measure( "shift_add", shift_add, 200000 ) &&
           measure( "shift_chain", shift_chain, 0xffffffffUL ) &&
           measure( "rotate", rotate, 1 ) &&
           measure( "swap_add", swap_add, 200001 ) &&
           measure( "roxl_add", roxl_add, 200001 ) &&
           measure( "immediate", immediate, 1 ) &&
           measure( "move_bypass", move_bypass, 0 ) &&
           measure( "move_word", move_word, 0 ) &&
           measure( "load_add", load_add, 200007 ) &&
           measure( "load_bypass", load_bypass, 1400007 ) &&
           measure( "two_loads", two_loads, 16 ) &&
           measure( "store_long", store_long, 200001 ) &&
           measure( "copy_mask", copy_mask, 2 ) &&
           measure( "addr_independent", addr_independent, 7 ) &&
           measure( "addr_conflict", addr_conflict, 7 ) &&
           measure( "add_addr", add_addr, 200001 ) &&
           measure( "two_stores", two_stores, 1 );
}

// Check cache state, run the probes and release timer.device.
int main( int argc, char **argv )
{
    if ( !(SysBase->AttnFlags & AFF_68060) )
    {
        return 10;
    }
    if ( argc == 2 && (!strcmp( argv[1], "on" ) || !strcmp( argv[1], "off" )) )
    {
        return dispatch( !strcmp( argv[1], "on" ) ) ? 0 : 11;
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
    const ULONG original = Supervisor( read_pcr );
    printf( "CACR %08lx\n", (unsigned long)Supervisor( read_cacr ) );
    int ok = dispatch( 0 ) && run_probes( ) && dispatch( 1 ) && run_probes( );
    const int restored = dispatch( original & 1 );
    ok = ok && restored && Supervisor( read_pcr ) == original;
    CloseDevice( (struct IORequest *)req );
    DeleteIORequest( req );
    DeleteMsgPort( port );
    puts( ok ? "PASS issue timing" : "FAIL issue timing" );
    return ok ? 0 : 5;
}
