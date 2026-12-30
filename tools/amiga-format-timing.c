/* Add -DTEST_PIPELINE040 for the extended 040 overlap and arithmetic probes.
 * Warm-cache MOVE, pipeline and set-conflict probes for a private emulator.
 * m68k-amigaos-gcc -m68040 -O2 -mcrt=nix20 -o FormatTiming amiga-format-timing.c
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

// The raw opwords use A0 as the data base, A2 for indirection,
// D2.L as the zero index, D4 as store data and D0 as the result.
#define FORMAT_LOOP( name, body ) \
static unsigned long name( void ) \
{ \
    register unsigned long result __asm__( "d0" ); \
    unsigned long *pointer = data; \
    data[1] = 9; \
    __asm__ volatile ( \
        "move.l %1,%%a0\n\tmove.l %2,%%a2\n\t" \
        "moveq #0,%%d0\n\tmoveq #0,%%d2\n\tmoveq #11,%%d4\n\tmoveq #0,%%d5\n\t" \
        "move.l #24999,%%d3\n" \
        "1: " body "\n\tdbra %%d3,1b" \
        : "=&d"( result ) : "a"( data ), "a"( &pointer ) \
        : "d2", "d3", "d4", "d5", "a0", "a1", "a2", "cc", "memory" ); \
    return result; \
}

// Measure empty.
FORMAT_LOOP( empty, "" )

// Measure brief.
FORMAT_LOOP( brief, ".word 0x2030,0x2800" )

// Measure null bd.
FORMAT_LOOP( null_bd, ".word 0x2030,0x2910" )

// Measure word bd.
FORMAT_LOOP( word_bd, ".word 0x2030,0x2920,4" )

// Measure long bd.
FORMAT_LOOP( long_bd, ".word 0x2030,0x2930,0,4" )

// Measure pre.
FORMAT_LOOP( pre, ".word 0x2032,0x2911" )

// Measure pre word.
FORMAT_LOOP( pre_word, ".word 0x2032,0x2912,4" )

// Measure post.
FORMAT_LOOP( post, ".word 0x2032,0x2915" )

// Measure post long.
FORMAT_LOOP( post_long, ".word 0x2032,0x2917,0,4" )

// Measure no index.
FORMAT_LOOP( no_index, ".word 0x2032,0x2951" )

// Measure store.
FORMAT_LOOP( store, ".word 0x2184,0x2920,4\n\tmove.l 4(%%a0),%%d0" )

// Measure store pre.
FORMAT_LOOP( store_pre, ".word 0x2584,0x2912,4\n\tmove.l 4(%%a0),%%d0" )

// Measure store post.
FORMAT_LOOP( store_post, ".word 0x2584,0x2916,4\n\tmove.l 4(%%a0),%%d0" )

// Measure two brief.
FORMAT_LOOP( two_brief, ".word 0x21b0,0x2800,0x2804\n\tmove.l 4(%%a0),%%d0" )

// Measure two full.
FORMAT_LOOP( two_full, ".word 0x21b0,0x2920,0,0x2920,4\n\tmove.l 4(%%a0),%%d0" )

// Measure two indirect.
FORMAT_LOOP( two_indirect, ".word 0x25b2,0x2911,0x2916,4\n\tmove.l 4(%%a0),%%d0" )

// Measure dependent.
FORMAT_LOOP( dependent, "add.l %%d5,%%d2\n\t.word 0x2030,0x2920,4" )

// Measure suppressed.
FORMAT_LOOP( suppressed, "add.l %%d5,%%d2\n\t.word 0x2030,0x2960,4" )

// Measure extw.
FORMAT_LOOP( extw, "ext.w %%d5" )

// Measure lea pc.
FORMAT_LOOP( lea_pc, "lea 24(%%pc),%%a1" )

// Measure abcd.
FORMAT_LOOP( abcd, "abcd %%d4,%%d5" )

// Measure overlap.
FORMAT_LOOP( overlap, "abcd %%d4,%%d5\n\tlea 24(%%pc),%%a1" )

// Measure reverse.
FORMAT_LOOP( reverse, "lea 24(%%pc),%%a1\n\tabcd %%d4,%%d5" )

// Measure interlock.
FORMAT_LOOP( interlock, "abcd %%d4,%%d5\n\t.word 0x2030,0x2920,4" )

// Measure no lead.
FORMAT_LOOP( no_lead, "abcd %%d4,%%d5\n\t.word 0x2030,0x2800" )

// Measure spread.
FORMAT_LOOP( spread, "move.l 0(%%a0),%%d0\n\tmove.l 16(%%a0),%%d0\n\tmove.l 32(%%a0),%%d0\n\tmove.l 48(%%a0),%%d0\n\tmove.l 64(%%a0),%%d0" )

// Measure four 2k.
FORMAT_LOOP( four_2k, "move.l 0(%%a0),%%d0\n\tmove.l 2048(%%a0),%%d0\n\tmove.l 4096(%%a0),%%d0\n\tmove.l 6144(%%a0),%%d0\n\tmove.l 0(%%a0),%%d0" )

// Measure five 1k.
FORMAT_LOOP( five_1k, "move.l 0(%%a0),%%d0\n\tmove.l 1024(%%a0),%%d0\n\tmove.l 2048(%%a0),%%d0\n\tmove.l 3072(%%a0),%%d0\n\tmove.l 4096(%%a0),%%d0" )

// Measure five 2k.
FORMAT_LOOP( five_2k, "move.l 0(%%a0),%%d0\n\tmove.l 2048(%%a0),%%d0\n\tmove.l 4096(%%a0),%%d0\n\tmove.l 6144(%%a0),%%d0\n\tmove.l 8192(%%a0),%%d0" )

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

#ifdef TEST_PIPELINE040
// Use D7 for DBRA so the manual's D0 through D3 operands stay independent.
// Clear X before ABCD and read the arithmetic result back from D2.
#define PIPELINE_LOOP( name, body ) \
static unsigned long name( void ) \
{ \
    register unsigned long result __asm__( "d2" ); \
    unsigned long *pointer = data; \
    data[1] = 9; \
    __asm__ volatile ( \
        "move.l %1,%%a0\n\tmove.l %2,%%a2\n\t" \
        "moveq #0,%%d0\n\tmoveq #0,%%d1\n\tmoveq #0,%%d2\n\tmoveq #0,%%d3\n\t" \
        "moveq #3,%%d4\n\tmove.l #24999,%%d7\n\tsub.l %%d1,%%d1\n" \
        "1: " body "\n\tdbra %%d7,1b" \
        : "=&d"( result ) : "a"( data ), "a"( &pointer ) \
        : "d0", "d1", "d3", "d4", "d7", "a0", "a1", "a2", "cc", "memory" ); \
    return result; \
}

#define PAD "trapf\n\t"
#define LEA_PC "lea 0x24(%%pc),%%a1\n\t"
#define BCD "abcd %%d0,%%d1\n\t"
#define ADD_INDEX "add.l 4(%%a0,%%d3.w),%%d2\n\t"

// Measure the counter and the three surrounding TRAPF instructions separately.
PIPELINE_LOOP( counter, "" )

// Subtract this wrapper from each padded sequence.
PIPELINE_LOOP( padding, PAD PAD PAD )

// Compare the two orders from MC68040UM figure 10-2.
PIPELINE_LOOP( lea_bcd, PAD LEA_PC BCD PAD PAD )

// Reverse the order while keeping the register assignments.
PIPELINE_LOOP( bcd_lea, PAD BCD LEA_PC PAD PAD )

// Retain both LEAs in the example.
PIPELINE_LOOP( sandwich, PAD LEA_PC BCD LEA_PC PAD PAD )

// Measure the brief An index in figure 10-3 by itself.
PIPELINE_LOOP( add_index, ADD_INDEX )

// Follow the BCD instruction with the same indexed operation.
PIPELINE_LOOP( bcd_add, PAD BCD ADD_INDEX PAD PAD )

// Use the full format without a base displacement.
PIPELINE_LOOP( add_null, ".word 0xd4b0,0x3910" )

// Use a word displacement.
PIPELINE_LOOP( add_word, ".word 0xd4b0,0x3920,4" )

// Read a preindexed pointer from A2.
PIPELINE_LOOP( add_pre, ".word 0xd4b2,0x3911" )

// Add the outer displacement after fetching the pointer.
PIPELINE_LOOP( add_outer, ".word 0xd4b2,0x3912,4" )

// Add the index after fetching the pointer.
PIPELINE_LOOP( add_post, ".word 0xd4b2,0x3915" )

// Include an outer displacement in the postindexed case.
PIPELINE_LOOP( add_post_outer, ".word 0xd4b2,0x3916,4" )

// Check a non-indexed arithmetic control.
PIPELINE_LOOP( add_plain, "add.l (%%a0),%%d2" )

// Check a word operation and wraparound.
PIPELINE_LOOP( sub_word, "sub.w 6(%%a0,%%d3.w),%%d2" )

// Check the byte operation.
PIPELINE_LOOP( or_byte, "or.b 7(%%a0,%%d3.w),%%d2" )

// Read back an indexed destination after an even number of toggles.
PIPELINE_LOOP( xor_store, "eor.l %%d4,4(%%a0,%%d3.w)\n\tmove.l 4(%%a0),%%d2" )

// Read the word of the indexed test itself.
PIPELINE_LOOP( test_pc, ".word 0x4a7b,0x3000" )

// Read a PC-relative word without an index.
PIPELINE_LOOP( test_d16, ".word 0x4a7a,0" )

// Use a separate result register for a logical source.
PIPELINE_LOOP( and_index, "and.l 4(%%a0,%%d3.w),%%d2" )

// Check the wrapped sequences and the common arithmetic paths.
static int run_pipeline( void )
{
    return measure( "counter", counter, 0 ) &&
           measure( "padding", padding, 0 ) &&
           measure( "lea_bcd", lea_bcd, 0 ) &&
           measure( "bcd_lea", bcd_lea, 0 ) &&
           measure( "sandwich", sandwich, 0 ) &&
           measure( "add_index", add_index, 225000 ) &&
           measure( "bcd_add", bcd_add, 225000 ) &&
           measure( "add_null", add_null, 175000 ) &&
           measure( "add_word", add_word, 225000 ) &&
           measure( "add_pre", add_pre, 175000 ) &&
           measure( "add_outer", add_outer, 225000 ) &&
           measure( "add_post", add_post, 175000 ) &&
           measure( "add_post_outer", add_post_outer, 225000 ) &&
           measure( "add_plain", add_plain, 175000 ) &&
           measure( "sub_word", sub_word, (unsigned short)( 0 - 225000 ) ) &&
           measure( "or_byte", or_byte, 9 ) &&
           measure( "xor_store", xor_store, 9 ) &&
           measure( "test_pc", test_pc, 0 ) &&
           measure( "test_d16", test_d16, 0 ) &&
           measure( "and_index", and_index, 0 );
}
#endif

// Use identical code for both processors except for the 040 pipeline examples.
static int run_probes( void )
{
    for ( int i = 0; i < 2064; ++i )
    {
        data[i] = 7;
    }
#ifdef TEST_PIPELINE040
    if ( !(SysBase->AttnFlags & AFF_68060) && !run_pipeline( ) )
    {
        return 0;
    }
#endif
    return measure( "empty", empty, 0 ) &&
           measure( "brief", brief, 7 ) &&
           measure( "null_bd", null_bd, 7 ) &&
           measure( "word_bd", word_bd, 9 ) &&
           measure( "long_bd", long_bd, 9 ) &&
           measure( "pre", pre, 7 ) &&
           measure( "pre_word", pre_word, 9 ) &&
           measure( "post", post, 7 ) &&
           measure( "post_long", post_long, 9 ) &&
           measure( "no_index", no_index, 7 ) &&
           measure( "store", store, 11 ) &&
           measure( "store_pre", store_pre, 11 ) &&
           measure( "store_post", store_post, 11 ) &&
           measure( "two_brief", two_brief, 7 ) &&
           measure( "two_full", two_full, 7 ) &&
           measure( "two_indirect", two_indirect, 7 ) &&
           measure( "dependent", dependent, 9 ) &&
           measure( "suppressed", suppressed, 9 ) &&
           ((SysBase->AttnFlags & AFF_68060) ||
            (measure( "extw", extw, 0 ) &&
             measure( "lea_pc", lea_pc, 0 ) &&
             measure( "abcd", abcd, 0 ) &&
             measure( "overlap", overlap, 0 ) &&
             measure( "reverse", reverse, 0 ) &&
             measure( "interlock", interlock, 9 ) &&
             measure( "no_lead", no_lead, 7 ))) &&
           measure( "spread", spread, 7 ) &&
           measure( "four_2k", four_2k, 7 ) &&
           measure( "five_1k", five_1k, 7 ) &&
           measure( "five_2k", five_2k, 7 );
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
    puts( ok ? "PASS format timing" : "FAIL format timing" );
    return ok ? 0 : 5;
}
