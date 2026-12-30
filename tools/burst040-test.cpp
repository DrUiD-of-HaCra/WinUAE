// Build with assertions enabled and the WinUAE include directory.
#include "burst040.h"
#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error Enable assertions for this test
#endif

// Check first-word latency, burst throughput and partial overlap.
int main( )
{
	burst040_060 bus = {};
	assert( bus.request( 0 ) == 0 );
	assert( bus.request( 1 ) == 2 );
	bus.advance( 1 );
	assert( bus.request( 1 ) == 4 );
	bus.advance( 0 );
	assert( bus.request( 1 ) == 5 );
	bus.advance( 2 );
	assert( bus.request( 1 ) == 3 );
	bus.advance( 12 );
	assert( bus.request( 2 ) == 7 );
	assert( bus.request( 0 ) == 0 );
	assert( bus.request( 2 ) == 10 );
	bus = {};
	assert( bus.request( 3 ) == 12 );
	bus = {};
	assert( bus.request( 1, true ) == 4 );
	bus.advance( 1 );
	assert( bus.request( 0, true, false ) == 0 );
	assert( bus.request( 0, true, true ) == 2 );
	assert( bus.request( 0, true, true ) == 0 );
	assert( bus.request( 1, true ) == 4 );
	bus.advance( 1 );
	assert( bus.request( 1, true ) == 6 );
	bus.advance( 3 );
	assert( bus.request( 2, true ) == 11 );
	bus.advance( 1 );
	assert( bus.request( 0, false, true ) == 0 );
	puts( "PASS Fast RAM burst overlap" );
	return 0;
}
