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
	int arithmetic_count = 0;
	for ( int i = 0; i < 65536; ++i )
	{
		const instr &op = table68k[i];
		// Check the address modes shared by both sizes of address operations.
		const bool addr = op.mnemo == i_ADDA || op.mnemo == i_SUBA;
		const bool cmp = op.mnemo == i_CMP || op.mnemo == i_CMPA;
		const bool quick = (i >> 12) == 5 && (i & 0xc0) != 0xc0;
		const amodes mode = quick ? op.dmode : op.smode;
		if ( (addr || cmp || quick) && (mode == Ad8r || mode == PC8r) )
		{
			pipeline040 check = {};
			const bool pc = mode == PC8r;
			const bool long_address = addr && !quick;
			assert( check.issue( i, 0x3004, 0 ) == (pc ? 4 + long_address : (long_address ? 4 : 2)) );
			check = {};
			assert( check.issue( i, 0x3910, 0 ) == 5 + long_address + quick + pc );
			check = {};
			assert( check.issue( i, 0x3911, 0 ) == 8 + long_address + quick + pc );
			check = {};
			assert( check.issue( i, 0x39a0, 0 ) == 6 + long_address + quick );
			check = {};
			assert( check.issue( i, 0x3914, 0 ) == 0 );
		}
		const bool binary = op.mnemo == i_ADD || op.mnemo == i_SUB || op.mnemo == i_AND ||
			op.mnemo == i_OR || op.mnemo == i_EOR;
		const bool source = op.smode == Ad8r || op.smode == PC8r || op.smode == PC16;
		const bool arithmetic = (binary && ((source && op.dmode == Dreg) ||
			(op.smode == Dreg && op.dmode == Ad8r))) || (op.mnemo == i_TST && source);
		assert( pipeline040::alu_address( i ) == arithmetic );
		if ( arithmetic )
		{
			++arithmetic_count;
			pipeline040 alu = {};
			const bool pc = op.smode == PC8r;
			const bool displacement = op.smode == PC16;
			assert( alu.issue( i, 0x3804, 0 ) == (pc ? 4 : 2) );
			assert( alu.issue( i, 0x3910, 0 ) == (displacement ? 2 : 5 + pc) );
			assert( alu.issue( i, 0x3920, 0 ) == (displacement ? 2 : 6 + pc) );
			assert( alu.issue( i, 0x39a0, 0 ) == (displacement ? 2 : 6) );
			assert( alu.issue( i, 0x3911, 0 ) == (displacement ? 2 : 9 + pc) );
			assert( alu.issue( i, 0x3912, 0 ) == (displacement ? 2 : 11 + pc) );
			assert( alu.issue( i, 0x3915, 0 ) == (displacement ? 2 : 10 + pc) );
			assert( alu.issue( i, 0x3917, 0 ) == (displacement ? 2 : 12 + pc) );
			assert( alu.issue( i, 0x3914, 0 ) == (displacement ? 2 : 0) );
			alu.issue( 0xc300, 0, 0 );
			assert( alu.issue( i, 0x3004, 0 ) == (displacement ? 0 : (pc ? 3 : 2)) );
		}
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
	pipeline040 control = {};
	assert( control.issue( 0xd1c0, 0, 0 ) == 1 ); // ADDA.L D0,A0
	assert( control.issue( 0xd1c8, 0, 0 ) == 0 ); // ADDA.L A0,A0
	assert( control.issue( 0x91c8, 0, 0 ) == 1 ); // SUBA.L A0,A0
	assert( control.issue( 0x91c0, 0, 0 ) == 0 ); // SUBA.L D0,A0
	assert( control.issue( 0xb1e8, 0, 0 ) == 1 ); // CMPA.L (d16,A0),A0
	assert( control.issue( 0x52a8, 0, 0 ) == 1 ); // ADDQ.L #1,(d16,A0)
	assert( control.issue( 0x5398, 0, 0 ) == 1 ); // SUBQ.L #1,(A0)+
	assert( control.issue( 0x51c8, 0, 0 ) == 0 ); // DBRA
	assert( control.issue( 0x51f0, 0, 0 ) == 0 ); // SF
	assert( control.issue( 0xb108, 0, 0 ) == 0 ); // CMPM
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
	printf( "PASS %d arithmetic encodings\n", arithmetic_count );
	exit_table68k( );
	printf( "PASS 040/060 indexed MOVE, 040 pipeline, %d loads and %d stores\n", loads, stores );
	return 0;
}
