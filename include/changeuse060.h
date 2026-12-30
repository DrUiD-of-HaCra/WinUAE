#ifndef UAE_CHANGEUSE060_H
#define UAE_CHANGEUSE060_H

#include "issue060.h"

// Extension words already fetched by the running CPU. Do not fetch them again.
struct extensions040_060
{
	uae_u16 index;
	uae_u16 multiply;
	uae_u16 second;
	int fpu_pending;
	bool fpu_primary;
};

extern extensions040_060 ce_extensions040_060;

// M68060UM 10.2. Track ordinary integer results and one indexed EA per opcode.
struct changeuse060
{
	uae_u16 base;
	uae_u16 indexed_base;
	uae_u16 fast_index;
	uae_u16 slow_index;
	uae_u16 written;
	uae_u16 delayed;
	uae_u16 pointer;
	bool indexed;
	bool multiply;
	bool known;

	// Collect base reads and independent address register updates.
	void operand( amodes mode, int reg )
	{
		if ( mode == PC8r || mode == Ad8r )
		{
			if ( indexed )
			{
				known = false;
			}
			indexed = true;
			indexed_base = mode == Ad8r ? issue060::direct( Areg, reg ) : 0;
		}
		else if ( mode == Aind || mode == Aipi || mode == Apdi || mode == Ad16 )
		{
			const uae_u16 bit = issue060::direct( Areg, reg );
			base |= bit;
			if ( mode == Aipi || mode == Apdi )
			{
				written |= bit;
			}
		}
	}

	// Decode fixed operands once when building the CE opcode table.
	static changeuse060 decode( const instr &op )
	{
		changeuse060 info = {};
		info.known = true;
		const uae_u16 src = issue060::direct( op.smode, op.sreg );
		const uae_u16 dst = op.duse ? issue060::direct( op.dmode, op.dreg ) : 0;
		const bool wide = op.size == sz_long;
		switch ( op.mnemo )
		{
			case i_MOVE:
			case i_MOVEA:
				info.written = dst;
				if ( !wide || (op.smode != imm && op.smode != immi) )
				{
					info.delayed = dst;
				}
				if ( wide && op.mnemo == i_MOVEA && !src )
				{
					info.pointer = info.delayed;
				}
				break;
			case i_LEA:
				info.written = dst;
				break;
			case i_EXT:
			case i_NOT:
			case i_NEG:
			case i_NEGX:
			case i_SWAP:
			case i_Scc:
			case i_CLR:
				info.written = src;
				info.delayed = op.mnemo == i_CLR && wide ? 0 : src;
				break;
			case i_EXG:
				info.written = info.delayed = src | dst;
				break;
			case i_MULL:
				info.multiply = true;
				break;
			case i_ADD:
			case i_ADDA:
			case i_ADDX:
			case i_SUB:
			case i_SUBA:
			case i_SUBX:
			case i_AND:
			case i_OR:
			case i_EOR:
			case i_BCHG:
			case i_BSET:
			case i_BCLR:
			case i_ASL:
			case i_ASR:
			case i_LSL:
			case i_LSR:
			case i_ROL:
			case i_ROR:
			case i_ROXL:
			case i_ROXR:
				info.written = info.delayed = dst;
				break;
			case i_TST:
			case i_BTST:
			case i_CMP:
			case i_CMPA:
			case i_CMPM:
			case i_NOP:
				break;
			default:
				return {};
		}
		info.operand( op.smode, op.sreg );
		if ( op.duse )
		{
			info.operand( op.dmode, op.dreg );
		}
		return info;
	}

	// Handle full-format suppression and the two index latency classes.
	void resolve( const extensions040_060 &extra )
	{
		if ( indexed )
		{
			const uae_u16 ext = extra.index;
			if ( (ext & 0x180) != 0x180 )
			{
				base |= indexed_base;
			}
			if ( (ext & 0x140) != 0x140 )
			{
				const uae_u16 bit = (uae_u16)( 1u << (ext >> 12) );
				if ( (ext & 0xa00) == 0x800 )
				{
					fast_index = bit;
				}
				else
				{
					slow_index = bit;
				}
			}
		}
		if ( multiply )
		{
			written = delayed = (uae_u16)( 1u << ((extra.multiply >> 12) & 7) );
		}
	}
};

// Each slot describes the registers still unavailable that many clocks
// from the next primary. Concurrent dependencies wait for the latest result.
struct scoreboard060
{
	uae_u16 base[2];
	uae_u16 fast[2];
	uae_u16 slow[3];
	uae_u16 blocked_at_primary;
	uae_u16 fast_at_primary;
	uae_u16 slow_at_primary;

	// The secondary AGU uses the same scoreboard snapshot as the primary.
	bool can_pair( const changeuse060 &op ) const
	{
		return !(op.base & blocked_at_primary) && !(op.fast_index & fast_at_primary) &&
			!(op.slow_index & slow_at_primary);
	}

	// Use the documented maximum penalties for a cache-hit sequence.
	int wait_clocks( const changeuse060 &op ) const
	{
		if ( op.slow_index & slow[2] )
		{
			return 3;
		}
		for ( int i = 1; i >= 0; --i )
		{
			if ( (op.base & base[i]) || (op.fast_index & fast[i]) || (op.slow_index & slow[i]) )
			{
				return i + 1;
			}
		}
		return 0;
	}

	// Advance one issue clock without adding new writes.
	void advance( )
	{
		base[0] = base[1];
		fast[0] = fast[1];
		slow[0] = slow[1];
		slow[1] = slow[2];
		base[1] = fast[1] = slow[2] = 0;
	}

	// Supersede older writes, including when a bypassed result arrives.
	int issue( const changeuse060 &op, bool paired, int extra = 0 )
	{
		const int wait = paired ? 0 : wait_clocks( op );
		if ( !paired )
		{
			for ( int i = 0; i < wait + extra; ++i )
			{
				advance( );
			}
			blocked_at_primary = base[0];
			fast_at_primary = fast[0];
			slow_at_primary = slow[0];
			advance( );
		}
		base[0] = (base[0] & ~op.written) | op.delayed;
		base[1] = (base[1] & ~op.written) | (op.delayed & ~op.pointer);
		fast[0] = (fast[0] & ~op.written) | op.delayed;
		fast[1] = (fast[1] & ~op.written) | op.delayed;
		slow[0] |= op.written;
		slow[1] |= op.written;
		slow[2] |= op.written;
		return wait;
	}
};

#endif
