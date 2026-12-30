#ifndef UAE_ISSUE060_H
#define UAE_ISSUE060_H

#include "readcpu.h"

// M68060UM 10.1. Resource masks use bits 0..7 for Dn and 8..15 for An.
// Only standard single-cycle forms enter this model. Unsupported forms
// split the pair, as do instructions with an explicit cycle charge.
struct issue060
{
	uae_u16 inputs;
	uae_u16 base;
	uae_u16 execute_result;
	uae_u16 address_result;
	bool eligible;
	bool indexed;
	bool pc_relative;
	bool memory;
	bool move_bypass;
	bool store_long;
	bool long_result;

	// Return the data or address register selected by a direct operand.
	static uae_u16 direct( amodes mode, int reg )
	{
		if ( mode == Dreg || mode == Areg )
		{
			return (uae_u16)( 1u << (reg + (mode == Areg ? 8 : 0)) );
		}
		return 0;
	}

	// Resolve the brief index register after execution using the extension
	// already read by the core. PC-relative operands can only issue first.
	bool address( amodes mode, int reg )
	{
		indexed = mode == Ad8r || mode == PC8r;
		pc_relative = mode == PC16 || mode == PC8r;
		if ( indexed || pc_relative )
		{
			base = pc_relative ? 0 : direct( Areg, reg );
			return true;
		}
		if ( mode != Aind && mode != Aipi && mode != Apdi && mode != Ad16 )
		{
			return false;
		}
		base = direct( Areg, reg );
		if ( mode == Aipi || mode == Apdi )
		{
			address_result = base;
		}
		return true;
	}

	// Build once from the emulator's decoded opcode table.
	static issue060 decode( const instr &op )
	{
		issue060 info = {};
		const uae_u16 src = direct( op.smode, op.sreg );
		const uae_u16 dst = op.duse ? direct( op.dmode, op.dreg ) : 0;
		const bool immediate = op.smode == imm || op.smode == immi;
		const bool move = op.mnemo == i_MOVE || op.mnemo == i_MOVEA;
		const bool compare = op.mnemo == i_CMP || op.mnemo == i_CMPA;
		const bool wide = op.size == sz_long;

		switch ( op.mnemo )
		{
			case i_LEA:
				if ( !dst || !info.address( op.smode, op.sreg ) )
				{
					return {};
				}
				info.address_result = dst;
				break;

			case i_EXT:
			case i_CLR:
			case i_NEG:
			case i_NOT:
			case i_TST:
				if ( !src )
				{
					return {};
				}
				info.inputs = op.mnemo == i_CLR && wide ? 0 : src;
				info.execute_result = op.mnemo == i_TST ? 0 : src;
				break;

			case i_MOVE:
			case i_MOVEA:
			case i_ADD:
			case i_ADDA:
			case i_SUB:
			case i_SUBA:
			case i_AND:
			case i_OR:
			case i_EOR:
			case i_CMP:
			case i_CMPA:
			case i_ASL:
			case i_ASR:
			case i_LSL:
			case i_LSR:
			case i_ROL:
			case i_ROR:
				if ( !dst )
				{
					// Only register-to-memory MOVE has a single write here.
					if ( !move || !src || !info.address( op.dmode, op.dreg ) )
					{
						return {};
					}
					info.memory = true;
					info.store_long = wide;
					info.inputs = src;
					break;
				}
				if ( !src && !immediate )
				{
					if ( !info.address( op.smode, op.sreg ) || (dst & info.address_result) )
					{
						return {};
					}
					info.memory = true;
				}
				info.inputs = src;
				if ( !move || (!wide && op.dmode == Dreg) )
				{
					info.inputs |= dst;
				}
				info.execute_result = compare ? 0 : dst;
				info.move_bypass = move && wide && op.smode != immi;
				break;

			default:
				return {};
		}
		info.long_result = wide && info.execute_result != 0;
		info.eligible = true;
		return info;
	}

	// Apply the shared data port, base register and execution input tests.
	bool pairs_with( const issue060 &second, uae_u16 index = 0 ) const
	{
		if ( !eligible || !second.eligible || second.pc_relative || (memory && second.memory) )
		{
			return false;
		}
		if ( (address_result | execute_result) & (second.base | index) )
		{
			return false;
		}
		if ( execute_result & second.inputs )
		{
			// Section 10.1.6 permits a simple MOVE.L to bypass to an ALU
			// input, and a long Dn result to feed a MOVE.L store.
			return move_bypass || (long_result && second.store_long && (execute_result & 0xff));
		}
		return true;
	}
};

#endif
