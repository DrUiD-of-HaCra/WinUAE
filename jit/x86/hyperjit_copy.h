// Private x64 benchmark. A selector is read only at canonical entries.
// 0 and 1 choose the legacy body. 2 chooses the guarded self-edge.
static volatile LONG copy_choice;
static uae_u32 copy_visits, copy_expiries, copy_fallbacks;

// Record the requested path before a synchronous guest file open returns.
void hyperjit_copy_marker( const TCHAR *name )
{
	const char *schedule = getenv( "WINUAE_HYPERJIT_COPY" );
	if ( !schedule || strlen( schedule ) != 8 || _tcslen( name ) != 8 ||
		_tcsncmp( name, _T( "hjit" ), 4 ) || _tcscmp( name + 5, _T( ".go" ) ) )
	{
		return;
	}
	int i = name[4] - '0';
	if ( i < 0 || i > 7 || schedule[i] < '0' || schedule[i] > '2' )
	{
		return;
	}
	InterlockedExchange( &copy_choice, schedule[i] - '0' );
	write_log( _T( "HJ21 batch=%d path=%d\n" ), i, (int) copy_choice );
}

// Reserve the displacement of a forward conditional branch in the local body.
static uae_u32 *copy_branch( int cc )
{
	raw_jcc_l_oponly( cc );
	uae_u32 *field = (uae_u32 *) get_target( );
	skip_long( );
	return field;
}

// Materialise the only two guest registers held across the local branch.
static void copy_sync_pointers( )
{
	raw_mov_l_mr( (uintptr) &regs.regs[8], ECX_INDEX );
	raw_mov_l_mr( (uintptr) &regs.regs[9], EDX_INDEX );
}

// End a validation run with proof of entry, countdown returns and range rejections.
static void copy_report( )
{
	fprintf( stderr, "HJ21 verified=%u expired=%u rejected=%u\n", copy_visits, copy_expiries, copy_fallbacks );
}

// Emit only for the exact terminal-tier copy loop in the private Z3 configuration.
static uintptr copy_prefix( cpu_history *history, int length, int cycles, blockinfo *bi )
{
	static const char *schedule = getenv( "WINUAE_HYPERJIT_COPY" );
	if ( !schedule || strlen( schedule ) != 8 || length != 3 || bi->count >= 0 || optlev <= 1 ||
		currprefs.cpu_model != 68060 || currprefs.mmu_model || currprefs.cpu_thread ||
		currprefs.cpu_compatible || currprefs.cpu_data_cache ||
		currprefs.cpu_cycle_exact || currprefs.cpu_memory_cycle_exact || currprefs.address_space_24 ||
		currprefs.m68k_speed >= 0 || !canbang || distrust_byte( ) || jit_use_memory_helpers( ) ||
		cycles <= 0 || cycles > 32767 || !natmem_offset )
	{
		return 0;
	}
	const uae_u16 *pc = history[0].location;
	static const uae_u8 bytes[] = { 0x12, 0x19, 0x10, 0xc1, 0x66, 0xfa };
	if ( history[1].location != pc + 1 || history[2].location != pc + 2 ||
		history[0].specmem || history[1].specmem || history[2].specmem || memcmp( pc, bytes, sizeof( bytes ) ) )
	{
		return 0;
	}

	static const bool verify = getenv( "WINUAE_HYPERJIT_VERIFY" ) != NULL;
	LARGE_INTEGER cold_start;
	if ( verify )
	{
		QueryPerformanceCounter( &cold_start );
	}
	const addrbank &ram = z3fastmem_bank[0];
	const uae_u32 start = ram.start;
	const uae_u32 end = start + ram.allocated_size;
	if ( start != 0x40000000 || ram.allocated_size != 0x08000000 ||
		(uintptr) ram.baseaddr != (uintptr) natmem_offset + start ||
		ram.jit_read_flag || ram.jit_write_flag || ram.sub_banks || ram.protectmode )
	{
		return 0;
	}
	for ( uae_u32 page = start; page < end; page += 65536 )
	{
		if ( &get_mem_bank( page ) != &ram )
		{
			return 0;
		}
	}

	static bool registered;
	if ( verify && !registered )
	{
		registered = atexit( copy_report ) == 0;
	}
	const uintptr begin = (uintptr) get_target( );
	raw_cmp_l_mi( (uintptr) &copy_choice, 2 );
	uae_u32 *legacy = copy_branch( NATIVE_CC_NE );

	// One countdown slice copies at most 65536 bytes, including the final debit.
	raw_mov_l_rm( ECX_INDEX, (uintptr) &regs.regs[8] );
	raw_mov_l_rm( EDX_INDEX, (uintptr) &regs.regs[9] );
	uae_u32 *reject[5];
	raw_cmp_l_mi( (uintptr) &countdown, cycles * 65536 );
	reject[0] = copy_branch( NATIVE_CC_CC );
	raw_cmp_l_ri( ECX_INDEX, start );
	reject[1] = copy_branch( NATIVE_CC_CS );
	raw_cmp_l_ri( EDX_INDEX, start );
	reject[2] = copy_branch( NATIVE_CC_CS );
	raw_cmp_l_ri( ECX_INDEX, end - 65536 );
	reject[3] = copy_branch( NATIVE_CC_HI );
	raw_cmp_l_ri( EDX_INDEX, end - 65536 );
	reject[4] = copy_branch( NATIVE_CC_HI );
	if ( verify )
	{
		raw_sub_l_mi( (uintptr) &copy_visits, -1 );
	}

	const uintptr loop = (uintptr) get_target( );
	MOVZBLmr( 0, R_MEMSTART, EDX_INDEX, 1, EAX_INDEX );
	raw_test_b_rr( EAX_INDEX, EAX_INDEX );
	uae_u32 *zero = copy_branch( NATIVE_CC_EQ );
	raw_mov_l_rm( EBX_INDEX, (uintptr) &regs.regs[1] );
	raw_and_l_ri( EBX_INDEX, 0xffffff00 );
	raw_or_l( EBX_INDEX, EAX_INDEX );
	raw_mov_b_bRr( ECX_INDEX, EBX_INDEX, 0 );
	raw_test_b_rr( EBX_INDEX, EBX_INDEX );
	raw_lea_l_brr( ECX_INDEX, ECX_INDEX, 1 );
	raw_lea_l_brr( EDX_INDEX, EDX_INDEX, 1 );
	raw_lahf( EAX_INDEX );
	raw_setcc_m( (uintptr) &regflags.cznv, 0 );
	raw_mov_b_mr( (uintptr) &regflags.cznv + 1, AH_INDEX );
	raw_mov_l_mr( (uintptr) &regs.regs[1], EBX_INDEX );
	raw_sub_l_mi( (uintptr) &countdown, cycles );
	raw_jcc_l_oponly( NATIVE_CC_PL );
	// emit_jmp_target subtracts the next IP modulo 2^32 for a local rel32.
	emit_jmp_target( (uae_u32) loop );

	// Resume through the scheduler after exactly the normal per-iteration debit.
	if ( verify )
	{
		raw_sub_l_mi( (uintptr) &copy_expiries, -1 );
	}
	copy_sync_pointers( );
	raw_mov_q_mi( (uintptr) &regs.pc_p, (uintptr) pc );
	compemu_raw_jmp( JITPTR popall_do_nothing );

	for ( int i = 0; i < 5; ++i )
	{
		write_jmp_target( reject[i], (cpuop_func *) get_target( ) );
	}
	if ( verify )
	{
		raw_sub_l_mi( (uintptr) &copy_fallbacks, -1 );
	}
	// The zero probe is side-effect free in ordinary RAM. Let the original
	// translation retire the terminating byte and use its linked successor.
	write_jmp_target( zero, (cpuop_func *) get_target( ) );
	copy_sync_pointers( );
	align_target( align_loops );
	write_jmp_target( legacy, (cpuop_func *) get_target( ) );
	if ( verify )
	{
		LARGE_INTEGER cold_end, frequency;
		QueryPerformanceCounter( &cold_end );
		QueryPerformanceFrequency( &frequency );
		write_log( _T( "HJ21 cold_ticks=%lld frequency=%lld\n" ),
			cold_end.QuadPart - cold_start.QuadPart, frequency.QuadPart );
	}
	write_log( _T( "HJ21 copy prefix=%u cycles=%d\n" ), (unsigned) ((uintptr) get_target( ) - begin), cycles );
	return (uintptr) get_target( );
}
