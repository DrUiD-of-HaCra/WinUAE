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

// Check every encoding against WinUAE's decoder, including both indexed operands.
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
		if ( op.mnemo == i_MOVE )
		{
			const bool pc = op.smode == PC8r;
			const bool dual = (op.smode == Ad8r || pc) && op.dmode == Ad8r;
			const int expected = dual ? 7 + pc : (pc && op.dmode == Dreg ? 4 : (load || store ? 2 : 0));
			pipeline040 pipe = {};
			assert( pipe.issue( i, 0, 0 ) == expected );
			assert( pipe.issue( i, 0xfeff, 0xfeff ) == expected );
			assert( pipe.issue( i, 0xffff, 0xffff ) == 0 );
			if ( load || store )
			{
				assert( pipe.issue( i, 0x0110, 0 ) == 5 );
				assert( pipe.issue( i, 0x0120, 0 ) == 6 );
				assert( pipe.issue( i, 0x0130, 0 ) == 6 );
				assert( pipe.issue( i, 0x0111, 0 ) == 9 );
				assert( pipe.issue( i, 0x0115, 0 ) == 10 );
				assert( pipe.issue( i, 0x0117, 0 ) == 11 );
			}
		}
	}
	assert( loads == 192 && stores == 192 );
	pipeline040 pipe = {};
	assert( pipe.issue( 0xc100, 0, 0 ) == 2 );
	assert( pipe.issue( 0x43fa, 0, 0 ) == 1 );
	assert( pipe.issue( 0x43fa, 0, 0 ) == 3 );
	assert( pipe.issue( 0x8100, 0, 0 ) == 2 );
	assert( pipe.issue( 0x2030, 0x2920, 0 ) == 5 );
	assert( pipe.issue( 0x4880, 0, 0 ) == 1 );
	assert( pipe.issue( 0x2030, 0x2800, 0 ) == 2 );
	assert( pipe.issue( 0x203b, 0x29a0, 0 ) == 6 );
	assert( pipe.issue( 0x203b, 0x2920, 0 ) == 7 );
	assert( pipe.issue( 0x21b0, 0x2911, 0x2916 ) == 20 );
	assert( pipe.issue( 0x21b0, 0x2917, 0x2917 ) == 22 );
	assert( pipe.issue( 0x21b0, 0x2911, 0x2914 ) == 0 );
	assert( pipe.issue( 0x21b0, 0x2900, 0x2910 ) == 0 );
	assert( indexed_ea::move060( 0x2030, 0x2800, 0 ) == 0 );
	assert( indexed_ea::move060( 0x2030, 0x2910, 0 ) == 1 );
	assert( indexed_ea::move060( 0x2184, 0x2915, 0 ) == 3 );
	assert( indexed_ea::move060( 0x21b0, 0x2911, 0x2916 ) == 7 );
	assert( indexed_ea::move060( 0x21b0, 0x2910, 0x2800 ) == 2 );
	// Texture fetch to a postincrement framebuffer, and its register controls.
	assert( indexed_ea::move060( 0x1af0, 0x3000, 0 ) == 1 );
	assert( indexed_ea::move060( 0x1af0, 0x3120, 0 ) == 2 );
	assert( indexed_ea::move060( 0x1ad0, 0, 0 ) == 1 );
	assert( indexed_ea::move060( 0x1ac0, 0x3120, 0 ) == 0 );
	assert( indexed_ea::move060( 0x1afc, 0x3120, 0 ) == 0 );
	assert( indexed_ea::move060( 0x113c, 0, 0 ) == 1 );
	exit_table68k( );
	printf( "PASS 040/060 indexed MOVE, 040 pipeline, %d loads and %d stores\n", loads, stores );
	return 0;
}
