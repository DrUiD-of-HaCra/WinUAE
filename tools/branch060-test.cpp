// Standalone C++11 tests for the 68060 CE predictor. Build with assertions enabled.
#include "../include/branch060.h"
#include <assert.h>
#include <stdio.h>
#include <initializer_list>

#ifdef NDEBUG
#error Enable assertions for this test
#endif

using kind = branch060_kind;

// Exercise all five history values, including both saturation limits.
static void check_history( )
{
	branch060_cache cache;
	const bool outcomes[] = { true, true, true, false, false, false, false, false, true, true, true, true };
	const int expected[] = { 7, 0, 0, 7, 7, 1, 1, 1, 7, 7, 7, 0 };
	for ( unsigned int i = 0; i < sizeof( outcomes ) / sizeof( outcomes[0] ); ++i )
	{
		assert( cache.clocks( kind::bcc, 0, 8, outcomes[i], false, true ) == expected[i] );
	}
}

// Check cold, correct and incorrect costs in table 10-17.
static void check_costs( )
{
	branch060_cache cache;
	assert( cache.clocks( kind::bcc, 4, -8, false, false, true ) == 7 );
	assert( cache.clocks( kind::bcc, 4, -8, false, false, true ) == 1 );
	assert( cache.clocks( kind::bcc, 8, -8, true, false, true ) == 3 );
	assert( cache.clocks( kind::bcc, 8, -8, true, false, true ) == 0 );
	assert( cache.clocks( kind::bra, 8, -8, true, false, true ) == 3 );
	assert( cache.clocks( kind::bra, 8, -8, true, false, true ) == 0 );
	assert( cache.clocks( kind::bra, 8, 8, true, false, true ) == 3 );
	for ( auto op : { kind::dbra, kind::dbcc } )
	{
		const int hit = op == kind::dbra ? 1 : 2;
		const int miss = op == kind::dbra ? 7 : 8;
		cache.clear( );
		assert( cache.clocks( op, 0, 2, false, false, true ) == miss );
		assert( cache.clocks( op, 0, 2, false, false, true ) == hit );
		assert( cache.clocks( op, 0, 2, true, false, true ) == miss );
		assert( cache.clocks( op, 0, 2, true, false, true ) == miss );
		assert( cache.clocks( op, 0, 2, true, false, true ) == 3 );
		assert( cache.clocks( op, 0, 2, true, false, true ) == hit );
		assert( cache.clocks( op, 0, 2, false, false, true ) == miss );
	}
}

// Verify mode separation, EBC bypass without training and both clear commands.
static void check_control( )
{
	branch060_cache cache;
	assert( cache.clocks( kind::bcc, 0, 8, true, false, false ) == 7 );
	assert( cache.clocks( kind::bcc, 0, 8, true, false, true ) == 7 );
	assert( cache.clocks( kind::bcc, 0, 8, true, true, true ) == 7 );
	assert( cache.clocks( kind::bcc, 0, 8, false, false, false ) == 1 );
	assert( cache.clocks( kind::bcc, 0, 8, true, false, true ) == 0 );
	cache.clear( true );
	assert( cache.clocks( kind::bcc, 0, 8, true, false, true ) == 7 );
	assert( cache.clocks( kind::bcc, 0, 8, true, true, true ) == 0 );
	cache.clear( );
	assert( cache.clocks( kind::bcc, 0, 8, true, false, true ) == 7 );
	assert( cache.clocks( kind::bcc, 0, 8, true, true, true ) == 7 );
}

// Fill all sets, then force a fifth virtual PC into just one set.
static void check_capacity( )
{
	branch060_cache cache;
	for ( unsigned int pc = 0; pc < 512; pc += 2 )
	{
		assert( cache.clocks( kind::bra, pc, 4, true, false, true ) == 3 );
	}
	for ( unsigned int pc = 0; pc < 512; pc += 2 )
	{
		assert( cache.clocks( kind::bra, pc, 4, true, false, true ) == 0 );
	}
	assert( cache.clocks( kind::bra, 512, 4, true, false, true ) == 3 );
	assert( cache.clocks( kind::bra, 128, 4, true, false, true ) == 0 );
	assert( cache.clocks( kind::bra, 2, 4, true, false, true ) == 0 );
	assert( cache.clocks( kind::bra, 0, 4, true, false, true ) == 3 );
}

// Run the timing model independently of the emulator.
int main( )
{
	check_history( );
	check_costs( );
	check_control( );
	check_capacity( );
	puts( "PASS branch060 history, costs, controls and replacement" );
	return 0;
}
