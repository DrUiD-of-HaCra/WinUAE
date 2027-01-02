// Build with MSVC for x64. Report CPU features visible to each logical processor.
#include <windows.h>
#include <intrin.h>
#include <stdio.h>

// Pin this thread before reading per-core CPUID, then restore its original affinity.
int main( )
{
	DWORD_PTR allowed, system;
	if ( !GetProcessAffinityMask( GetCurrentProcess( ), &allowed, &system ) )
	{
		return 1;
	}
	puts( "logical,core_type,xcr0,avx,avx2,avx512f,movbe" );
	for ( unsigned i = 0; i < 64; ++i )
	{
		const DWORD_PTR bit = 1ull << i;
		if ( !(allowed & bit) )
		{
			continue;
		}
		HANDLE thread = GetCurrentThread( );
		DWORD_PTR original = SetThreadAffinityMask( thread, bit );
		if ( !original )
		{
			return 2;
		}
		int cpu[4];
		__cpuid( cpu, 0 );
		const int highest = cpu[0];
		__cpuid( cpu, 1 );
		const unsigned ecx = cpu[2];
		const unsigned long long xcr = (ecx & (1u << 27)) ? _xgetbv( 0 ) : 0;
		const bool avx = (ecx & (1u << 28)) && (xcr & 6) == 6;
		__cpuidex( cpu, 7, 0 );
		const unsigned ebx = highest >= 7 ? cpu[1] : 0;
		__cpuidex( cpu, 0x1a, 0 );
		const unsigned type = highest >= 0x1a ? (unsigned) cpu[0] >> 24 : 0;
		printf( "%u,%02x,%llx,%d,%d,%d,%d\n", i, type, xcr, avx,
			avx && (ebx & 32), avx && (ebx & 65536) && (xcr & 0xe6) == 0xe6, !!(ecx & (1u << 22)) );
		if ( !SetThreadAffinityMask( thread, original ) )
		{
			return 3;
		}
	}
	return 0;
}
