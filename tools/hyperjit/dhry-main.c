/* Link with two separately compiled DruidFire 1.3.0 Dhrystone objects. */
#include <stdio.h>
#ifdef _WIN32
#include <windows.h>
#define ITERATIONS 80000000
#else
#include <exec/types.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/timer.h>
struct Device *TimerBase;
#define ITERATIONS 8000000
#endif

// Run the external workload with its final-state checks.
extern int dhry_run( int runs, double *elapsed );

// Read the clock of the machine running this executable.
double bench_now( void )
{
#ifdef _WIN32
    LARGE_INTEGER ticks, hz;
    QueryPerformanceFrequency( &hz );
    QueryPerformanceCounter( &ticks );
    return (double) ticks.QuadPart / hz.QuadPart;
#else
    struct EClockVal ticks;
    ULONG hz = ReadEClock( &ticks );
    return (ticks.ev_hi * 4294967296.0 + ticks.ev_lo) / hz;
#endif
}

// Notify the host after warmup and after the last validated sample.
static int mark( const char *path )
{
    FILE *f = fopen( path, "w" );
    return f && fclose( f ) == 0;
}

// Measure seven validated intervals without doing file I/O in the timed loop.
static int measure( void )
{
    double elapsed[7], warm;
    int i;
#ifdef HYPERJIT_PAIRS
    char marker[] = "hjit0.go";
    if ( !mark( marker ) )
    {
        return 6;
    }
#endif
    if ( !dhry_run( ITERATIONS / 10, &warm ) || !mark( "warm.done" ) )
    {
        return 2;
    }
    for ( i = 0; i < 7; ++i )
    {
#ifdef HYPERJIT_PAIRS
        marker[4] = '1' + i;
        if ( !mark( marker ) )
        {
            return 7;
        }
#endif
        if ( !dhry_run( ITERATIONS, &elapsed[i] ) || elapsed[i] <= 0 )
        {
            return 3;
        }
    }
    if ( !mark( "timed.done" ) )
    {
        return 4;
    }
    printf( "run,iterations,seconds,dmips\n" );
    for ( i = 0; i < 7; ++i )
    {
        unsigned long us = (unsigned long) (elapsed[i] * 1000000.0 + 0.5);
        unsigned long score = (unsigned long) (ITERATIONS / elapsed[i] * 100.0 / 1757.0 + 0.5);
        printf( "%d,%d,%lu.%06lu,%lu.%02lu\n", i + 1, ITERATIONS,
            us / 1000000, us % 1000000, score / 100, score % 100 );
    }
    return 0;
}

// Open timer.device only on AmigaOS and release it after validation.
int main( void )
{
#ifdef _WIN32
    return measure( );
#else
    struct MsgPort *port = CreateMsgPort( );
    int rc = 1;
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
#endif
}
