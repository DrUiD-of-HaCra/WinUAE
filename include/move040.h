#ifndef UAE_MOVE040_H
#define UAE_MOVE040_H

// A MOVE can use two indexed addresses. Keep the two words in fetch order.
struct indexed_ea
{
	enum form { brief, displacement, pre, pre_outer, post, post_outer, invalid };

	// Decode the full-format I/IS field, rejecting reserved encodings.
	static form decode( uae_u16 ext )
	{
		if ( !(ext & 0x100) )
		{
			return brief;
		}
		if ( !(ext & 0x30) || (ext & 8) || (ext & 7) == 4 || ((ext & 0x40) && (ext & 4)) )
		{
			return invalid;
		}
		if ( !(ext & 7) )
		{
			return displacement;
		}
		const bool outer = (ext & 3) != 1;
		if ( ext & 4 )
		{
			return outer ? post_outer : post;
		}
		return outer ? pre_outer : pre;
	}

	// MC68060UM 10.5. Add two more clocks for an indirect pointer fetch.
	static int extra060( form mode )
	{
		return mode == brief || mode == invalid ? 0 : (mode == displacement ? 1 : 3);
	}
	// Tables 10-6 and 10-7 count a memory-to-memory MOVE as two clocks
	// before the individual address penalties.
	static int move060( uae_u16 opcode, uae_u16 first, uae_u16 second )
	{
		const bool src = (opcode & 0x38) == 0x30 || (opcode & 63) == 0x3b;
		const bool dst = (opcode & 0x1c0) == 0x180;
		const bool memory_source = (opcode & 63) >= 16 && (opcode & 63) < 60;
		const bool memory_target = (opcode & 0x1c0) >= 0x80;
		const bool immediate = (opcode & 63) == 60;
		int extra = memory_source && memory_target;
		if ( immediate && (opcode & 0x1c0) >= 0x100 && (opcode & 0x1c0) <= 0x180 )
		{
			++extra;
		}
		if ( src || dst )
		{
			extra += extra060( decode( first ) );
		}
		if ( src && dst )
		{
			extra += extra060( decode( second ) );
		}
		return extra;
	}
};

// MC68040UM 10.1, 10.4 through 10.6. A lead can overlap a preceding
// execution tail. The common CE loop already accounts for one clock.
struct pipeline040
{
	int tail;

	// Use a single overlap window for adjacent supported instructions.
	int charge( int clocks, int lead = 0, int next_tail = 0 )
	{
		const int overlap = tail < lead ? tail : lead;
		tail = next_tail;
		return clocks - 1 - overlap;
	}

	// Register transfers and MOVE with two indexed EAs, in table order.
	int move( uae_u16 opcode, uae_u16 first, uae_u16 second )
	{
		const bool pc = (opcode & 63) == 0x3b;
		const bool src = (opcode & 0x38) == 0x30 || pc;
		const bool dst = (opcode & 0x1c0) == 0x180;
		if ( !src && !dst )
		{
			return charge( 1 );
		}
		const indexed_ea::form a = indexed_ea::decode( first );
		if ( a == indexed_ea::invalid )
		{
			return charge( 1 );
		}
		static const int leads[] = { 0, 1, 1, 1, 3, 3 };
		if ( src && dst )
		{
			const indexed_ea::form b = indexed_ea::decode( second );
			if ( b == indexed_ea::invalid )
			{
				return charge( 1 );
			}
			static const int clocks[6][6] = {
				{ 8, 10, 13, 14, 14, 15 },
				{ 11, 13, 16, 17, 17, 18 },
				{ 14, 16, 19, 20, 20, 21 },
				{ 15, 17, 20, 21, 21, 22 },
				{ 15, 17, 20, 21, 21, 22 },
				{ 16, 18, 21, 22, 22, 23 }
			};
			const int pc_add = pc && (first & 0x180) != 0x180;
			return charge( clocks[a][b] + pc_add, leads[a] + pc_add );
		}
		if ( (src && (opcode & 0x1c0)) || (dst && (opcode & 0x38)) )
		{
			return charge( 1 );
		}
		static const int clocks[] = { 3, 7, 10, 11, 11, 12 };
		if ( pc && a == indexed_ea::brief )
		{
			return charge( 5, 1 );
		}
		const int pc_add = pc && !(first & 0x80);
		// Estimate a null base displacement from the adjacent MOVEA/LEA rows.
		const int null_bd = a == indexed_ea::displacement && (first & 0x30) == 0x10;
		return charge( clocks[a] + pc_add - null_bd, leads[a] + pc_add );
	}

	// Section 10.6 groups ADD, AND, EOR, OR, SUB and TST by address format.
	// Keep size 3 (e.g. ADDA, MUL, TAS) and CMP on their existing paths.
	static bool alu_address( uae_u16 opcode )
	{
		const int mode = opcode & 63;
		if ( ((mode & 0x38) != 0x30 && mode != 0x3a && mode != 0x3b) || (opcode & 0xc0) == 0xc0 )
		{
			return false;
		}
		if ( (opcode & 0xff00) == 0x4a00 )
		{
			return true;
		}
		const int group = opcode >> 12;
		const bool store = (opcode & 0x100) != 0;
		if ( store && mode >= 0x3a )
		{
			return false;
		}
		return group == 8 || group == 9 || group == 12 || group == 13 || (group == 11 && store);
	}

	// Charge the execute column, subtracting only the available lead.
	int alu( uae_u16 opcode, uae_u16 ext )
	{
		const int mode = opcode & 63;
		if ( mode == 0x3a )
		{
			return charge( 3, 2 );
		}
		const indexed_ea::form form = indexed_ea::decode( ext );
		if ( form == indexed_ea::invalid )
		{
			return charge( 1 );
		}
		const bool pc = mode == 0x3b;
		if ( form == indexed_ea::brief )
		{
			return pc ? charge( 5, 1 ) : charge( 3 );
		}
		static const int clocks[] = { 0, 7, 10, 12, 11, 13 };
		static const int leads[] = { 0, 1, 1, 1, 3, 3 };
		const int pc_add = pc && !(ext & 0x80);
		const int null_bd = form == indexed_ea::displacement && (ext & 0x30) == 0x10;
		return charge( clocks[form] + pc_add - null_bd, leads[form] + pc_add );
	}

	// MC68040UM 10.6. CMPA.W uses the CMPA.L estimate. Distinguish the
	// address-register arithmetic and quick forms from register ALU costs.
	int compare_address( uae_u16 opcode, uae_u16 ext )
	{
		const int group = opcode >> 12;
		const int mode = opcode & 63;
		const int ea = mode >> 3;
		const bool control = (opcode & 0xc0) == 0xc0;
		const bool compare = group == 11;
		const bool quick = group == 5 && !control;
		const bool address = (group == 9 || group == 13) && control;
		if ( !address && !quick && !(compare && (control || !(opcode & 0x100))) )
		{
			return charge( 1 );
		}
		if ( (quick && (mode >= 58 || (ea == 1 && !(opcode & 0xc0)))) ||
			mode > 60 || (!control && compare && ea == 1 && !(opcode & 0xc0)) )
		{
			return charge( 1 );
		}
		if ( ea == 6 || mode == 59 )
		{
			const indexed_ea::form form = indexed_ea::decode( ext );
			if ( form == indexed_ea::invalid )
			{
				return charge( 1 );
			}
			if ( form == indexed_ea::brief )
			{
				const int clocks = mode == 59 ? 5 + address : (address ? 5 : 3);
				return charge( clocks, mode == 59, address );
			}
			static const int leads[] = { 0, 1, 1, 1, 3, 3 };
			static const int costs[][6] = {
				{ 0, 7, 9, 10, 10, 11 }, // CMP, CMPA
				{ 0, 8, 10, 11, 11, 12 }, // ADDA, SUBA
				{ 0, 8, 10, 12, 11, 13 } // ADDQ, SUBQ
			};
			const int pc = mode == 59 && !(ext & 0x80);
			const int null_bd = form == indexed_ea::displacement && (ext & 0x30) == 0x10;
			return charge( costs[quick ? 2 : address][form] + pc - null_bd, leads[form] + pc, address );
		}
		if ( mode == 58 )
		{
			return charge( 3 + address, 2, address );
		}
		if ( ea >= 3 && ea <= 5 && (address || quick || control) )
		{
			return charge( 2 + address, 1, address );
		}
		// The Dn and An rows differ between ADDA and SUBA.
		if ( address && (ea >= 2 || ea == (group == 9)) )
		{
			return charge( 2, 0, 1 );
		}
		return charge( 1 );
	}

	// Model short integer execution tails and LEA address calculation.
	int issue( uae_u16 opcode, uae_u16 first, uae_u16 second )
	{
		if ( opcode >= 0x1000 && opcode < 0x4000 )
		{
			return move( opcode, first, second );
		}
		if ( alu_address( opcode ) )
		{
			return alu( opcode, first );
		}
		if ( (opcode & 0xb1f8) == 0x8100 )
		{
			return charge( 3, 0, 2 ); // ABCD/SBCD Dy,Dx
		}
		if ( (opcode & 0xfff8) == 0x4880 )
		{
			return charge( 2, 0, 1 ); // EXT.W
		}
		if ( (opcode & 0xf1c0) == 0x41c0 )
		{
			const int mode = opcode & 63;
			if ( mode == 0x3a )
			{
				return charge( 4, 3 );
			}
			if ( (mode & 0x38) == 0x28 )
			{
				return charge( 2, 1 );
			}
			if ( (mode & 0x38) == 0x30 || mode == 0x3b )
			{
				const indexed_ea::form a = indexed_ea::decode( first );
				if ( a != indexed_ea::invalid )
				{
					static const int clocks[] = { 4, 7, 9, 10, 10, 11 };
					static const int leads[] = { 0, 1, 1, 1, 3, 3 };
					const int pc_add = mode == 0x3b && (first & 0x180) != 0x180;
					const int null_bd = a == indexed_ea::displacement && (first & 0x30) == 0x10;
					return charge( clocks[a] + pc_add - null_bd, leads[a] + pc_add );
				}
			}
		}
		return compare_address( opcode, first );
	}
};

#endif
