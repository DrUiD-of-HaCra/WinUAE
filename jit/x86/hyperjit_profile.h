// Optional x64 analysis build. One emulation thread owns all records.
// Each translation keeps its own counters even after a hard cache flush.
struct HyperCounts
{
	uae_u64 entries, dispatch, fallback, bank;
	uae_u64 first, stop1, stop2;
};

struct HyperBlock : HyperCounts
{
	uae_u32 pc, instructions, host_size, guest_size;
	uae_u32 target1, target2, stub, first_offset, second_offset;
	uintptr address;
	uae_u8 guest[128], host[768];
};

static HyperBlock hyper_blocks[32768];
static unsigned hyper_used, hyper_skipped;
static HyperBlock *hyper_current;
static char hyper_path[1024];

// Write a bounded byte snapshot as hexadecimal CSV data.
static void hyper_hex( FILE *out, const uae_u8 *data, size_t count )
{
	for ( size_t i = 0; i < count; ++i )
	{
		fprintf( out, "%02x", data[i] );
	}
}

#if defined(_WIN64)
#include "hyperjit_window.h"
#endif

// Select the 32 hottest translations without moving counters referenced by JIT code.
static void hyper_report( )
{
#if defined(_WIN64)
	if ( hyper_worker )
	{
		hyper_finish_window( );
		return;
	}
#endif
	FILE *out = fopen( hyper_path, "w" );
	if ( !out )
	{
		return;
	}
	HyperBlock total = { };
	HyperBlock *top[32] = { };
	for ( unsigned i = 0; i < hyper_used; ++i )
	{
		HyperBlock *b = hyper_blocks + i;
		total.entries += b->entries;
		total.dispatch += b->dispatch;
		total.fallback += b->fallback;
		total.bank += b->bank;
		if ( !b->entries )
		{
			continue;
		}
		for ( unsigned k = 0; k < 32; ++k )
		{
			if ( !top[k] || b->entries > top[k]->entries )
			{
				HyperBlock *old = top[k];
				top[k] = b;
				b = old;
				if ( !b )
				{
					break;
				}
			}
		}
	}
	fprintf( out, "pc,entries,dispatch,direct,fallback,bank,insns,x64_size,translations,skipped,guest_hex,x64_hex\n" );
	fprintf( out, "total,%llu,%llu,%llu,%llu,%llu,,,%u,%u,,\n", total.entries, total.dispatch,
		total.entries - total.dispatch, total.fallback, total.bank, hyper_used, hyper_skipped );
	for ( unsigned k = 0; k < 32 && top[k]; ++k )
	{
		HyperBlock *b = top[k];
		fprintf( out, "%08x,%llu,%llu,%llu,%llu,%llu,%u,%u,,,", b->pc, b->entries,
			b->dispatch, b->entries - b->dispatch, b->fallback, b->bank, b->instructions, b->host_size );
		hyper_hex( out, b->guest, b->guest_size );
		fputc( ',', out );
		hyper_hex( out, b->host, b->host_size < sizeof( b->host ) ? b->host_size : sizeof( b->host ) );
		fputc( '\n', out );
	}
	fclose( out );
}

// Count on the single CPU thread. MOV and LEA leave the live host flags intact.
static void hyper_count( uae_u64 *counter )
{
#if defined(_WIN64)
	if ( hyper_sample_only )
	{
		return;
	}
#endif
	static const uae_u8 save[] = { 0x50, 0x51, 0x48, 0xb8 }; // push rax, push rcx, movabs rax, ...
	static const uae_u8 increment[] =
	{
		0x48, 0x8b, 0x08,       // mov rcx, [rax]
		0x48, 0x8d, 0x49, 0x01, // lea rcx, [rcx + 1]
		0x48, 0x89, 0x08,       // mov [rax], rcx
		0x59, 0x58              // pop rcx, pop rax
	};
	emit_block( save, sizeof( save ) );
	emit_quad( (uae_u64) counter );
	emit_block( increment, sizeof( increment ) );
}

// Reserve stable storage for translated bodies for the lifetime of the process.
static void hyper_begin( uae_u32 pc, int length )
{
	static bool initialized;
	if ( !initialized )
	{
		initialized = true;
		const char *path = getenv( "WINUAE_HYPERJIT_CSV" );
		if ( path && *path && strlen( path ) < sizeof( hyper_path ) && atexit( hyper_report ) == 0 )
		{
			strcpy( hyper_path, path );
#if defined(_WIN64)
			hyper_start_window( );
#endif
		}
	}
	hyper_current = NULL;
	if ( !*hyper_path )
	{
		return;
	}
	if ( hyper_used == 32768 )
	{
		++hyper_skipped;
		return;
	}
	hyper_current = &hyper_blocks[hyper_used++];
	hyper_current->pc = pc;
	hyper_current->instructions = length;
	hyper_current->address = (uintptr) get_target( );
	hyper_count( &hyper_current->entries );
}

// Copy only the contiguous opcode prefix. The final opcode may have extension words.
static void hyper_snapshot( cpu_history *history, const uae_u8 *start )
{
	HyperBlock *b = hyper_current;
	const uae_u8 *first = (const uae_u8 *) history[0].location;
	unsigned count = 2;
	for ( unsigned i = 1; i < b->instructions; ++i )
	{
		const uintptr offset = (uintptr) history[i].location - (uintptr) first;
		if ( offset < count || offset - count > 20 || offset > sizeof( b->guest ) - 2 )
		{
			break;
		}
		count = (unsigned) offset + 2;
	}
	b->guest_size = count;
	memcpy( b->guest, first, count );
	b->host_size = (unsigned) (get_target( ) - start);
	memcpy( b->host, start, b->host_size < sizeof( b->host ) ? b->host_size : sizeof( b->host ) );
}
