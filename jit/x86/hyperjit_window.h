// Optional marker-scoped measurements of this emulator's single CPU thread.
struct HyperSample
{
	uintptr pc;
	unsigned used;
};

static HyperSample hyper_samples[131072];
static HyperCounts hyper_before[32768], hyper_after[32768];
static HANDLE hyper_owner, hyper_worker;
static bool hyper_sample_only, hyper_complete;
static volatile LONG hyper_cancel;
static unsigned hyper_counted;
static char hyper_warm[1024], hyper_end[1024];
static uintptr hyper_cache, hyper_gate;
static unsigned hyper_capacity;
static double hyper_seconds;

// Wait for a guest marker without blocking emulator shutdown.
static bool hyper_wait_marker( const char *path )
{
	while ( !InterlockedCompareExchange( &hyper_cancel, 0, 0 ) )
	{
		if ( GetFileAttributesA( path ) != INVALID_FILE_ATTRIBUTES )
		{
			return true;
		}
		Sleep( 1 );
	}
	return false;
}

// Snapshot only numeric fields. Never allocate, log or acquire locks while paused.
static bool hyper_capture( HyperCounts *snapshot )
{
	CONTEXT context = { };
	context.ContextFlags = CONTEXT_CONTROL;
	if ( SuspendThread( hyper_owner ) == (DWORD) -1 )
	{
		return false;
	}
	BOOL ok = GetThreadContext( hyper_owner, &context );
	if ( ok && snapshot )
	{
		for ( unsigned i = 0; i < hyper_used; ++i )
		{
			snapshot[i] = hyper_blocks[i];
		}
	}
	else if ( ok )
	{
		hyper_samples[hyper_counted++] = { (uintptr) context.Rip, hyper_used };
	}
	ResumeThread( hyper_owner );
	return ok != FALSE;
}

// Observe the timed interval only. Vary sample spacing to reduce phase locking.
static DWORD WINAPI hyper_observe( void * )
{
	LARGE_INTEGER begin, end, rate;
	if ( !QueryPerformanceFrequency( &rate ) || !hyper_wait_marker( hyper_warm ) )
	{
		return 1;
	}
	QueryPerformanceCounter( &begin );
	if ( hyper_sample_only )
	{
		unsigned seed = begin.LowPart;
		while ( GetFileAttributesA( hyper_end ) == INVALID_FILE_ATTRIBUTES )
		{
			if ( InterlockedCompareExchange( &hyper_cancel, 0, 0 ) || hyper_counted == 131072 || !hyper_capture( NULL ) )
			{
				return 1;
			}
			seed = seed * 1664525u + 1013904223u;
			Sleep( 1 + seed % 3 );
		}
	}
	else if ( !hyper_capture( hyper_before ) || !hyper_wait_marker( hyper_end ) || !hyper_capture( hyper_after ) )
	{
		return 1;
	}
	QueryPerformanceCounter( &end );
	hyper_seconds = (double) (end.QuadPart-begin.QuadPart) / rate.QuadPart;
	hyper_complete = true;
	return 0;
}

// Bind the observer to the thread compiling and executing the first block.
static void hyper_start_window( )
{
	const char *dir = getenv( "WINUAE_HYPERJIT_WINDOW" );
	if ( !dir || !*dir || strlen( dir ) + 16 >= sizeof( hyper_warm ) )
	{
		return;
	}
	sprintf( hyper_warm, "%s\\warm.done", dir );
	sprintf( hyper_end, "%s\\timed.done", dir );
	hyper_sample_only = getenv( "WINUAE_HYPERJIT_SAMPLE" ) != NULL;
	hyper_cache = (uintptr) compiled_code;
	hyper_capacity = cache_size * 1024;
	hyper_gate = (uintptr) popallspace;
	if ( DuplicateHandle( GetCurrentProcess( ), GetCurrentThread( ), GetCurrentProcess( ), &hyper_owner,
		THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, 0 ) )
	{
		hyper_worker = CreateThread( NULL, 0, hyper_observe, NULL, 0, NULL );
		if ( !hyper_worker )
		{
			CloseHandle( hyper_owner );
		}
	}
}

// Write local addresses and counts for offline analysis after the CPU stops.
static void hyper_finish_window( )
{
	InterlockedExchange( &hyper_cancel, 1 );
	if ( WaitForSingleObject( hyper_worker, 3000 ) != WAIT_OBJECT_0 )
	{
		return;
	}
	CloseHandle( hyper_worker );
	CloseHandle( hyper_owner );
	if ( !hyper_complete )
	{
		return;
	}
	char path[1050];
	sprintf( path, "%s.blocks", hyper_path );
	FILE *out = fopen( path, "w" );
	if ( !out )
	{
		return;
	}
	uae_u64 total = 0;
	fprintf( out, "id,pc,address,size,span,target1,target2,split1,split2,entries,dispatch,fallback,bank,first,stop1,stop2,guest_hex,x64_hex\n" );
	for ( unsigned i = 0; i < hyper_used; ++i )
	{
		const HyperBlock &b = hyper_blocks[i];
		const HyperCounts &a = hyper_after[i], &z = hyper_before[i];
		if ( !hyper_sample_only && a.entries == z.entries && a.dispatch == z.dispatch )
		{
			continue;
		}
		total += a.entries - z.entries;
		fprintf( out, "%u,%u,%llu,%u,%u,%u,%u,%u,%u,%llu,%llu,%llu,%llu,%llu,%llu,%llu,",
			i, b.pc, (uae_u64) b.address, b.host_size, b.stub, b.target1, b.target2, b.first_offset,
			b.second_offset, a.entries - z.entries, a.dispatch - z.dispatch, a.fallback - z.fallback,
			a.bank - z.bank, a.first - z.first, a.stop1 - z.stop1, a.stop2 - z.stop2 );
		hyper_hex( out, b.guest, b.guest_size );
		fputc( ',', out );
		if ( !hyper_sample_only )
		{
			hyper_hex( out, b.host, b.host_size < sizeof( b.host ) ? b.host_size : sizeof( b.host ) );
		}
		fputc( '\n', out );
	}
	fclose( out );
	if ( hyper_sample_only )
	{
		sprintf( path, "%s.samples", hyper_path );
		out = fopen( path, "w" );
		if ( !out )
		{
			return;
		}
		fprintf( out, "rip,used\n" );
		for ( unsigned i = 0; i < hyper_counted; ++i )
		{
			fprintf( out, "%llu,%u\n", (uae_u64) hyper_samples[i].pc, hyper_samples[i].used );
		}
		fclose( out );
	}
	out = fopen( hyper_path, "w" );
	if ( out )
	{
		fprintf( out, "pc,entries,skipped,seconds,module,cache,capacity,gate,gate_size,A0,A1,D1,PC,CCR,X,countdown\n" );
		fprintf( out, "%s,%llu,%u,%.6f,%llu,%llu,%u,%llu,%u,%llu,%llu,%llu,%llu,%llu,%llu,%llu\n",
			hyper_sample_only ? "sample" : "traffic", hyper_sample_only ? hyper_counted : total, hyper_skipped,
			hyper_seconds, (uae_u64) GetModuleHandleW( NULL ), (uae_u64) hyper_cache, hyper_capacity,
			(uae_u64) hyper_gate, (unsigned) POPALLSPACE_SIZE, (uae_u64) &regs.regs[8], (uae_u64) &regs.regs[9],
			(uae_u64) &regs.regs[1], (uae_u64) &regs.pc_p, (uae_u64) &regflags.cznv, (uae_u64) &regflags.x,
			(uae_u64) &countdown );
		fclose( out );
	}
}
