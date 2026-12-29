#ifndef UAE_BRANCH060_H
#define UAE_BRANCH060_H

#include <stdint.h>

enum class branch060_kind
{
	bcc, bra, dbcc, dbra
};

// Timing only. The guest always executes the actual branch outcome.
// M68060UM 1.1 and 5.11 specify a virtual 256-entry four-way cache
// with five history states. The index, replacement and state transitions
// below are estimates, not a reconstruction of the hardware state machine.
class branch060_cache
{
	struct entry
	{
		uint32_t pc;
		uint32_t target;
		branch060_kind kind;
		bool supervisor;
		bool valid;
		int history;
	};

	struct bucket
	{
		entry ways[4];
		unsigned int next;
	};

	bucket sets[64] = {};

	// Look up a virtual branch, preferring free ways before round-robin eviction.
	entry &lookup( uint32_t pc, bool supervisor )
	{
		bucket &set = sets[(pc >> 1) & 63];
		entry *empty = nullptr;
		for ( entry &line : set.ways )
		{
			if ( line.valid && line.pc == pc && line.supervisor == supervisor )
			{
				return line;
			}
			if ( !line.valid && !empty )
			{
				empty = &line;
			}
		}
		if ( empty )
		{
			return *empty;
		}
		entry &victim = set.ways[set.next];
		set.next = (set.next + 1) & 3;
		return victim;
	}

	// Select the unpredicted column of M68060UM table 10-17.
	static int cold( branch060_kind kind, bool backward, bool taken )
	{
		if ( kind == branch060_kind::bcc )
		{
			return backward ? (taken ? 3 : 7) : (taken ? 7 : 1);
		}
		return taken ? 3 : (kind == branch060_kind::dbcc ? 8 : 7);
	}

public:

	// Invalidate all entries or only entries learned in user mode.
	void clear( bool user_only = false )
	{
		for ( bucket &set : sets )
		{
			if ( !user_only )
			{
				set.next = 0;
			}
			for ( entry &line : set.ways )
			{
				if ( !user_only || !line.supervisor )
				{
					line.valid = false;
				}
			}
		}
	}

	// Predict from the previous history, then train once on the resolved outcome.
	int clocks( branch060_kind kind, uint32_t pc, int32_t displacement,
		bool taken, bool supervisor, bool enabled )
	{
		const int unpredicted = cold( kind, displacement < 0, taken );
		if ( !enabled )
		{
			return unpredicted;
		}

		const uint32_t target = pc + 2u + (uint32_t)( displacement );
		entry &line = lookup( pc, supervisor );
		if ( !line.valid || line.pc != pc || line.supervisor != supervisor ||
			line.target != target || line.kind != kind )
		{
			line = { pc, target, kind, supervisor, true, 0 };
		}

		// Saturate at -2 and +2. The neutral state uses the cold timing.
		const int prediction = line.history;
		if ( taken && line.history < 2 )
		{
			++line.history;
		}
		else if ( !taken && line.history > -2 )
		{
			--line.history;
		}
		if ( !prediction )
		{
			return unpredicted;
		}
		if ( (prediction > 0) != taken )
		{
			return kind == branch060_kind::dbcc ? 8 : 7;
		}
		if ( kind == branch060_kind::dbcc )
		{
			return 2;
		}
		if ( kind == branch060_kind::dbra )
		{
			return 1;
		}
		return taken ? 0 : 1;
	}
};

#endif
