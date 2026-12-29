// Build with readcpu.cpp and cpudefs.cpp using the gencpu include paths.
#include "sysconfig.h"
#include "sysdeps.h"
#include "changeuse060.h"
#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error Enable assertions for this test
#endif

// Resolve operands using the real WinUAE decoder.
static changeuse060 decode( uae_u16 opcode, uae_u16 index = 0, uae_u16 multiply = 0 )
{
	changeuse060 op = changeuse060::decode( table68k[opcode] );
	assert( op.known );
	op.resolve( { index, multiply } );
	return op;
}

// Measure the wait for a single dependent address.
static int delay( changeuse060 producer, changeuse060 consumer )
{
	scoreboard060 history = {};
	assert( history.issue( producer, false ) == 0 );
	return history.issue( consumer, false );
}

// Check the opcode table, extension word fields and issue clock accounting.
int main( )
{
	init_table68k( );
	int count = 0;
	for ( int i = 0; i < 65536; ++i )
	{
		const changeuse060 op = changeuse060::decode( table68k[i] );
		if ( op.known )
		{
			++count;
			assert( !(op.delayed & ~op.written) );
			assert( !(op.pointer & ~op.delayed) );
		}
	}
	const changeuse060 base = decode( 0x2010 );
	const changeuse060 assign = decode( 0x2041 );
	const changeuse060 load = decode( 0x2050 );
	const changeuse060 add = decode( 0x5280 );
	const changeuse060 fast = decode( 0x2030, 0x0c00 );
	const changeuse060 slow = decode( 0x2030, 0x0a00 );
	const changeuse060 nop = decode( 0x4e71 );
	assert( delay( assign, base ) == 2 );
	assert( delay( assign, decode( 0x2081 ) ) == 2 );
	assert( delay( assign, decode( 0x2028 ) ) == 2 );
	assert( delay( load, base ) == 1 );
	assert( delay( decode( 0x3050 ), base ) == 2 );
	assert( delay( decode( 0x207c ), base ) == 0 );
	assert( delay( decode( 0x41e9 ), base ) == 0 );
	assert( delay( decode( 0x2018 ), base ) == 0 );
	assert( delay( decode( 0x2020 ), base ) == 0 );
	assert( delay( decode( 0x2058 ), base ) == 1 );
	assert( delay( decode( 0x203c ), fast ) == 0 );
	assert( delay( decode( 0x7000 ), fast ) == 0 );
	assert( delay( decode( 0x7000 ), slow ) == 3 );
	assert( delay( decode( 0x4280 ), fast ) == 0 );
	assert( delay( decode( 0x4240 ), fast ) == 2 );
	assert( delay( decode( 0x4c3c, 0, 0x0800 ), fast ) == 2 );
	assert( delay( decode( 0x4c3c, 0, 0x1800 ), fast ) == 0 );
	assert( delay( add, decode( 0x203b, 0x0800 ) ) == 2 );
	assert( delay( assign, decode( 0x203b, 0x8800 ) ) == 2 );
	assert( delay( load, decode( 0x203b, 0x8800 ) ) == 2 );
	assert( delay( decode( 0x2018 ), decode( 0x203b, 0x8a00 ) ) == 3 );
	assert( delay( assign, decode( 0x2030, 0x0990 ) ) == 0 );
	assert( delay( add, decode( 0x2030, 0x0950 ) ) == 0 );
	assert( delay( add, decode( 0x2030, 0x08c0 ) ) == 2 );
	assert( delay( assign, decode( 0x2030, 0x08c0 ) ) == 2 );
	for ( int scale = 0; scale < 4; ++scale )
	{
		assert( delay( add, decode( 0x2030, scale << 9 ) ) == 3 );
		assert( delay( add, decode( 0x2030, 0x800 | (scale << 9) ) ) == 2 + (scale & 1) );
	}
	scoreboard060 h = {};
	h.issue( assign, false );
	h.issue( add, true );
	assert( h.wait_clocks( slow ) == 3 );
	assert( h.wait_clocks( fast ) == 2 );
	h.issue( nop, false );
	assert( h.wait_clocks( base ) == 1 );
	h.issue( nop, false );
	assert( !h.can_pair( base ) );
	assert( h.wait_clocks( base ) == 0 );
	assert( h.wait_clocks( slow ) == 1 );
	h.issue( nop, false );
	assert( h.can_pair( base ) );
	assert( h.wait_clocks( slow ) == 0 );
	h.issue( add, false );
	h.issue( decode( 0x7000 ), false );
	assert( h.wait_clocks( fast ) == 0 );
	assert( h.wait_clocks( slow ) == 3 );
	h.issue( assign, false );
	assert( h.issue( base, false ) == 2 );
	assert( h.wait_clocks( base ) == 0 );
	exit_table68k( );
	printf( "PASS change/use, %d decoded opcodes\n", count );
	return 0;
}
