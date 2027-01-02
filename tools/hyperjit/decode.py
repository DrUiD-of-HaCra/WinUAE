"""Decode bounded profiler snapshots offline with optional Capstone 5."""
import csv
from pathlib import Path
import sys
import capstone as cs


# Decode each side independently. An incomplete final instruction is not reliable.
def decode( engine, data, base ):
    raw = bytes.fromhex( data )
    # Give the decoder enough input to recognise an incomplete extension word.
    for op in engine.disasm( raw + bytes( 24 ), base ):
        if op.address + op.size > base + len( raw ):
            break
        yield f"{op.address:08x}  {op.mnemonic} {op.op_str}"


# Validate counts before printing paired listings with block-relative x64 offsets.
def report( path ):
    guest = cs.Cs( cs.CS_ARCH_M68K, cs.CS_MODE_BIG_ENDIAN | cs.CS_MODE_M68K_060 )
    host = cs.Cs( cs.CS_ARCH_X86, cs.CS_MODE_64 )
    with path.open( newline = "" ) as stream:
        rows = list( csv.DictReader( stream ) )
    if not 2 <= len( rows ) <= 33 or rows[0]["pc"] != "total":
        raise ValueError( "Missing totals or invalid block count" )
    remaining = int( rows[0]["entries"] )
    if not remaining or int( rows[0]["skipped"] ):
        raise ValueError( "Empty or incomplete profile" )
    previous = remaining
    for row in rows:
        entries = int( row["entries"] )
        if not 0 < entries <= previous or entries != int( row["direct"] ) + int( row["dispatch"] ):
            raise ValueError( "Inconsistent counters" )
        previous = entries
        if row["pc"] == "total":
            print( row )
            continue
        remaining -= entries
        if remaining < 0 or len( row["x64_hex"] ) != 2 * min( int( row["x64_size"] ), 768 ):
            raise ValueError( "Invalid snapshot" )
        print( "\n", {k: v for k, v in row.items( ) if v and not k.endswith( "_hex" )} )
        print( *decode( guest, row["guest_hex"], int( row["pc"], 16 ) ), sep = "\n" )
        print( *decode( host, row["x64_hex"], 0 ), sep = "\n" )


if __name__ == "__main__":
    report( Path( sys.argv[1] ) )
