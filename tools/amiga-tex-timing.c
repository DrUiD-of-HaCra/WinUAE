/* Timing probes for the ROLLER indexed copy and perspective gradient.
 * m68k-amigaos-gcc -m68060 -O2 -mcrt=nix20 -o TexTiming amiga-tex-timing.c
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

// Check the copied byte or arithmetic result after 100000 loop bodies.
#define TEX_LOOP( name, body, readback ) \
static unsigned long name( void ) \
{ \
    unsigned long data[2] = { 0x0b000000, 0 }; \
    register unsigned long result __asm__( "d0" ); \
    __asm__ volatile ( \
        "move.l %1,%%a0\n\tmoveq #0,%%d0\n\tmoveq #0,%%d2\n\t" \
        "moveq #1,%%d5\n\tfmove.l %%d5,%%fp1\n\t" \
        "moveq #11,%%d4\n\tfmove.l %%d4,%%fp0\n\tmoveq #0,%%d5\n\t" \
        "move.l #12499,%%d3\n" \
        "1: .rept 8\n\t" body "\n\t.endr\n\tdbra %%d3,1b\n\t" readback \
        : "=&d"( result ) : "a"( data ) \
        : "d2", "d3", "d4", "d5", "a0", "fp0", "fp1", "cc", "memory" ); \
    return result; \
}

// Measure empty.
TEX_LOOP( empty, "", "" )

// Measure tex byte.
TEX_LOOP( tex_byte, "move.b (%%a0,%%d2.w),4(%%a0)", "move.b 4(%%a0),%%d0" )

// Measure tex long.
TEX_LOOP( tex_long, "move.b (%%a0,%%d2.l),4(%%a0)", "move.b 4(%%a0),%%d0" )

// Measure memcopy.
TEX_LOOP( memcopy, "move.l (%%a0),4(%%a0)", "move.b 4(%%a0),%%d0" )

// Measure index w.
TEX_LOOP( index_w, "and.w %%d5,%%d2\n\tmove.b (%%a0,%%d2.w),4(%%a0)", "move.b 4(%%a0),%%d0" )

// Measure index l.
TEX_LOOP( index_l, "and.l %%d5,%%d2\n\tmove.b (%%a0,%%d2.l),4(%%a0)", "move.b 4(%%a0),%%d0" )

// Measure step.
TEX_LOOP( step, "add.l %%d4,%%d2\n\taddx.b %%d5,%%d2", "" )

// Measure swap.
TEX_LOOP( swap, "swap %%d2", "" )

// Measure fmove in.
TEX_LOOP( fmove_in, "fmove.l %%d4,%%fp0", "" )

// Measure fmove mem.
TEX_LOOP( fmove_mem, "fmove.l (%%a0),%%fp0", "" )

// Measure fmove out.
TEX_LOOP( fmove_out, "fmove.l %%fp0,%%d0", "" )

// Measure fintrz.
TEX_LOOP( fintrz, "fintrz.x %%fp0,%%fp0", "" )

// Measure mul.
TEX_LOOP( mul, "fdmul.x %%fp1,%%fp0", "" )

// Measure div.
TEX_LOOP( div, "fsdiv.x %%fp1,%%fp0", "" )

// Measure gradient.
TEX_LOOP( gradient, "fdmove.l %%d4,%%fp0\n\tfdmul.x %%fp1,%%fp0\n\tfintrz.x %%fp0,%%fp0\n\tfmove.l %%fp0,%%d0", "" )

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

// Reject a timing sample when its result changes.
static int run_probes( void )
{
    return measure( "empty", empty, 0 ) &&
           measure( "tex_byte", tex_byte, 11 ) &&
           measure( "tex_long", tex_long, 11 ) &&
           measure( "memcopy", memcopy, 11 ) &&
           measure( "index_w", index_w, 11 ) &&
           measure( "index_l", index_l, 11 ) &&
           measure( "step", step, 0 ) &&
           measure( "swap", swap, 0 ) &&
           measure( "fmove_in", fmove_in, 0 ) &&
           measure( "fmove_mem", fmove_mem, 0 ) &&
           measure( "fmove_out", fmove_out, 11 ) &&
           measure( "fintrz", fintrz, 0 ) &&
           measure( "mul", mul, 0 ) &&
           measure( "div", div, 0 ) &&
           measure( "gradient", gradient, 11 );
}

// Preserve PCR across scalar and superscalar measurements.
int main( void )
{
    if ( !(SysBase->AttnFlags & AFF_68060) )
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
    puts( ok ? "PASS texture timing" : "FAIL texture timing" );
    return ok ? 0 : 5;
}
