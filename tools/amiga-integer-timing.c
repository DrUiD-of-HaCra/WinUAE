/* Integer timing probe for the non-MMU 040/060 CE interpreter.
 * m68k-amigaos-gcc -m68040 -O2 -mcrt=nix20 -o IntegerTiming amiga-integer-timing.c
 * Enable both caches and run from Fast RAM. Each sample has 25000 groups of
 * eight dependent operations, one SUBQ and one BPL. DIV.W may exit early on
 * real 060s. These operands check the emulator's model, not divider latency.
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

// Generate identical loops apart from the operation being measured.
#define TIMING_LOOP( name, op ) \
static unsigned long name( void ) \
{ \
    unsigned long result; \
    /* Clear X for the first ROX group. SUBQ clears it between groups. */ \
    __asm__ volatile ( \
        "move.l #24999,%%d1\n\t" \
        "sub.l %0,%0\n\tmoveq #15,%0\n\tmoveq #1,%%d2\n\t" \
        "1: .rept 8\n\t" \
        op "\n\t" \
        ".endr\n\t" \
        "subq.l #1,%%d1\n\tbpl.s 1b" \
        : "=&d"( result ) : : "d1", "d2", "cc" ); \
    return result; \
}

// Measure the cached control loop.
TIMING_LOOP( control, "addq.l #1,%0" )

// Measure unsigned word division.
TIMING_LOOP( divuw, "divu.w %%d2,%0" )

// Measure signed word division.
TIMING_LOOP( divsw, "divs.w %%d2,%0" )

// Measure unsigned word multiplication.
TIMING_LOOP( muluw, "mulu.w %%d2,%0" )

// Measure signed word multiplication.
TIMING_LOOP( mulsw, "muls.w %%d2,%0" )

// Measure unsigned long division.
TIMING_LOOP( divul, "divu.l %%d2,%0" )

// Measure signed long division.
TIMING_LOOP( divsl, "divs.l %%d2,%0" )

// Measure unsigned long multiplication.
TIMING_LOOP( mulul, "mulu.l %%d2,%0" )

// Measure signed long multiplication.
TIMING_LOOP( mulsl, "muls.l %%d2,%0" )

// Measure ASL with an immediate count.
TIMING_LOOP( aslimm, "asl.l #1,%0" )

// Measure ASL with a register count.
TIMING_LOOP( aslreg, "asl.l %%d2,%0" )

// Measure ASR with an immediate count.
TIMING_LOOP( asrimm, "asr.l #1,%0" )

// Measure ASR with a register count.
TIMING_LOOP( asrreg, "asr.l %%d2,%0" )

// Measure LSL with an immediate count.
TIMING_LOOP( lslimm, "lsl.l #1,%0" )

// Measure LSL with a register count.
TIMING_LOOP( lslreg, "lsl.l %%d2,%0" )

// Measure LSR with an immediate count.
TIMING_LOOP( lsrimm, "lsr.l #1,%0" )

// Measure LSR with a register count.
TIMING_LOOP( lsrreg, "lsr.l %%d2,%0" )

// Measure ROL with an immediate count.
TIMING_LOOP( rolimm, "rol.l #1,%0" )

// Measure ROL with a register count.
TIMING_LOOP( rolreg, "rol.l %%d2,%0" )

// Measure ROR with an immediate count.
TIMING_LOOP( rorimm, "ror.l #1,%0" )

// Measure ROR with a register count.
TIMING_LOOP( rorreg, "ror.l %%d2,%0" )

// Measure ROXL with an immediate count.
TIMING_LOOP( roxlimm, "roxl.l #1,%0" )

// Measure ROXL with a register count.
TIMING_LOOP( roxlreg, "roxl.l %%d2,%0" )

// Measure ROXR with an immediate count.
TIMING_LOOP( roxrimm, "roxr.l #1,%0" )

// Measure ROXR with a register count.
TIMING_LOOP( roxrreg, "roxr.l %%d2,%0" )

// Warm the loop and validate the arithmetic before recording three samples.
static int measure( const char *name, unsigned long (*loop)( void ), unsigned long expected )
{
    if ( loop( ) != expected )
    {
        return 0;
    }
    for ( int i = 0; i < 3; ++i )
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
    int ok = measure( "control", control, 200015 ) &&
             measure( "divu.w", divuw, 15 ) && measure( "divs.w", divsw, 15 ) &&
             measure( "mulu.w", muluw, 15 ) && measure( "muls.w", mulsw, 15 ) &&
             measure( "divu.l", divul, 15 ) && measure( "divs.l", divsl, 15 ) &&
             measure( "mulu.l", mulul, 15 ) && measure( "muls.l", mulsl, 15 ) &&
             measure( "asl.l.imm", aslimm, 0 ) &&
             measure( "asl.l.reg", aslreg, 0 ) &&
             measure( "asr.l.imm", asrimm, 0 ) &&
             measure( "asr.l.reg", asrreg, 0 ) &&
             measure( "lsl.l.imm", lslimm, 0 ) &&
             measure( "lsl.l.reg", lslreg, 0 ) &&
             measure( "lsr.l.imm", lsrimm, 0 ) &&
             measure( "lsr.l.reg", lsrreg, 0 ) &&
             measure( "rol.l.imm", rolimm, 15 ) &&
             measure( "rol.l.reg", rolreg, 15 ) &&
             measure( "ror.l.imm", rorimm, 15 ) &&
             measure( "ror.l.reg", rorreg, 15 ) &&
             measure( "roxl.l.imm", roxlimm, 0 ) &&
             measure( "roxl.l.reg", roxlreg, 0 ) &&
             measure( "roxr.l.imm", roxrimm, 0 ) &&
             measure( "roxr.l.reg", roxrreg, 0 );
    CloseDevice( (struct IORequest *)req );
    DeleteIORequest( req );
    DeleteMsgPort( port );
    puts( ok ? "PASS integer timing" : "FAIL integer timing" );
    return ok ? 0 : 5;
}
