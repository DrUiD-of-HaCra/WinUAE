/* Independent byte-copy and comparison probe for AmigaOS 3.x, stack ABI. */
#include <exec/types.h>
#ifdef HYPERJIT_PAIRS
#include <exec/memory.h>
#endif
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <stdio.h>
#include <string.h>

struct Device *TimerBase;
struct state
{
    ULONG d0, d1, ccr;
    UBYTE *a0, *a1;
};

// Save all registers changed by the test loops before the caller can change CCR.
extern void byte_loop( UBYTE *dst, UBYTE *src, struct state *s, ULONG compare, ULONG x );

__asm__(
    ".text\n\t.even\n_byte_loop:\n"
    "movem.l %d2/%a2,-(%sp)\n"
    "movea.l 12(%sp),%a0\n"
    "movea.l 16(%sp),%a1\n"
    "movea.l 20(%sp),%a2\n"
    "move.l #0x12345678,%d0\n"
    "move.l #0xabcdef12,%d1\n"
    "moveq #0,%d2\n"
    "tst.l 24(%sp)\n"
    "bne.s 2f\n"
    "move.w 30(%sp),%ccr\n"
    "1: move.b (%a1)+,%d1\n"
    "move.b %d1,(%a0)+\n"
    "bne.s 1b\n"
    "bra.s 4f\n"
    "2: move.w 30(%sp),%ccr\n"
    "3: move.b (%a1)+,%d1\n"
    "move.b (%a0)+,%d0\n"
    "beq.s 4f\n"
    "cmp.b %d0,%d1\n"
    "beq.s 3b\n"
    "4: move.w %ccr,%d2\n"
    "movem.l %d0-%d2/%a0-%a1,(%a2)\n"
    "movem.l (%sp)+,%d2/%a2\n"
    "rts\n" );

static UBYTE a[8192], b[8192], expected[8192];
static unsigned long digest = 1;

// Check postincrements, partial registers, CCR and every byte including guards.
static int check( unsigned n, unsigned offset, unsigned variant, unsigned x )
{
    const unsigned start = 16 + offset;
    const unsigned other = 19 - offset;
    UBYTE *dst = a + start;
    UBYTE *src = b + other;
    struct state s;
    memset( a, 0x5a, sizeof( a ) );
    memset( b, 0xa5, sizeof( b ) );
    for ( unsigned i = 0; i < n; ++i )
    {
        src[i] = (i * 73 + 19) % 255 + 1;
    }
    src[n] = 0;
    if ( variant )
    {
        memcpy( dst, src, n + 1 );
        if ( variant > 1 && n )
        {
            unsigned k = variant == 2 ? 0 : n - 1;
            dst[k] = variant == 4 ? 0 : (src[k] == 255 ? 1 : 255);
        }
    }
    memcpy( expected, a, sizeof( a ) );
    if ( !variant )
    {
        memcpy( expected + start, src, n + 1 );
    }
    unsigned last = 0;
    while ( variant && dst[last] && dst[last] == src[last] )
    {
        ++last;
    }
    if ( !variant )
    {
        last = n;
    }
    unsigned u = src[last], v = expected[start + last];
    unsigned flags = x | 4;
    if ( variant && v )
    {
        unsigned diff = (u - v) & 255;
        flags = x | ((diff & 128) ? 8 : 0) | (diff ? 0 : 4)
            | (((u^v) & (u^diff) & 128) ? 2 : 0) | (u < v);
    }
    byte_loop( dst, src, &s, variant, x );
    if ( s.a0 != dst + last + 1 || s.a1 != src + last + 1 ||
         s.d0 != (variant ? 0x12345600UL + v : 0x12345678UL) ||
         s.d1 != 0xabcdef00UL + u || (s.ccr & 31) != flags ||
         memcmp( a, expected, sizeof( a ) ) )
    {
        printf( "FAIL %u %u %u %u %08lx %08lx %lu %u\n",
            n, offset, variant, x, s.d0, s.d1, s.ccr, flags );
        return 0;
    }
    digest = digest * 33 + s.d0 + s.d1 + flags + last;
    return 1;
}

// Signal the host outside timed intervals.
static int mark( const char *path )
{
    FILE *f = fopen( path, "w" );
    return f && fclose( f ) == 0;
}

// Time one copy followed by one equal comparison of 256 bytes per iteration.
static ULONG batch( unsigned runs, ULONG *hz )
{
    struct EClockVal start, end;
    struct state s;
    *hz = ReadEClock( &start );
    for ( unsigned i = 0; i < runs; ++i )
    {
        byte_loop( a, b, &s, 0, 16 );
        byte_loop( a, b, &s, 1, 16 );
    }
    ReadEClock( &end );
    if ( s.a0 != a + 256 || s.a1 != b + 256 || (s.ccr & 31) != 20 ||
         s.d0 != 0x12345600UL || s.d1 != 0xabcdef00UL || memcmp( a, b, 256 ) )
    {
        return 0;
    }
    return end.ev_lo - start.ev_lo;
}

// Run a warmup and seven checked batches with EClock and host markers.
static int measure( void )
{
    ULONG ticks[7], hz;
    memset( b, 0x9b, 255 );
    b[255] = 0;
    if ( !batch( 40000, &hz ) || !mark( "warm.done" ) )
    {
        return 3;
    }
    for ( unsigned i = 0; i < 7; ++i )
    {
#ifdef HYPERJIT_PAIRS
        char marker[] = "hjit0.go";
        marker[4] = '1' + i;
        if ( !mark( marker ) )
        {
            return 6;
        }
#endif
        ticks[i] = batch( 400000, &hz );
        if ( !ticks[i] )
        {
            return 4;
        }
    }
    if ( !mark( "timed.done" ) )
    {
        return 5;
    }
    for ( unsigned i = 0; i < 7; ++i )
    {
        printf( "RUN %u 400000 %lu %lu\n", i + 1, ticks[i], hz );
    }
    return 0;
}

#ifdef HYPERJIT_PAIRS
// Exercise forward overlap, identical buffers, zero length and guard bytes.
static int copy_cases( UBYTE *memory, unsigned cases )
{
    unsigned seed = 0x21068060;
    struct state s;
    for ( unsigned i = 0; i < cases; ++i )
    {
        seed = seed * 1664525u + 1013904223u;
        unsigned n = i < 8 ? i : (seed >> 24);
        unsigned src = 48 + (seed & 15);
        unsigned dst = src - ((seed >> 8) & 31);
        unsigned x = i & 1 ? 16 : 0;
        if ( !n )
        {
            dst = src + 1;
        }
        memset( memory, 0x5a, 320 );
        for ( unsigned j = 0; j < n; ++j )
        {
            memory[src + j] = ((seed >> 16) + j * 73) % 255 + 1;
        }
        memory[src + n] = 0;
        memcpy( expected, memory, 320 );
        memmove( expected + dst, expected + src, n + 1 );
        byte_loop( memory + dst, memory + src, &s, 0, x );
        if ( s.a0 != memory + dst + n + 1 || s.a1 != memory + src + n + 1 ||
             s.d0 != 0x12345678UL || s.d1 != 0xabcdef00UL || (s.ccr & 31) != (x | 4) ||
             memcmp( memory, expected, 320 ) )
        {
            printf( "FAIL overlap %u %u %u %u\n", i, n, src, dst );
            return 0;
        }
        if ( i == 64 )
        {
            CacheClearU( );
        }
    }
    return 1;
}
#endif

#ifdef HYPERJIT_EDGES
#include "copy-edges.h"
#endif

// Run correctness cases in both modes and enable timing only when requested.
int main( int argc, char **argv )
{
    static const unsigned lengths[] = { 0, 1, 2, 3, 7, 15, 16, 31, 63, 127, 254, 255, 256, 257, 4095, 4096 };
    unsigned cases = 0;
#ifdef HYPERJIT_PAIRS
    if ( !mark( "hjit0.go" ) || !copy_cases( a, 100000 ) )
    {
        return 7;
    }
    UBYTE *chip = AllocMem( 320, MEMF_CHIP );
    if ( !chip )
    {
        return 8;
    }
    int ok = copy_cases( chip, 128 );
    FreeMem( chip, 320 );
    if ( !ok )
    {
        return 9;
    }
#endif
    for ( unsigned i = 0; i < sizeof( lengths ) / sizeof( lengths[0] ); ++i )
    {
        for ( unsigned offset = 0; offset < 4; ++offset )
        {
            for ( unsigned variant = 0; variant < 5; ++variant )
            {
                for ( unsigned x = 0; x <= 16; x += 16 )
                {
                    if ( !check( lengths[i], offset, variant, x ) )
                    {
                        return 1;
                    }
                    ++cases;
                }
            }
        }
    }
    printf( "PASS %u %08lx\n", cases, digest );
#ifdef HYPERJIT_EDGES
    if ( !edge_invalidation( ) || !edge_interrupts( ) )
    {
        return 10;
    }
#endif
    if ( argc == 1 )
    {
        return 0;
    }
    if ( argc != 2 || strcmp( argv[1], "time" ) )
    {
        return 2;
    }
    struct MsgPort *port = CreateMsgPort( );
    int rc = 2;
    if ( port )
    {
        struct timerequest *req = (struct timerequest *) CreateIORequest( port, sizeof( *req ) );
        if ( req )
        {
            if ( !OpenDevice( TIMERNAME, UNIT_ECLOCK, (struct IORequest *) req, 0 ) )
            {
                TimerBase = req->tr_node.io_Device;
                rc = measure( );
                CloseDevice( (struct IORequest *) req );
            }
            DeleteIORequest( req );
        }
        DeleteMsgPort( port );
    }
    return rc;
}
