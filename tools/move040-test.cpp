// Build with readcpu.cpp and cpudefs.cpp using the gencpu include paths.
#include "sysconfig.h"
#include "sysdeps.h"
#include "readcpu.h"
#include "move040.h"
#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error Enable assertions for this test
#endif

// Check every encoding against WinUAE's decoder, including full-format exclusions.
int main( )
{
	init_table68k( );
	int loads = 0;
	int stores = 0;
	for ( int i = 0; i < 65536; ++i )
	{
		const instr &op = table68k[i];
		const bool load = op.mnemo == i_MOVE && op.smode == Ad8r && op.dmode == Dreg;
		const bool store = op.mnemo == i_MOVE && op.smode == Dreg && op.dmode == Ad8r;
		loads += load;
		stores += store;
		assert( move040_extra_clocks( i, 0 ) == (load || store ? 2 : 0) );
		assert( move040_extra_clocks( i, 0xfeff ) == (load || store ? 2 : 0) );
		assert( move040_extra_clocks( i, 0x0110 ) == 0 );
		assert( move040_extra_clocks( i, 0xffff ) == 0 );
	}
	assert( loads == 192 && stores == 192 );
	exit_table68k( );
	printf( "PASS 68040 brief indexed MOVE, %d loads and %d stores\n", loads, stores );
	return 0;
}
