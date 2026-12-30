// Build with readcpu.cpp and cpudefs.cpp using the gencpu include paths.
#include "sysconfig.h"
#include "sysdeps.h"
#include "issue060.h"
#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error Enable assertions for this test
#endif

// Check the actual decoded register masks for a sequence of two opwords.
static bool can_dispatch( uae_u16 first, uae_u16 second, uae_u16 ext = 0 )
{
	const issue060 a = issue060::decode( table68k[first] );
	const issue060 b = issue060::decode( table68k[second] );
	return (!b.indexed || !(ext & 0x100)) && a.pairs_with( b, b.indexed ? 1u << (ext >> 12) : 0 );
}

// Cover dependencies, forwarding, memory ports and primary-only instructions.
int main( )
{
	init_table68k( );
	int count = 0;
	for ( int i = 0; i < 65536; ++i )
	{
		if ( table68k[i].mnemo == i_ILLG )
		{
			continue;
		}
		const issue060 info = issue060::decode( table68k[i] );
		if ( info.eligible )
		{
			++count;
			assert( !info.store_long || info.memory );
			assert( !info.move_bypass || info.execute_result );
		}
	}
	assert( count > 0 );

	// Independent ADDQ.L instructions can share a cycle.
	assert( can_dispatch( 0x5280, 0x5281 ) );
	assert( !can_dispatch( 0x5280, 0x5280 ) );
	assert( !can_dispatch( 0x5280, 0xd280 ) ); // ADD.L D0,D1
	assert( !can_dispatch( 0x5280, 0x4a80 ) ); // TST.L D0
	assert( can_dispatch( 0x4a80, 0x5280 ) ); // Read before write
	assert( can_dispatch( 0x5280, 0xe389 ) ); // LSL.L #1,D1
	assert( !can_dispatch( 0x5280, 0xe1a9 ) ); // LSL.L D0,D1
	assert( !can_dispatch( 0x5280, 0x4841 ) ); // SWAP
	assert( !can_dispatch( 0x4841, 0x5280 ) );
	assert( !can_dispatch( 0x5280, 0xe391 ) ); // ROXL
	assert( !can_dispatch( 0x5280, 0x4e71 ) ); // NOP
	assert( !can_dispatch( 0x5280, 0x6602 ) ); // BNE
	assert( !can_dispatch( 0x5280, 0x48e7 ) ); // MOVEM
	assert( can_dispatch( 0x2002, 0xd280 ) ); // MOVE.L D2,D0 bypass
	assert( !can_dispatch( 0x3002, 0xd280 ) ); // MOVE.W D2,D0
	assert( can_dispatch( 0x2010, 0xd280 ) ); // MOVE.L (A0),D0 bypass
	assert( can_dispatch( 0x5280, 0x2080 ) ); // Long ALU result to store
	assert( !can_dispatch( 0x5240, 0x2080 ) ); // Word result to long store
	assert( !can_dispatch( 0x5280, 0x3080 ) ); // Long result to word store
	assert( !can_dispatch( 0x2010, 0x2211 ) ); // Two loads
	assert( !can_dispatch( 0x2010, 0x2081 ) ); // Load and store
	assert( can_dispatch( 0x2010, 0x5281 ) );
	assert( !can_dispatch( 0x2041, 0x2010 ) ); // MOVEA.L D1,A0 followed by (A0)
	assert( !can_dispatch( 0x41e9, 0x2010 ) ); // LEA (d16,A1),A0 followed by (A0)
	assert( can_dispatch( 0x41e9, 0x2011 ) );
	assert( !can_dispatch( 0x2018, 0x43e8 ) ); // (A0)+ then LEA (d16,A0),A1
	assert( !can_dispatch( 0x5280, 0x223a ) ); // PC-relative
	assert( !can_dispatch( 0x5280, 0x2230 ) ); // Indexed
	assert( !can_dispatch( 0x5280, 0x2290 ) ); // Memory-to-memory
	assert( can_dispatch( 0x5280, 0x2230, 0x3804 ) ); // D3 index
	assert( !can_dispatch( 0x5280, 0x2230, 0x0804 ) ); // D0 index
	assert( !can_dispatch( 0x5280, 0x2230, 0x3910 ) ); // Full format
	assert( !can_dispatch( 0x2040, 0x2230, 0x3804 ) ); // A0 base
	assert( !can_dispatch( 0x2011, 0x2230, 0x3804 ) ); // Two reads
	assert( can_dispatch( 0x223a, 0x5280 ) ); // PC-relative primary
	assert( !can_dispatch( 0x5280, 0x223b, 0x3804 ) ); // PC-relative secondary
	exit_table68k( );
	printf( "PASS issue060, %d eligible opcodes\n", count );
	return 0;
}
