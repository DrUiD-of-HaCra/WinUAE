#ifndef UAE_BURST040_H
#define UAE_BURST040_H

// A four-longword read with zero wait states uses five bus clocks.
// Assume the requested word comes first and the bus runs at core speed.
struct burst040_060
{
	int busy;

	// Return the time to the last requested word. Subsequent execution
	// can overlap the three remaining beats of the last burst.
	int request( unsigned int fills )
	{
		if ( !fills )
		{
			return 0;
		}
		const int wait = busy + 2 + 5 * (fills-1);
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
