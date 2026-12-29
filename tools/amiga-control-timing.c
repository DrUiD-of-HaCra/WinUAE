/* Cached register, transfer and branch probes for the non-MMU CE core.
 * m68k-amigaos-gcc -m68040 -O2 -mcrt=nix20 -o ControlTiming amiga-control-timing.c
 * Add -DTEST_BRANCH_HISTORY on an isolated 060 with EBC set for pattern and CACR tests.
 * Add -DTEST_EBC_OFF only on a private 060 emulator with EBC initially set.
 * Each sample contains 12500 groups of eight operations. Stack tests
 * measure a balanced pair. The backward loop is timed separately.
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

#ifdef TEST_EBC_OFF

// Disable branch prediction for this isolated 060 test.
extern ULONG disable_ebc( void );

__asm__( ".text\n\t.even\n_disable_ebc:\n\tmovec %cacr,%d0\n\tbclr #23,%d0\n\tmovec %d0,%cacr\n\trte\n" );

// Restore branch prediction after the last sample.
extern ULONG enable_ebc( void );

__asm__( ".text\n\t.even\n_enable_ebc:\n\tmovec %cacr,%d0\n\tbset #23,%d0\n\tmovec %d0,%cacr\n\trte\n" );

#endif

// Use a common loop and reset flags before each group of eight.
#define PROBE( name, op, finish ) \
static unsigned long name( void ) \
{ \
    unsigned long result; \
    unsigned long data[6] __attribute__((aligned( 16 ))); \
    __asm__ volatile ( \
        "move.l %1,%%a0\n\tmoveq #15,%0\n\tmoveq #1,%%d2\n\tmoveq #28,%%d3\n\t" \
        "moveq #15,%%d4\n\tmoveq #15,%%d5\n\tmoveq #15,%%d6\n\tmoveq #15,%%d7\n\t" \
        "move.l %0,%%a1\n\tmove.l %0,%%a2\n\t" \
        "movem.l %%d4-%%d7/%%a1-%%a2,(%%a0)\n\t" \
        "move.l #12499,%%d1\n\t" \
        "1: tst.l %%d2\n\t.rept 8\n\t" \
        op "\n\t.endr\n\t" \
        "subq.l #1,%%d1\n\tbpl.w 1b\n\t" \
        finish \
        : "=&d"( result ) : "a"( data ) \
        : "d1", "d2", "d3", "d4", "d5", "d6", "d7", "a0", "a1", "a2", "memory", "cc" ); \
    return result; \
}

// Measure control.
PROBE( control, "addq.l #1,%0", "" )

// Measure btst imm.
PROBE( btst_imm, "btst #1,%0", "" )

// Measure btst reg.
PROBE( btst_reg, "btst %%d2,%0", "" )

// Measure bchg imm.
PROBE( bchg_imm, "bchg #1,%0", "" )

// Measure bchg reg.
PROBE( bchg_reg, "bchg %%d2,%0", "" )

// Measure bset imm.
PROBE( bset_imm, "bset #1,%0", "" )

// Measure bset reg.
PROBE( bset_reg, "bset %%d2,%0", "" )

// Measure bclr imm.
PROBE( bclr_imm, "bclr #1,%0", "" )

// Measure bclr reg.
PROBE( bclr_reg, "bclr %%d2,%0", "" )

// Measure bftst imm.
PROBE( bftst_imm, "bftst %0{#28:#4}", "" )

// Measure bftst reg.
PROBE( bftst_reg, "bftst %0{%%d3:#4}", "" )

// Measure bfextu imm.
PROBE( bfextu_imm, "bfextu %0{#28:#4},%%d4", "" )

// Measure bfextu reg.
PROBE( bfextu_reg, "bfextu %0{%%d3:#4},%%d4", "" )

// Measure bfexts imm.
PROBE( bfexts_imm, "bfexts %0{#28:#4},%%d4", "" )

// Measure bfexts reg.
PROBE( bfexts_reg, "bfexts %0{%%d3:#4},%%d4", "" )

// Measure bfclr imm.
PROBE( bfclr_imm, "bfclr %0{#28:#4}", "" )

// Measure bfclr reg.
PROBE( bfclr_reg, "bfclr %0{%%d3:#4}", "" )

// Measure bfset imm.
PROBE( bfset_imm, "bfset %0{#28:#4}", "" )

// Measure bfset reg.
PROBE( bfset_reg, "bfset %0{%%d3:#4}", "" )

// Measure bfchg imm.
PROBE( bfchg_imm, "bfchg %0{#28:#4}", "" )

// Measure bfchg reg.
PROBE( bfchg_reg, "bfchg %0{%%d3:#4}", "" )

// Measure bfffo imm.
PROBE( bfffo_imm, "bfffo %0{#28:#4},%%d4", "" )

// Measure bfffo reg.
PROBE( bfffo_reg, "bfffo %0{%%d3:#4},%%d4", "" )

// Measure bfins imm.
PROBE( bfins_imm, "bfins %%d2,%0{#28:#4}", "" )

// Measure bfins reg.
PROBE( bfins_reg, "bfins %%d2,%0{%%d3:#4}", "" )

// Measure bfextu width.
PROBE( bfextu_width, "bfextu %0{#28:%%d2},%%d4", "" )

// Measure store d1.
PROBE( store_d1, "movem.l %%d4,(%%a0)", "move.l (%%a0),%0" )

// Measure load d1.
PROBE( load_d1, "movem.l (%%a0),%%d4", "move.l %%d4,%0" )

// Measure store d4.
PROBE( store_d4, "movem.l %%d4-%%d7,(%%a0)", "move.l (%%a0),%0" )

// Measure load d4.
PROBE( load_d4, "movem.l (%%a0),%%d4-%%d7", "move.l %%d4,%0" )

// Measure store a2.
PROBE( store_a2, "movem.l %%a1-%%a2,(%%a0)", "move.l (%%a0),%0" )

// Measure load a2.
PROBE( load_a2, "movem.l (%%a0),%%a1-%%a2", "move.l %%a1,%0" )

// Measure store mixed.
PROBE( store_mixed, "movem.l %%d4-%%d7/%%a1-%%a2,(%%a0)", "move.l (%%a0),%0" )

// Measure load mixed.
PROBE( load_mixed, "movem.l (%%a0),%%d4-%%d7/%%a1-%%a2", "move.l %%d4,%0" )

// Measure load word mixed.
PROBE( load_word_mixed, "movem.w (%%a0),%%d4-%%d7/%%a1-%%a2", "move.l %%a2,%0" )

// Measure stack mixed.
PROBE( stack_mixed, "movem.l %%d4-%%d7/%%a1-%%a2,-(%%sp)\n\tmovem.l (%%sp)+,%%d4-%%d7/%%a1-%%a2", "move.l %%a2,%0" )

// Measure stack addr.
PROBE( stack_addr, "movem.l %%a1-%%a2,-(%%sp)\n\tmovem.l (%%sp)+,%%a1-%%a2", "move.l %%a2,%0" )

// Measure bne taken.
PROBE( bne_taken, "bne.s 2f\n\tmoveq #0,%0\n2:", "" )

// Measure beq skip.
PROBE( beq_skip, "beq.w 2f\n2:", "" )

// Measure beq back.
PROBE( beq_back, "2: tst.l %%d2\n\tbeq.s 2b", "" )

// Measure bra fwd.
PROBE( bra_fwd, "bra.s 2f\n\tmoveq #0,%0\n2:", "" )

// Measure dbra taken.
PROBE( dbra_taken, "moveq #1,%%d3\n\tdbra %%d3,2f\n\tmoveq #0,%0\n2:", "" )

// Measure dbra exit.
PROBE( dbra_exit, "moveq #0,%%d3\n\tdbra %%d3,2f\n2:", "" )

// Measure dbne true.
PROBE( dbne_true, "dbne %%d3,2f\n2:", "" )

// Measure dbeq taken.
PROBE( dbeq_taken, "moveq #1,%%d3\n\tdbeq %%d3,2f\n\tmoveq #0,%0\n2:", "" )

// Measure dbne exit.
PROBE( dbne_exit, "moveq #0,%%d3\n\tdbne %%d3,2f\n2:", "" )

// Include one SUBQ per BPL and only one fall-through at the end.
static unsigned long bpl_taken( void )
{
    unsigned long result;
    __asm__ volatile (
        "move.l #99999,%0\n1: subq.l #1,%0\n\tbpl.s 1b"
        : "=&d"( result ) : : "cc" );
    return result;
}

#ifdef TEST_BRANCH_HISTORY

// Count fall-throughs for a fixed BNE site in 100000 loop iterations.
#define BRANCH_PATTERN( name, mask ) \
static unsigned long name( void ) \
{ \
    unsigned long result; \
    __asm__ volatile ( \
        "moveq #0,%0\n\tmove.l #99999,%%d1\n" \
        "1: move.l %%d1,%%d2\n\tandi.l #" #mask ",%%d2\n\t" \
        "bne.s 2f\n\taddq.l #1,%0\n" \
        "2: subq.l #1,%%d1\n\tbpl.s 1b" \
        : "=&d"( result ) : : "d1", "d2", "cc" ); \
    return result; \
}

// Take the forward BNE until the final counter value of zero.
BRANCH_PATTERN( mostly_taken, 131071 )

// Never take the forward BNE.
BRANCH_PATTERN( fall_through, 0 )

// Miss the forward branch on every fourth iteration.
BRANCH_PATTERN( three_of_four, 3 )

// Miss the forward branch on every eighth iteration.
BRANCH_PATTERN( seven_of_eight, 7 )

// Compare CACR writes from supervisor mode on an isolated 060.
// Save D2 and use only read-as-zero command bits or the already set EBC bit.
#define CLEAR_PROBE( name, bit ) \
extern ULONG name ## _super( void ); \
__asm__( ".text\n\t.even\n_" #name "_super:\n\t" \
    "move.l %d2,-(%sp)\n\tmovec %cacr,%d2\n\tbset #" #bit ",%d2\n\t" \
    "move.l #19999,%d1\n\tmoveq #0,%d0\n" \
    "1: movec %d2,%cacr\n\t.rept 4\n\ttst.l %d2\n\tbne.s 2f\n\taddq.l #1,%d0\n2:\n\t.endr\n\t" \
    "subq.l #1,%d1\n\tbpl.s 1b\n\tmove.l (%sp)+,%d2\n\trte\n" ); \
static unsigned long name( void ) \
{ \
    return Supervisor( name ## _super ); \
}

// Rewrite the current value without clearing any history.
CLEAR_PROBE( keep_history, 23 )

// Clear only user history while timing supervisor branches.
CLEAR_PROBE( clear_user, 21 )

// Force cold supervisor branches on every pass.
CLEAR_PROBE( clear_all, 22 )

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

// Check cache state, run the probes and release timer.device.
int main( void )
{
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
#ifdef TEST_EBC_OFF
    const ULONG original = Supervisor( read_cacr );
    printf( "Initial CACR %08lx\n", (unsigned long)original );
    if ( original & 0x00800000 )
    {
        Supervisor( disable_ebc );
    }
    const ULONG active = Supervisor( read_cacr );
#endif
    printf( "CACR %08lx\n", (unsigned long)Supervisor( read_cacr ) );
    int ok = measure( "control", control, 100015 ) &&
             measure( "btst_imm", btst_imm, 15 ) &&
             measure( "btst_reg", btst_reg, 15 ) &&
             measure( "bchg_imm", bchg_imm, 15 ) &&
             measure( "bchg_reg", bchg_reg, 15 ) &&
             measure( "bset_imm", bset_imm, 15 ) &&
             measure( "bset_reg", bset_reg, 15 ) &&
             measure( "bclr_imm", bclr_imm, 13 ) &&
             measure( "bclr_reg", bclr_reg, 13 ) &&
             measure( "bftst_imm", bftst_imm, 15 ) &&
             measure( "bftst_reg", bftst_reg, 15 ) &&
             measure( "bfextu_imm", bfextu_imm, 15 ) &&
             measure( "bfextu_reg", bfextu_reg, 15 ) &&
             measure( "bfexts_imm", bfexts_imm, 15 ) &&
             measure( "bfexts_reg", bfexts_reg, 15 ) &&
             measure( "bfclr_imm", bfclr_imm, 0 ) &&
             measure( "bfclr_reg", bfclr_reg, 0 ) &&
             measure( "bfset_imm", bfset_imm, 15 ) &&
             measure( "bfset_reg", bfset_reg, 15 ) &&
             measure( "bfchg_imm", bfchg_imm, 15 ) &&
             measure( "bfchg_reg", bfchg_reg, 15 ) &&
             measure( "bfffo_imm", bfffo_imm, 15 ) &&
             measure( "bfffo_reg", bfffo_reg, 15 ) &&
             measure( "bfins_imm", bfins_imm, 1 ) &&
             measure( "bfins_reg", bfins_reg, 1 ) &&
             measure( "bfextu_width", bfextu_width, 15 ) &&
             measure( "store_d1", store_d1, 15 ) &&
             measure( "load_d1", load_d1, 15 ) &&
             measure( "store_d4", store_d4, 15 ) &&
             measure( "load_d4", load_d4, 15 ) &&
             measure( "store_a2", store_a2, 15 ) &&
             measure( "load_a2", load_a2, 15 ) &&
             measure( "store_mixed", store_mixed, 15 ) &&
             measure( "load_mixed", load_mixed, 15 ) &&
             measure( "load_word_mixed", load_word_mixed, 15 ) &&
             measure( "stack_mixed", stack_mixed, 15 ) &&
             measure( "stack_addr", stack_addr, 15 ) &&
             measure( "bne_taken", bne_taken, 15 ) &&
             measure( "beq_skip", beq_skip, 15 ) &&
             measure( "beq_back", beq_back, 15 ) &&
             measure( "bra_fwd", bra_fwd, 15 ) &&
             measure( "dbra_taken", dbra_taken, 15 ) &&
             measure( "dbra_exit", dbra_exit, 15 ) &&
             measure( "dbne_true", dbne_true, 15 ) &&
             measure( "dbeq_taken", dbeq_taken, 15 ) &&
             measure( "dbne_exit", dbne_exit, 15 ) &&
             measure( "bpl_taken", bpl_taken, 0xffffffffUL );
#ifdef TEST_EBC_OFF
    if ( original & 0x00800000 )
    {
        Supervisor( enable_ebc );
    }
    const ULONG restored = Supervisor( read_cacr );
    printf( "Restored CACR %08lx\n", (unsigned long)restored );
    ok = ok && (original & 0x00800000) && active == (original & ~0x00800000UL) &&
         restored == original;
#endif
#ifdef TEST_BRANCH_HISTORY
    const ULONG before = Supervisor( read_cacr );
    ok = ok && (before & 0x00800000) &&
         measure( "mostly_taken", mostly_taken, 1 ) &&
         measure( "fall_through", fall_through, 100000 ) &&
         measure( "three_of_four", three_of_four, 25000 ) &&
         measure( "seven_of_eight", seven_of_eight, 12500 ) &&
         measure( "keep_history", keep_history, 0 ) &&
         measure( "clear_user", clear_user, 0 ) &&
         measure( "clear_all", clear_all, 0 ) &&
         Supervisor( read_cacr ) == before;
#endif
    CloseDevice( (struct IORequest *)req );
    DeleteIORequest( req );
    DeleteMsgPort( port );
    puts( ok ? "PASS control timing" : "FAIL control timing" );
    return ok ? 0 : 5;
}
