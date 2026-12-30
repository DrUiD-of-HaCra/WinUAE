#ifndef UAE_BURST040_H
#define UAE_BURST040_H

// A four-longword read with zero wait states uses five bus clocks.
// Assume the requested word comes first and the bus runs at core speed.
struct burst040_060
{
	int busy;

	// Return the time to the last requested word. Subsequent execution
	// can overlap the three remaining beats of the last burst.
	int request( unsigned int fills, bool cpu060 = false, bool data_access = false )
	{
		// MC68060UM 10.3.4. A following data reference, even a hit,
		// cannot use the D-cache until the previous line is complete.
		if ( !fills )
		{
			if ( cpu060 && data_access )
			{
				const int wait = busy;
				busy = 0;
				return wait;
			}
			return 0;
		}
		// Zero-wait 2-1-1-1 memory. The 060 adds two core clocks to
		// the initial access. Serialize additional misses in one opcode.
		const int first = cpu060 ? 4 : 2;
		const int wait = busy + first + (first+3) * (fills-1);
		busy = 3;
		return wait;
	}

	// Age the outstanding transfer once per issue clock, including EA time.
	void advance( int clocks )
	{
		busy = clocks >= busy ? 0 : busy - clocks;
	}
};

#endif
