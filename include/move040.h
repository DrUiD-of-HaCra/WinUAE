#ifndef UAE_MOVE040_H
#define UAE_MOVE040_H

// MC68040UM 10.4 gives three clocks in both pipeline stages for
// MOVE between Dn and (d8,An,Xn). The CE fallback already charges one.
static inline int move040_extra_clocks( uae_u16 opcode, uae_u16 extension )
{
	if ( opcode < 0x1000 || opcode >= 0x4000 || (extension & 0x100) )
	{
		return 0;
	}
	// Ignore both register numbers and the MOVE size.
	const int modes = opcode & 0x01f8;
	return modes == 0x0030 || modes == 0x0180 ? 2 : 0;
}

#endif
