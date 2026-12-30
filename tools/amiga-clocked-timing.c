/* Private 040/060 CE probes. Select ADDRESS, DISPATCH, MEMORY or FLOATING.
 * Example build for a guest with the on-chip FPU and both caches enabled
 * m68k-amigaos-gcc -m68040 -mcrt=nix20 -O2 -DTEST_FLOATING -o CeFloat amiga-clocked-timing.c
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

static unsigned long data[2064] __attribute__((aligned( 8 )));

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

#if defined(TEST_FLOATING)
#define FIRST_VALUE 0x3f800000
#define SETUP "moveq #1,%%d4\n\tfmove.l %%d4,%%fp0\n\tfmove.x %%fp0,%%fp1\n\t"
#define CHECK_RESULT "\n\tfmove.l %%fp0,%%d0\n\tcmpi.l #1,%%d0\n\tbeq.s 2f\n\tmoveq #-1,%%d2\n2:"
#define EXTRA_CLOBBERS "fp0", "fp1",
#define FOUR( op ) op "\n\t" op "\n\t" op "\n\t" op
#else
#define FIRST_VALUE 9
#define SETUP "moveq #3,%%d4\n\t"
#define CHECK_RESULT ""
#define EXTRA_CLOBBERS
#endif

// Run 25,000 iterations. D2 contains the expected result or a guard value.
#define PIPELINE_LOOP( name, body ) \
static unsigned long name( void ) \
{ \
    register unsigned long result __asm__( "d2" ); \
    unsigned long *pointer = data; \
    data[1] = FIRST_VALUE; \
    __asm__ volatile ( \
        "move.l %1,%%a0\n\tmove.l %2,%%a2\n\t" \
        "moveq #0,%%d0\n\tmoveq #0,%%d1\n\tmoveq #0,%%d2\n\tmoveq #0,%%d3\n\t" \
        "move.l %%a0,%%a1\n\t" SETUP "move.l #24999,%%d7\n\tsub.l %%d1,%%d1\n" \
        "1: " body "\n\tdbra %%d7,1b" CHECK_RESULT \
        : "=&d"( result ) : "a"( data ), "a"( &pointer ) \
        : "d0", "d1", "d3", "d4", "d7", "a0", "a1", "a2", EXTRA_CLOBBERS "cc", "memory" ); \
    return result; \
}

#if defined(TEST_ADDRESS)

// Measure empty.
PIPELINE_LOOP( empty, "" )

// Measure cmp long.
PIPELINE_LOOP( cmp_long, "cmp.l 4(%%a0,%%d3.w),%%d2" )

// Measure cmp indirect.
PIPELINE_LOOP( cmp_indirect, ".word 0xb4b2,0x3911" )

// Measure cmpa index.
PIPELINE_LOOP( cmpa_index, "cmpa.l 4(%%a0,%%d3.w),%%a1" )

// Measure cmpa word.
PIPELINE_LOOP( cmpa_word, "cmpa.w 4(%%a0),%%a1" )

// Measure adda dn.
PIPELINE_LOOP( adda_dn, "adda.l %%d0,%%a1" )

// Measure suba dn.
PIPELINE_LOOP( suba_dn, "suba.l %%d0,%%a1" )

// Measure adda base.
PIPELINE_LOOP( adda_base, "adda.l (%%a0),%%a1" )

// Measure suba index.
PIPELINE_LOOP( suba_index, "suba.l 4(%%a0,%%d3.w),%%a1" )

// Measure adda index.
PIPELINE_LOOP( adda_index, "adda.l 4(%%a0,%%d3.w),%%a1" )

// Measure addq disp.
PIPELINE_LOOP( addq_disp, "addq.l #1,4(%%a0)\n\tmove.l 4(%%a0),%%d2" )

// Measure subq index.
PIPELINE_LOOP( subq_index, "subq.l #1,4(%%a0,%%d3.w)\n\tmove.l 4(%%a0),%%d2" )

// Measure addq reg.
PIPELINE_LOOP( addq_reg, "addq.l #1,%%d2" )

// Measure adda cmpa.
PIPELINE_LOOP( adda_cmpa, "adda.l %%d0,%%a1\n\tcmpa.l 4(%%a0),%%a1" )

// Check the selected probes after initializing the buffer.
static int run_probes( void )
{
    for ( int i = 0; i < 2064; ++i )
    {
        data[i] = 7;
    }
    return measure( "empty", empty, 0 ) &&
           measure( "cmp_long", cmp_long, 0 ) &&
           measure( "cmp_indirect", cmp_indirect, 0 ) &&
           measure( "cmpa_index", cmpa_index, 0 ) &&
           measure( "cmpa_word", cmpa_word, 0 ) &&
           measure( "adda_dn", adda_dn, 0 ) &&
           measure( "suba_dn", suba_dn, 0 ) &&
           measure( "adda_base", adda_base, 0 ) &&
           measure( "suba_index", suba_index, 0 ) &&
           measure( "adda_index", adda_index, 0 ) &&
           measure( "addq_disp", addq_disp, 25009 ) &&
           measure( "subq_index", subq_index, 0xffff9e61UL ) &&
           measure( "addq_reg", addq_reg, 25000 ) &&
           measure( "adda_cmpa", adda_cmpa, 0 );
}

#elif defined(TEST_DISPATCH)

// Measure empty.
PIPELINE_LOOP( empty, "" )

// Measure base.
PIPELINE_LOOP( base, "addq.l #1,%%d0\n\tmove.l (%%a0),%%d2" )

// Measure idx second.
PIPELINE_LOOP( idx_second, "addq.l #1,%%d0\n\tmove.l 4(%%a0,%%d3.l),%%d2" )

// Measure idx first.
PIPELINE_LOOP( idx_first, "move.l 4(%%a0,%%d3.l),%%d2\n\taddq.l #1,%%d0" )

// Measure pc first.
PIPELINE_LOOP( pc_first, "move.w 0(%%pc),%%d0\n\taddq.l #1,%%d2" )

// Measure pc second.
PIPELINE_LOOP( pc_second, "addq.l #1,%%d2\n\tmove.w 0(%%pc),%%d0" )

// Measure full second.
PIPELINE_LOOP( full_second, "addq.l #1,%%d0\n\t.word 0x2430,0x3910" )

// Measure idx port.
PIPELINE_LOOP( idx_port, "move.l (%%a0),%%d0\n\tmove.l 4(%%a0,%%d3.l),%%d2" )

// Measure idx conflict.
PIPELINE_LOOP( idx_conflict, "moveq #0,%%d3\n\tmove.l 4(%%a0,%%d3.l),%%d2" )

// Measure slow conflict.
PIPELINE_LOOP( slow_conflict, "moveq #0,%%d3\n\tmove.l 4(%%a0,%%d3.w),%%d2" )

// Measure address dep.
PIPELINE_LOOP( address_dep, "lea (%%a0),%%a1\n\tmove.l 4(%%a1,%%d3.l),%%d2" )

// Measure idx store.
PIPELINE_LOOP( idx_store, "addq.l #1,%%d2\n\tmove.l %%d2,4(%%a0,%%d3.l)" )

// Measure older slow.
PIPELINE_LOOP( older_slow, "moveq #0,%%d3\n\tswap %%d0\n\taddq.l #1,%%d1\n\tmove.l 4(%%a0,%%d3.w),%%d2" )

// Measure older fast.
PIPELINE_LOOP( older_fast, "moveq #0,%%d3\n\tswap %%d0\n\taddq.l #1,%%d1\n\tmove.l 4(%%a0,%%d3.l),%%d2" )

// Check the selected probes after initializing the buffer.
static int run_probes( void )
{
    for ( int i = 0; i < 2064; ++i )
    {
        data[i] = 7;
    }
    return measure( "empty", empty, 0 ) &&
           measure( "base", base, 7 ) &&
           measure( "idx_second", idx_second, 9 ) &&
           measure( "idx_first", idx_first, 9 ) &&
           measure( "pc_first", pc_first, 25000 ) &&
           measure( "pc_second", pc_second, 25000 ) &&
           measure( "full_second", full_second, 7 ) &&
           measure( "idx_port", idx_port, 9 ) &&
           measure( "idx_conflict", idx_conflict, 9 ) &&
           measure( "slow_conflict", slow_conflict, 9 ) &&
           measure( "address_dep", address_dep, 9 ) &&
           measure( "idx_store", idx_store, 25000 ) &&
           measure( "older_slow", older_slow, 9 ) &&
           measure( "older_fast", older_fast, 9 );
}

#elif defined(TEST_MEMORY)

// Measure empty.
PIPELINE_LOOP( empty, "" )

// Measure spread.
PIPELINE_LOOP( spread, "move.l 0(%%a0),%%d2\n\tmove.l 16(%%a0),%%d2\n\tmove.l 32(%%a0),%%d2\n\tmove.l 48(%%a0),%%d2\n\tmove.l 64(%%a0),%%d2" )

// Measure four.
PIPELINE_LOOP( four, "move.l 0(%%a0),%%d2\n\tmove.l 2048(%%a0),%%d2\n\tmove.l 4096(%%a0),%%d2\n\tmove.l 6144(%%a0),%%d2" )

// Measure five 1k.
PIPELINE_LOOP( five_1k, "move.l 0(%%a0),%%d2\n\tmove.l 1024(%%a0),%%d2\n\tmove.l 2048(%%a0),%%d2\n\tmove.l 3072(%%a0),%%d2\n\tmove.l 4096(%%a0),%%d2" )

// Measure five 2k.
PIPELINE_LOOP( five_2k, "move.l 0(%%a0),%%d2\n\tmove.l 2048(%%a0),%%d2\n\tmove.l 4096(%%a0),%%d2\n\tmove.l 6144(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2" )

// Measure hot hits.
PIPELINE_LOOP( hot_hits, "move.l 0(%%a0),%%d2\n\tmove.l 16(%%a0),%%d2\n\tmove.l 32(%%a0),%%d2\n\tmove.l 48(%%a0),%%d2\n\tmove.l 64(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2" )

// Measure after miss.
PIPELINE_LOOP( after_miss, "move.l 0(%%a0),%%d2\n\tmove.l 2048(%%a0),%%d2\n\tmove.l 4096(%%a0),%%d2\n\tmove.l 6144(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2" )

// Measure after delay.
PIPELINE_LOOP( after_delay, "move.l 0(%%a0),%%d2\n\tmove.l 2048(%%a0),%%d2\n\tmove.l 4096(%%a0),%%d2\n\tmove.l 6144(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2\n\tswap %%d4\n\tswap %%d4\n\tmove.l 8192(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2\n\tmove.l 8192(%%a0),%%d2" )

// Check the selected probes after initializing the buffer.
static int run_probes( void )
{
    for ( int i = 0; i < 2064; ++i )
    {
        data[i] = 7;
    }
    return measure( "empty", empty, 0 ) &&
           measure( "spread", spread, 7 ) &&
           measure( "four", four, 7 ) &&
           measure( "five_1k", five_1k, 7 ) &&
           measure( "five_2k", five_2k, 7 ) &&
           measure( "hot_hits", hot_hits, 7 ) &&
           measure( "after_miss", after_miss, 7 ) &&
           measure( "after_delay", after_delay, 7 );
}

#elif defined(TEST_FLOATING)

// Measure empty.
PIPELINE_LOOP( empty, "" )

// Measure absolute.
PIPELINE_LOOP( absolute, FOUR( "fabs.x %%fp0" ) )

// Measure mixed.
PIPELINE_LOOP( mixed, FOUR( "fabs.x %%fp0\n\taddq.l #1,%%d2" ) )

// Measure mul.
PIPELINE_LOOP( mul, FOUR( "fmul.x %%fp1,%%fp0" ) )

// Measure mul one.
PIPELINE_LOOP( mul_one, FOUR( "fmul.x %%fp1,%%fp0\n\taddq.l #1,%%d2" ) )

// Measure mul three.
PIPELINE_LOOP( mul_three, FOUR( "fmul.x %%fp1,%%fp0\n\taddq.l #1,%%d2\n\taddq.l #1,%%d2\n\taddq.l #1,%%d2" ) )

// Measure div.
PIPELINE_LOOP( div, FOUR( "fdiv.x %%fp1,%%fp0" ) )

// Measure root.
PIPELINE_LOOP( root, FOUR( "fsqrt.x %%fp0" ) )

// Measure short index.
PIPELINE_LOOP( short_index, FOUR( "fmove.s 4(%%a0,%%d3.l),%%fp0" ) )

// Measure full index.
PIPELINE_LOOP( full_index, FOUR( "fmove.s (4.w,%%a0,%%d3.l),%%fp0" ) )

// Measure indirect.
PIPELINE_LOOP( indirect, FOUR( "fmove.s ([0,%%a2],%%d3.l,4),%%fp0" ) )

// Measure read ctrl.
PIPELINE_LOOP( read_ctrl, FOUR( "fmove.l %%fpcr,%%d0" ) )

// Measure restore ctrl.
PIPELINE_LOOP( restore_ctrl, FOUR( "fmove.l %%fpcr,%%d0\n\tfmove.l %%d0,%%fpcr" ) )

// Measure store pair.
PIPELINE_LOOP( store_pair, FOUR( "fmovem.x %%fp0-%%fp1,(%%a0)" ) )

// Measure store index.
PIPELINE_LOOP( store_index, FOUR( "fmovem.x %%fp0-%%fp1,4(%%a0,%%d3.l)" ) )

// Check the selected probes after initializing the buffer.
static int run_probes( void )
{
    for ( int i = 0; i < 2064; ++i )
    {
        data[i] = 7;
    }
    return measure( "empty", empty, 0 ) &&
           measure( "absolute", absolute, 0 ) &&
           measure( "mixed", mixed, 100000 ) &&
           measure( "mul", mul, 0 ) &&
           measure( "mul_one", mul_one, 100000 ) &&
           measure( "mul_three", mul_three, 300000 ) &&
           measure( "div", div, 0 ) &&
           measure( "root", root, 0 ) &&
           measure( "short_index", short_index, 0 ) &&
           measure( "full_index", full_index, 0 ) &&
           measure( "indirect", indirect, 0 ) &&
           measure( "read_ctrl", read_ctrl, 0 ) &&
           measure( "restore_ctrl", restore_ctrl, 0 ) &&
           measure( "store_pair", store_pair, 0 ) &&
           measure( "store_index", store_index, 0 );
}

#else
#error Select one test group
#endif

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
    puts( ok ? "PASS clock timing" : "FAIL clock timing" );
    return ok ? 0 : 5;
}
